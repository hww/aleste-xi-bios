; =============================================================================
; SCREEN.ASM - LX Screen Manager Service Driver (Resident + OVL_GPU_P1)
; Specification: LX BIOS Screen Manager Specification v0.1
; =============================================================================

module screen_manager

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/errors.inc"

EXTERN __gpu_call, __gpu_poll, __gpu_wait, __gpu_command, __gpu_load
EXTERN __display_flip, __display_get_back, __display_pal_set, __display_pal_load
EXTERN __display_wait_vblank, __display_command, __crtc_set_mode
EXTERN __mmu_mgr_alloc_seg, __mmu_mgr_release_seg
EXTERN __env_cur_id, __env_handle_to_phys
EXTERN ovl_call, OVL_ID_SCR

; ---- Константы драйвера и команд ----
defc API_STATIC_BIT         = 1 << 1
defc API_SERVICE_BIT        = 1 << 8
defc ERR_WRONG_STATE        = 0x08
defc ERR_CONFIG             = 0x0A
defc ERR_PERMISSION         = 0x42  ; ERR_ACCESS_DENIED

defc CMD_RESET              = 0x00
defc CMD_STATUS             = 0x01
defc CMD_GET_CAPABILITIES   = 0x04
defc CMD_OWNER_EXIT         = 0x70

defc GPU_CMD_SET_HOOK       = 0x21
defc DISP_CMD_SET_HOOK      = 0x22
defc DISP_CMD_BLANK         = 0x10
defc DISP_CMD_UNBLANK       = 0x11

; ---- Режимы системного экрана 0 ----
defc SYS_HIDDEN             = 0
defc SYS_OVERLAY            = 1
defc SYS_EXCLUSIVE          = 2

; ---- Состояния клиентского экрана ----
defc SCR_ST_CLOSED          = 0
defc SCR_ST_OPEN            = 1
defc SCR_ST_ACTIVE          = 2
defc SCR_ST_CLOSING         = 3

; ---- Размеры структур (Spec v0.1) ----
defc SCR_MAX                = 8
defc SCR_REC_SIZE           = 16    ; дескриптор экрана в системном сегменте
defc SCR_QUEUE_RECS         = 16
defc CALL_REC_SIZE          = 26    ; 1 (entry) + 1 (words) + 16 (client) + 8 (sys)
defc OWNER_SYSTEM           = 1

; ---- Раскладка системного 16 КБ сегмента Screen Manager (офсеты 0x0000..0x3FFF) ----
defc OFF_SCR_TABLE          = 0x0000    ; 8 * 16 = 128 байт
defc OFF_SCR_QUEUE          = 0x0080    ; 16 * 26 = 416 байт
defc OFF_SYS_BANK           = 0x0400    ; табличный банк системного экрана 0 (1 КБ)
defc OFF_PAL_SAVE           = 0x0800    ; области сохранения палитры: 8 * 512 = 4096 байт

; ---- Системные индексы шейдеров P3D ----
defc P3D_USER_FIRST         = 2
defc P3D_ENTRY_CLEAR        = 2
defc P3D_ENTRY_TEXT         = 3

; =============================================================================
; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 5 обязательных + 8 сисколлов/методов = 39 байт)
; =============================================================================
SECTION DRV_VTABLE
ALIGN 32

PUBLIC __scr_vtable
PUBLIC __scr_detect, __scr_init, __scr_deinit, __scr_get_info, __scr_command
PUBLIC __scr_open, __scr_close, __scr_submit, __scr_present
PUBLIC __scr_wait, __scr_palette, __scr_activate, __scr_info
PUBLIC __scr_sys_mode, __scr_sys_clear, __scr_sys_puts, __scr_panic

__scr_vtable:
__scr_detect:       jp scr_stub_detect          ; +0  mandatory
__scr_init:         jp scr_stub_init            ; +3  mandatory
__scr_deinit:       jp scr_stub_deinit          ; +6  mandatory
__scr_get_info:     jp scr_stub_get_info        ; +9  mandatory
__scr_command:      jp scr_stub_command         ; +12 mandatory
__scr_open:         jp scr_stub_open            ; +15 SYS_SCR_OPEN
__scr_close:        jp scr_stub_close           ; +18 SYS_SCR_CLOSE
__scr_submit:       jp scr_submit_impl          ; +21 SYS_SCR_SUBMIT (hot path)
__scr_present:      jp scr_present_impl         ; +24 SYS_SCR_PRESENT (hot path)
__scr_wait:         jp scr_wait_impl            ; +27 SYS_SCR_WAIT
__scr_palette:      jp scr_stub_palette         ; +30 SYS_SCR_PALETTE
__scr_activate:     jp scr_stub_activate        ; +33 SYS_SCR_ACTIVATE
__scr_info:         jp scr_stub_info            ; +36 SYS_SCR_INFO

; =============================================================================
; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA — только 6 байт горячего состояния!)
; =============================================================================
SECTION DRV_DATA

scr_buf_seg:        db 0            ; 16 КБ сегмент таблиц/очереди Screen Manager
scr_active:         db 0xFF         ; активный экран (0..7, 0xFF = нет)
scr_sys_mode:       db SYS_HIDDEN   ; режим системного экрана 0
scr_q_count:        db 0            ; записей в очереди
scr_flip_pend:      db 0            ; 1 = ждём завершения VBlank flip
scr_frame_closed:   db 0            ; 1 = present вызван, ждём конца очереди

if ($ & 1)
    db 0
endif

; =============================================================================
; РЕЗИДЕНТНЫЙ КОД (DRV_CODE — pump, hooks, submit/present + переходники)
; =============================================================================
SECTION DRV_CODE

scr_stub_detect:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_detect_ovl

scr_stub_init:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_init_ovl

scr_stub_deinit:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_deinit_ovl

scr_stub_get_info:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_get_info_ovl

scr_stub_command:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_command_ovl

scr_stub_open:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_open_ovl

scr_stub_close:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_close_ovl

scr_stub_palette:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_palette_ovl

scr_stub_activate:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_activate_ovl

scr_stub_info:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_info_ovl

__scr_sys_mode:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_sys_mode_ovl

__scr_sys_clear:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_sys_clear_ovl

__scr_sys_puts:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_sys_puts_ovl

__scr_panic:
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_panic_ovl

scr_q_head:         db 0
scr_q_tail:         db 0
scr_ovl_drawn:      db 0
scr_rendered_flag:  db 0
scr_state:          db 0

scr_on_gpu_done:
    jp scr_pump

scr_on_vblank:
    ld a, (scr_flip_pend)
    or a
    jr z, @no_pend
    xor a
    ld (scr_flip_pend), a
    ld a, 1
    ld (scr_rendered_flag), a
@no_pend:
    jp scr_pump

scr_pump:
    call __gpu_poll
    ret c
    ld a, (scr_flip_pend)
    or a
    ret nz
    ld a, (scr_q_count)
    or a
    jr z, @queue_empty
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld a, (scr_q_head)
    ld e, a
    ld d, 0
    ld h, d
    ld l, e
    add hl, hl
    ld b, h
    ld c, l
    add hl, hl
    add hl, hl
    add hl, bc
    add hl, hl
    add hl, bc
    add hl, bc
    add hl, bc
    ld bc, 0x8000 + OFF_SCR_QUEUE
    add hl, bc

    push hl
    call __display_get_back
    jr c, @back_not_ready
    ld bc, 18
    pop hl
    push hl
    add hl, bc
    ld (hl), e
    pop hl

    ld a, (hl)
    inc hl
    ld c, (hl)
    inc hl
    call __gpu_call
    ld a, (scr_q_head)
    inc a
    and SCR_QUEUE_RECS - 1
    ld (scr_q_head), a
    ld hl, scr_q_count
    dec (hl)
    pop af
    out (MMU_PORT_BANK_2), a
    ret
@back_not_ready:
    pop hl
    pop af
    out (MMU_PORT_BANK_2), a
    ret
@queue_empty:
    ld a, (scr_frame_closed)
    or a
    ret z
    ld a, (scr_sys_mode)
    cp SYS_OVERLAY
    jr nz, @do_flip
    ld a, (scr_ovl_drawn)
    or a
    jr nz, @do_flip
    ld a, 1
    ld (scr_ovl_drawn), a
@do_flip:
    xor a
    ld (scr_frame_closed), a
    ld (scr_ovl_drawn), a
    call __display_flip
    ld a, 1
    ld (scr_flip_pend), a
    ret

scr_submit_impl:
    ld a, (scr_active)
    cp d
    jr z, @active_scr
    xor a
    ret
@active_scr:
    ld a, e
    or a
    ret z
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld a, d
    add a, a
    add a, a
    add a, a
    add a, a
    ld e, a
    ld d, 0
    push hl
    ld hl, 0x8000 + OFF_SCR_TABLE + 1
    add hl, de
    ld c, (hl)
    pop hl
@sub_loop:
    ld a, (scr_q_count)
    cp SCR_QUEUE_RECS
    jr c, @space_ok
    push bc
    push de
    push hl
    call scr_pump
    pop hl
    pop de
    pop bc
    jr @sub_loop
@space_ok:
    ld a, (hl)
    cp P3D_USER_FIRST
    jr c, @bad_rec
    push hl
    inc hl
    ld a, (hl)
    cp 12
    pop hl
    jr nz, @bad_rec
    push bc
    push hl
    ld a, (scr_q_tail)
    ld e, a
    ld d, 0
    ld h, d
    ld l, e
    add hl, hl
    ld b, h
    ld c, l
    add hl, hl
    add hl, hl
    add hl, bc
    add hl, hl
    add hl, bc
    add hl, bc
    add hl, bc
    ld bc, 0x8000 + OFF_SCR_QUEUE
    add hl, bc
    ex de, hl
    pop hl
    push bc
    ld bc, 18
    ldir
    pop bc
    pop bc
    ex de, hl
    ld (hl), 0
    inc hl
    ld (hl), c
    inc hl
    ld a, (scr_active)
    ld (hl), a
    inc hl
    xor a
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    ex de, hl
    ld a, (scr_q_tail)
    inc a
    and SCR_QUEUE_RECS - 1
    ld (scr_q_tail), a
    ld a, (scr_q_count)
    inc a
    ld (scr_q_count), a
    dec e
    jr nz, @sub_loop
    pop af
    out (MMU_PORT_BANK_2), a
    call scr_pump
    xor a
    ret
@bad_rec:
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, ERR_INVALID_PARAM
    scf
    ret

scr_present_impl:
    ld a, (scr_active)
    cp d
    jr z, @pres_active
    ld de, 1
    call __display_wait_vblank
    ld l, 1
    xor a
    ret
@pres_active:
    xor a
    ld (scr_rendered_flag), a
    ld a, 1
    ld (scr_frame_closed), a
    call scr_pump
    ld l, 0
    xor a
    ret

scr_wait_impl:
    ld a, (scr_active)
    cp d
    jr nz, @wait_done
@wait_loop:
    ld a, (scr_q_count)
    or a
    jr nz, @do_pump
    ld a, (scr_frame_closed)
    or a
    jr nz, @do_pump
    ld a, (scr_flip_pend)
    or a
    jr z, @wait_done
@do_pump:
    call scr_pump
    jr @wait_loop
@wait_done:
    xor a
    ret

; =============================================================================
; УПРАВЛЕНИЕ ЭКРАНАМИ И АКТИВАЦИЯ В ОВЕРЛЕЕ (OVL_GPU_P1, сегмент B2h)
; =============================================================================
    SECTION OVL_GPU_P1
    scr_info_block:
    dw scr_name
    db 1, 0
    dw API_STATIC_BIT | API_SERVICE_BIT
    db 0, 0
    scr_name:
    db "LX Screen Manager", 0
    scr_get_info_ovl:
    ld hl, scr_info_block
    xor a
    ret
    scr_detect_ovl:
    ld a, 1
    or a
    ret
    scr_init_ovl:
    ld a, (scr_state)
    or a
    jr nz, @ok
    ld b, 0
    ld c, OWNER_SYSTEM
    call __mmu_mgr_alloc_seg
    ret c
    ld (scr_buf_seg), a
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld hl, 0x8000
    ld de, 0x8001
    ld (hl), 0
    ld bc, 0x3FFF
    ldir
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, GPU_CMD_SET_HOOK
    ld hl, scr_on_gpu_done
    call __gpu_command
    ld a, DISP_CMD_SET_HOOK
    ld hl, scr_on_vblank
    call __display_command
    ld a, 0xFF
    ld (scr_active), a
    ld a, 1
    ld (scr_state), a
@ok:
    xor a
    ret
    scr_deinit_ovl:
    ld a, GPU_CMD_SET_HOOK
    ld hl, scr_on_gpu_done
    call __gpu_command
    ld a, DISP_CMD_SET_HOOK
    ld hl, scr_on_vblank
    call __display_command
    ld a, (scr_buf_seg)
    or a
    jr z, @done
    ld c, OWNER_SYSTEM
    call __mmu_mgr_release_seg
    xor a
    ld (scr_buf_seg), a
@done:
    xor a
    ld (scr_state), a
    ret

scr_calc_desc_ix:
    push de
    add a, a
    add a, a
    add a, a
    add a, a
    ld e, a
    ld d, 0
    ld ix, 0x8000 + OFF_SCR_TABLE
    add ix, de
    pop de
    ret

scr_open_ovl:
    push de
    push hl
    ld a, (scr_state)
    or a
    call z, scr_init_ovl
    pop hl
    pop de
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld b, 0
    ld ix, 0x8000 + OFF_SCR_TABLE
@find_slot:
    ld a, (ix + 0)
    cp SCR_ST_CLOSED
    jr z, @found
    ld a, b
    cp 7
    jr z, @no_slots
    inc b
    push de
    ld de, 16
    add ix, de
    pop de
    jr @find_slot
@found:
    ld (ix + 0), SCR_ST_OPEN
    ld (ix + 1), e
    ld (ix + 2), d
    ld (ix + 3), 1
    ld (ix + 4), l
    ld (ix + 5), h
    ld (ix + 6), 0
    ld a, (scr_active)
    ld (ix + 7), a
    push bc
    ld a, b
    add a, a
    add a, 0x80 + (OFF_PAL_SAVE >> 8)
    ld h, a
    ld l, 0
    ld (hl), 0x00
    inc hl
    ld (hl), 0x00
    inc hl
    ld (hl), 0xFF
    inc hl
    ld (hl), 0x0F
    pop bc
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, b
    or a
    ret
@no_slots:
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, ERR_OUT_OF_MEMORY
    scf
    ret

scr_palette_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @bad
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    push hl
    ld a, d
    add a, a
    add a, 0x80 + (OFF_PAL_SAVE >> 8)
    ld h, a
    ld l, 0
    ld c, e
    ld b, 0
    sla c
    rl b
    add hl, bc
    pop bc
    ld (hl), c
    inc hl
    ld (hl), b
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, (scr_active)
    cp d
    jr nz, @done
    ld a, e
    ld h, b
    ld l, c
    call __display_pal_set
@done:
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

scr_activate_ovl:
    ld a, d
    cp SCR_MAX
    jp nc, @bad_id
    di
    xor a
    ld (scr_q_count), a
    ld (scr_q_head), a
    ld (scr_q_tail), a
    ld (scr_frame_closed), a
    ld (scr_flip_pend), a
    ei
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld a, d
    call scr_calc_desc_ix
    ld a, (ix + 0)
    cp SCR_ST_CLOSED
    jp z, @err_closed
    ld c, 0xFF
    ld a, (scr_active)
    cp SCR_MAX
    jr nc, @no_old
    push de
    call scr_calc_desc_ix
    ld c, (ix + 2)
    ld (ix + 0), SCR_ST_OPEN
    ld a, (ix + 6)
    or 0x02
    ld (ix + 6), a
    ld l, (ix + 4)
    ld h, (ix + 5)
    ld a, h
    or l
    jr z, @old_no_ops
    push bc
    ld de, @old_ret
    push de
    jp (hl)
@old_ret:
    pop bc
@old_no_ops:
    pop de
@no_old:
    ld a, d
    call scr_calc_desc_ix
    ld b, (ix + 2)
    ld a, b
    cp c
    jr z, @same_mode
    ld a, b
    call __crtc_set_mode
    ld a, b
    cp 3
    jr nz, @same_mode
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_HIGH_ADDRESS
    out (CRTC_PORT_ADDR), a
    ld a, MM_TEXT_PAGE
    out (CRTC_PORT_DATA), a
    xor a
    out (MMU_PORT_MMIO_PAGE), a
@same_mode:
    push de
    ld a, d
    add a, a
    add a, 0x80 + (OFF_PAL_SAVE >> 8)
    ld h, a
    ld l, 0
    ld b, 0
@pal_loop:
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    push bc
    push hl
    ld a, b
    ex de, hl
    call __display_pal_set
    pop hl
    pop bc
    inc b
    jr nz, @pal_loop
    pop de
    ld a, d
    call scr_calc_desc_ix
    ld (ix + 0), SCR_ST_ACTIVE
    ld a, (ix + 6)
    or 0x01
    ld (ix + 6), a
    ld a, d
    ld (scr_active), a
    ld l, (ix + 4)
    ld h, (ix + 5)
    ld a, h
    or l
    jr z, @new_no_ops
    ld de, @new_ret
    push de
    jp (hl)
@new_ret:
@new_no_ops:
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret
@err_closed:
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, ERR_WRONG_STATE
    scf
    ret
@bad_id:
    ld a, ERR_INVALID_PARAM
    scf
    ret
    scr_close_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @bad
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld a, d
    call scr_calc_desc_ix
    ld e, (ix + 7)
    ld (ix + 0), SCR_ST_CLOSED
    ld (ix + 4), 0
    ld (ix + 5), 0
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, (scr_active)
    cp d
    jr nz, @done
    ld a, 0xFF
    ld (scr_active), a
    ld a, e
    cp SCR_MAX
    jr nc, @done
    ld d, e
    jp scr_activate_ovl
@done:
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
    scr_info_ovl:
    ld a, d
    cp 0xFF
    jr nz, @poll_evt
    ld a, (scr_active)
    ret
@poll_evt:
    cp SCR_MAX
    jr nc, @zero
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ld a, d
    call scr_calc_desc_ix
    ld b, (ix + 6)
    ld (ix + 6), 0
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, b
    ret
@zero:
    xor a
    ret
    scr_command_ovl:
    cp CMD_OWNER_EXIT
    jr nz, @ok
    ld a, (scr_active)
    cp SCR_MAX
    jr nc, @ok
    ld d, a
    jp scr_close_ovl
@ok:
    xor a
    ret
    scr_sys_mode_ovl:
    scr_sys_clear_ovl:
    scr_sys_puts_ovl:
    scr_panic_ovl:
    xor a
    ret
