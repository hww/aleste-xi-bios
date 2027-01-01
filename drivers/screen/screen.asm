; =============================================================================
; SCREEN.ASM - LX Screen Manager Service Driver (Resident + OVL_GPU_P1)
; Specification: LX BIOS Screen Manager Specification v0.1
; =============================================================================

module screen_manager

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/errors.inc"
include "inc/bios/vhook.inc"
include "drivers/display.inc"

EXTERN __gpu_call, __gpu_poll, __gpu_wait, __gpu_command, __gpu_load
EXTERN __display_flip, __display_get_back, __display_pal_set, __display_pal_load, __display_get_mode
EXTERN __display_wait_vblank, __display_command
EXTERN __mmu_mgr_install, __mmu_mgr_alloc_seg, __mmu_mgr_release_seg, __mmu_set_page
EXTERN __env_cur_id, __env_handle_to_phys
EXTERN __kbd_get_event, __kbd_locks
EXTERN ovl_call, ovl_depth, OVL_ID_SCR, drv_to_caller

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

; ---- Режимы системного экрана 0 ----
defc SCR_EVT_ACTIVATED      = 0x01
defc SCR_EVT_DEACTIVATED    = 0x02

defc SCR_SYS_HIDDEN         = 0
defc SCR_SYS_OVERLAY        = 1
defc SCR_SYS_EXCLUSIVE      = 2

defc SYS_HIDDEN             = SCR_SYS_HIDDEN
defc SYS_OVERLAY            = SCR_SYS_OVERLAY
defc SYS_EXCLUSIVE          = SCR_SYS_EXCLUSIVE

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

defc SCR_IN_NONE            = 0x00
defc SCR_IN_STREAM          = 0x01
defc SCR_IN_STATE           = 0x02
defc SCR_IN_BOTH            = 0x03

defc OFF_KEY_RINGS          = 0x1800    ; 8 * 32 = 256 байт (16 событий на экран)
defc OFF_KEY_CUR            = 0x1900    ; 8 * 32 = 256 байт
defc OFF_KEY_PREV           = 0x1A00    ; 8 * 32 = 256 байт
defc OFF_KEY_MASK           = 0x1B00    ; 32 байта (маска зажатых при смене фокуса)
defc OFF_PHYS_KEYS          = 0x1B20    ; 32 байта (физическое состояние всех клавиш)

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
PUBLIC __scr_key_mode, __scr_key_get, __scr_key_poll
PUBLIC __scr_key_down, __scr_key_pressed, __scr_key_released
PUBLIC scr_win2_bank

__scr_vtable:
__scr_detect:       VHOOK_OVL OVL_ID_SCR, 0, scr_detect_ovl         ; +0  (5 bytes)
__scr_init:         VHOOK_OVL OVL_ID_SCR, 0, scr_init_ovl           ; +5  (5 bytes)
__scr_deinit:       VHOOK_OVL OVL_ID_SCR, 0, scr_deinit_ovl         ; +10 (5 bytes)
__scr_get_info:     VHOOK_OVL OVL_ID_SCR, 0, scr_get_info_ovl       ; +15 (5 bytes)
__scr_command:      VHOOK_OVL OVL_ID_SCR, 0, scr_command_ovl        ; +20 (5 bytes)
__scr_open:         VHOOK_OVL OVL_ID_SCR, 0, scr_open_ovl           ; +25 (5 bytes)
__scr_close:        VHOOK_OVL OVL_ID_SCR, 0, scr_close_ovl          ; +30 (5 bytes)
__scr_submit:       VHOOK_DIRECT scr_submit_impl                    ; +35 (5 bytes, hot path)
__scr_present:      VHOOK_DIRECT scr_present_impl                   ; +40 (5 bytes, hot path)
__scr_wait:         VHOOK_DIRECT scr_wait_impl                      ; +45 (5 bytes)
__scr_palette:      VHOOK_OVL OVL_ID_SCR, 0, scr_palette_ovl        ; +50 (5 bytes)
__scr_activate:     VHOOK_OVL OVL_ID_SCR, 0, scr_activate_ovl       ; +55 (5 bytes)
__scr_info:         VHOOK_OVL OVL_ID_SCR, 0, scr_info_ovl           ; +60 (5 bytes)
__scr_key_mode:     VHOOK_OVL OVL_ID_SCR, 0, scr_key_mode_ovl       ; +65 (5 bytes)
__scr_key_get:      VHOOK_OVL OVL_ID_SCR, 0, scr_key_get_ovl        ; +70 (5 bytes)
__scr_key_poll:     VHOOK_OVL OVL_ID_SCR, 0, scr_key_poll_ovl       ; +75 (5 bytes)
__scr_key_down:     VHOOK_OVL OVL_ID_SCR, 0, scr_key_down_ovl       ; +80 (5 bytes)
__scr_key_pressed:  VHOOK_OVL OVL_ID_SCR, 0, scr_key_pressed_ovl    ; +85 (5 bytes)
__scr_key_released: VHOOK_OVL OVL_ID_SCR, 0, scr_key_released_ovl   ; +90 (5 bytes)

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
scr_auto_active:    db 0            ; 1 = есть экран в режиме SCR_RENDER_AUTO
scr_win2_bank:      db 0x02         ; текущий банк Окна 2 (0x02=ROM, 0xC2=LX-DOS, 0xD2=TPA)
scr_auto_args:      ds 24           ; 12 words GpuArgs для авто-рендера

if ($ & 1)
    db 0
endif

; =============================================================================
; РЕЗИДЕНТНЫЙ КОД (DRV_CODE — pump, hooks, submit/present + переходники)
; =============================================================================
SECTION DRV_CODE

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



scr_map_depth:      db 0

scr_map_buf:
    di
    push hl
    ld hl, scr_map_depth
    ld a, (hl)
    inc (hl)
    or a
    jr nz, @already_mapped
    in a, (MMU_PORT_BANK_2)
    ld (scr_win2_bank), a
@already_mapped:
    pop hl
    ld a, (scr_buf_seg)
    out (MMU_PORT_BANK_2), a
    ret

scr_unmap_buf:
    push hl
    ld hl, scr_map_depth
    dec (hl)
    pop hl
    ret nz
    ld a, (scr_win2_bank)
    out (MMU_PORT_BANK_2), a
    ei
    ret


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
    ld a, (ovl_depth)
    or a
    ret nz
    ld a, (scr_q_count)
    or a
    jr nz, @pump_work
    ld a, (scr_frame_closed)
    or a
    jr nz, @pump_work
    ld a, (scr_auto_active)
    or a
    ret z
    ld a, (scr_active)
    cp SCR_MAX
    ret nc
    ld a, (scr_state)
    or a
    ret z
    call scr_map_buf
    ld a, (scr_active)
    add a, a
    add a, a
    add a, a
    add a, a
    ld e, a
    ld d, 0
    ld hl, 0x8000 + OFF_SCR_TABLE + 11
    add hl, de
    ld a, (hl)
    dec a
    jr nz, @no_auto_unmap
    inc hl
    ld a, (hl)
    or a
    jr z, @no_auto_unmap
    call scr_unmap_buf
    jr @pump_work
@no_auto_unmap:
    call scr_unmap_buf
    ret
@pump_work:
    call __gpu_poll
    ret c
    ld a, (scr_flip_pend)
    or a
    ret nz
    ld a, (scr_q_count)
    or a
    jr z, @queue_empty
    call scr_map_buf
    
    call ovl_call
    db OVL_ID_SCR, 0
    dw scr_input_pump_locked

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
    call scr_unmap_buf
    ret
@back_not_ready:
    pop hl
    call scr_unmap_buf
    ret
@queue_empty:
    ld a, (scr_frame_closed)
    or a
    jp nz, @check_flip
    ; Проверяем auto-render активного экрана по dirty-флагу
    ld a, (scr_auto_active)
    or a
    ret z
    ld a, (scr_active)
    cp SCR_MAX
    ret nc
    call scr_map_buf
    ld a, (scr_active)
    add a, a
    add a, a
    add a, a
    add a, a
    ld e, a
    ld d, 0
    ld hl, 0x8000 + OFF_SCR_TABLE
    add hl, de
    push hl
    ld bc, 11
    add hl, bc
    ld a, (hl)                  ; +11: render_mode
    dec a
    jr nz, @ae_abort
    inc hl
    ld a, (hl)                  ; +12: dirty
    or a
    jr z, @ae_abort
    ld (hl), 0                  ; сбрасываем dirty = 0
    inc hl
    ld b, (hl)                  ; +13: auto_entry
    inc hl
    ld c, (hl)                  ; +14: auto_table
    inc hl
    ld d, (hl)                  ; +15: auto_vp
    pop hl                      ; HL = &scr_table[active]
    inc hl
    ld e, (hl)                  ; +1: table_page
    push bc
    push de
    call __display_get_back
    ld a, e                     ; A = back fb_page
    pop de
    pop bc
    jr c, @ae_unmap_ret
    ; Заполняем 24 байта scr_auto_args
    push af                     ; back fb_page
    push bc                     ; B = entry, C = table
    push de                     ; D = vp, E = table_page
    ld hl, scr_auto_args
    ld de, scr_auto_args + 1
    ld (hl), 0
    ld bc, 23
    ldir
    pop de                      ; D = vp, E = table_page
    pop bc                      ; B = entry, C = table
    pop af                      ; A = back fb_page
    ld hl, scr_auto_args
    ld (hl), c                  ; +0: table
    inc hl
    ld (hl), d                  ; +1: viewport
    ; Для SH_TEXT (B == 0x23) выставляем count = 2000 (80x25)
    ld a, b
    cp 0x23
    jr nz, @no_txt_cnt
    ld hl, 1000
    ld (scr_auto_args + 4), hl
@no_txt_cnt:
    push af
    call __display_get_mode
    cp 7
    jr nz, @mode_8bpp
    ld hl, 640                  ; 640 пикселей для 640x200x4bpp
    ld (scr_auto_args + 12), hl
    ld a, 2                     ; P3D_FB_FMT_4BPP
    ld (scr_auto_args + 14), a
    jr @fmt_done
@mode_8bpp:
    ld hl, 320                  ; 320 пикселей для 320x200x8bpp
    ld (scr_auto_args + 12), hl
    xor a                       ; P3D_FB_FMT_8BPP
    ld (scr_auto_args + 14), a
@fmt_done:
    pop af
    pop af
    ld hl, scr_auto_args + 16
    ld (hl), a                  ; +16: fb_page (back)
    inc hl
    ld (hl), e                  ; +17: table_page
    inc hl
    ld a, (scr_active)
    ld (hl), a                  ; +18: screen
    call scr_unmap_buf
    ld a, 1
    ld (scr_frame_closed), a
    ld a, b                     ; entry
    ld hl, scr_auto_args
    ld c, 12                    ; 12 words (24 bytes)
    call __gpu_call
    ret
@ae_abort:
    pop hl
@ae_unmap_ret:
    call scr_unmap_buf
    ret
@check_flip:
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
    call scr_map_buf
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
    call scr_unmap_buf
    call scr_pump
    xor a
    ret
@bad_rec:
    call scr_unmap_buf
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
    SECTION OVL_SCR_P1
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
    jr nz, @rehook
    call __mmu_mgr_install
    ld b, 0x41
    ld c, OWNER_SYSTEM
    call __mmu_mgr_alloc_seg
    ret c
    ld (scr_buf_seg), a
    call scr_map_buf

    ld hl, 0x8000
    ld de, 0x8001
    ld (hl), 0
    ld bc, 0x3FFF
    ldir
    call scr_unmap_buf
@rehook:
    ld a, GPU_CMD_SET_HOOK
    ld hl, scr_on_gpu_done
    call __gpu_command
    ld a, DISP_CMD_SET_HOOK
    ld hl, scr_on_vblank
    call __display_command
    ld a, 1
    ld (scr_state), a
    xor a
    ret

scr_deinit_ovl:
    ld a, (scr_state)
    or a
    ret z
    di
    xor a
    ld (scr_q_count), a
    ld (scr_frame_closed), a
    ld (scr_flip_pend), a
    ld (scr_state), a
    ld (scr_auto_active), a
    ld a, 0xFF
    ld (scr_active), a
    ei
    ld a, (scr_buf_seg)
    call __mmu_mgr_release_seg
    xor a
    ld (scr_buf_seg), a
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
    ld a, (scr_state)
    or a
    jr nz, @already_init
    push de
    push hl
    call scr_init_ovl
    pop hl
    pop de
    ret c
@already_init:
    push ix
    call scr_map_buf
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
    ld (ix + 8), SCR_IN_BOTH
    ld (ix + 9), 0
    ld (ix + 10), 0
    ld (ix + 11), 0
    ld (ix + 12), 0
    ld (ix + 13), 0
    ld (ix + 14), 0
    ld (ix + 15), 0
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
    call scr_unmap_buf
    pop ix
    ld a, b
    or a
    ret
@no_slots:
    call scr_unmap_buf
    pop ix
    ld a, ERR_OUT_OF_MEMORY
    scf
    ret

scr_palette_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @bad
    call scr_map_buf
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
    push ix
    ld a, d
    call scr_calc_desc_ix
    set 7, (ix + 3)
    pop ix
    call scr_unmap_buf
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
    call scr_map_buf
    push ix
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
    ld a, d
    call scr_calc_desc_ix
    ld b, (ix + 2)
    ld a, b
    cp c
    jr z, @same_mode
    push bc
    push de
    push hl
    push ix
    ld a, b
    call __display_set_mode
    pop ix
    pop hl
    pop de
    pop bc
@same_mode:
    ld a, d
    call scr_calc_desc_ix
    bit 7, (ix + 3)             ; палитра задавалась через scr_palette?
    jr z, @skip_pal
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
@skip_pal:
    ; Очищаем OFF_KEY_CUR[D] (32 байта) и OFF_KEY_PREV[D] (32 байта)
    push de
    ld a, d
    add a, a
    add a, a
    add a, a
    add a, a
    add a, a                    ; D * 32
    ld e, a
    ld d, 0
    ld hl, 0x8000 + OFF_KEY_CUR
    add hl, de
    push hl
    ld d, h
    ld e, l
    inc de
    ld (hl), 0
    ld bc, 31
    ldir
    pop hl
    ld de, 0x0100               ; OFF_KEY_PREV - OFF_KEY_CUR
    add hl, de
    ld d, h
    ld e, l
    inc de
    ld (hl), 0
    ld bc, 31
    ldir
    pop de
    ld a, d
    call scr_calc_desc_ix
    ld (ix + 0), SCR_ST_ACTIVE


    ld a, (ix + 6)
    or 0x01
    ld (ix + 6), a
    ld (ix + 12), 1             ; dirty = 1 при активации экрана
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
    pop ix
    call scr_unmap_buf
    xor a
    ret
@err_closed:
    pop ix
    call scr_unmap_buf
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
    call scr_map_buf
    push ix
    ld a, d
    call scr_calc_desc_ix
    ld e, (ix + 7)
    ld (ix + 0), SCR_ST_CLOSED
    ld (ix + 4), 0
    ld (ix + 5), 0
    pop ix
    call scr_unmap_buf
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
    call scr_map_buf
    push ix
    ld a, d
    call scr_calc_desc_ix
    ld b, (ix + 6)
    ld (ix + 6), 0
    pop ix
    call scr_unmap_buf
    ld a, b
    ret
@zero:
    xor a
    ret
    scr_command_ovl:
    cp 0x20                     ; SCR_CMD_SET_AUTO (D=id, E=entry, H=table, L=vp)
    jp z, scr_set_auto_ovl
    cp 0x21                     ; SCR_CMD_TOUCH (D=id)
    jr z, @cmd_touch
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
@cmd_touch:
    ld a, d
    cp SCR_MAX
    jr nc, @ct_bad
    call scr_map_buf
    ld a, d
    add a, a
    add a, a
    add a, a
    add a, a
    ld e, a
    ld d, 0
    ld hl, 0x8000 + OFF_SCR_TABLE + 12
    add hl, de
    ld (hl), 1
    call scr_unmap_buf
    xor a
    ret
@ct_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

    scr_sys_mode_ovl:
    scr_sys_clear_ovl:
    scr_sys_puts_ovl:
    scr_panic_ovl:
    xor a
    ret

; =============================================================================
; МАРШРУТИЗАЦИЯ ВВОДА, ГОРЯЧИЕ КЛАВИШИ CTRL+F1..F8 И СОСТОЯНИЯ ЭКРАНОВ
; =============================================================================

; Локальный 2-байтный буфер события key_event_t в оверлее
scr_ev_tmp:     db 0, 0

; Вычисляет адрес байта и маску бита для HID-кода A в 32-байтном массиве HL
; Вход:  A = hid_code, HL = база 32-байтного массива
; Выход: HL = адрес байта, D = маска (1 << (code & 7))
scr_bit_addr:
    ld c, a
    rrca
    rrca
    rrca
    and 0x1F
    ld e, a
    ld d, 0
    add hl, de
    ld a, c
    and 0x07
    ld c, a
    ld a, 0x01
    jr z, @ba_ok
@ba_rot:
    rlca
    dec c
    jr nz, @ba_rot
@ba_ok:
    ld d, a
    ret

; Вычитывает события из kbd_get_event, обновляет OFF_PHYS_KEYS, перехватывает Ctrl+F1..F8
; и маршрутизирует события в активный экран scr_active. (Банк 2 должен быть scr_buf_seg)
scr_input_pump_locked:
    ld a, (scr_state)
    or a
    ret z
@pump_loop:
    ld hl, scr_ev_tmp
    call __kbd_get_event
    or a
    ret z
    ld a, (scr_ev_tmp)          ; code
    ld b, a
    ld a, (scr_ev_tmp + 1)      ; flags
    ld c, a

    ; 1. Обновляем физическую карту OFF_PHYS_KEYS
    push bc
    ld a, b
    ld hl, 0x8000 + OFF_PHYS_KEYS
    call scr_bit_addr
    pop bc
    bit 0, c                    ; KEY_EV_DOWN?
    jr z, @phys_up
    ld a, (hl)
    or d
    ld (hl), a
    jr @chk_hotkey
@phys_up:
    ld a, d
    cpl
    and (hl)
    ld (hl), a

@chk_hotkey:
    ; 2. Проверка горячей клавиши Ctrl+F1..F8 (code 0x3A..0x41 при KEY_EV_DOWN и KEY_MOD_CTRL)
    bit 0, c                    ; KEY_EV_DOWN?
    jr z, @chk_mask
    bit 1, c                    ; игнорируем автоповтор (KEY_EV_REPEAT)
    jr nz, @chk_mask
    ld a, c
    and 0xF0
    cp 0x60                     ; Linux tty style: Ctrl+Alt+F1..F8
    jr nz, @chk_mask
    ld a, b
    sub 0x3A                    ; KEY_F1 = 0x3A
    jr c, @chk_mask
    cp SCR_MAX                  ; 0..7?
    jr nc, @chk_mask
    ; Проверяем, открыт ли целевой экран A
    ld e, a
    push ix
    call scr_calc_desc_ix
    ld a, (ix + 0)
    pop ix
    cp SCR_ST_CLOSED
    jr z, @pump_loop            ; экран закрыт — поглощаем событие
    ld a, (scr_active)
    cp e
    jr z, @pump_loop            ; экран уже активен — поглощаем событие
    ld d, e
    call scr_activate_ovl       ; переключаем фокус (внутри обновится OFF_KEY_MASK!)
    jr @pump_loop

@chk_mask:
    ; 3. Фильтрация клавиш, зажатых до смены фокуса (OFF_KEY_MASK)
    push bc
    ld a, b
    ld hl, 0x8000 + OFF_KEY_MASK
    call scr_bit_addr
    pop bc
    ld a, (hl)
    and d
    jr z, @route_active
    ; Клавиша в маске: если отпущена — снимаем бит маски; в любом случае поглощаем
    bit 0, c
    jr nz, @pump_loop
    ld a, d
    cpl
    and (hl)
    ld (hl), a
    jr @pump_loop

@route_active:
    ; 4. Маршрутизация в активный экран scr_active
    ld a, (scr_active)
    cp SCR_MAX
    jr nc, @pump_loop
    ld e, a                     ; E = active_id
    push ix
    call scr_calc_desc_ix
    ld a, (ix + 8)              ; input_mode
    ; 4a. Режим STATE (SCR_IN_STATE = 0x02)
    bit 1, a
    jr z, @chk_stream
    push af
    push bc
    push de
    ld a, e
    add a, a
    add a, a
    add a, a
    add a, a
    add a, a                    ; active_id * 32
    ld l, a
    ld h, 0
    ld de, 0x8000 + OFF_KEY_CUR
    add hl, de
    ld a, b                     ; code
    call scr_bit_addr
    pop de
    pop bc
    bit 0, c
    jr z, @st_up
    ld a, (hl)
    or d
    ld (hl), a
    jr @st_done
@st_up:
    ld a, d
    cpl
    and (hl)
    ld (hl), a
@st_done:
    pop af

@chk_stream:
    ; 4b. Режим STREAM (SCR_IN_STREAM = 0x01)
    bit 0, a
    jr z, @route_done
    ld a, (ix + 9)              ; q_head
    ld d, a
    inc a
    and 15                      ; кольцо на 16 событий
    cp (ix + 10)                ; == q_tail (полно)?
    jr z, @route_done
    ld (ix + 9), a              ; новый q_head
    ; Адрес записи: 0x8000 + OFF_KEY_RINGS + active_id*32 + D*2
    ld a, e
    add a, a
    add a, a
    add a, a
    add a, a
    add a, a                    ; active_id * 32
    ld l, a
    ld h, 0
    ld a, d
    add a, a                    ; D * 2
    add a, l
    ld l, a
    ld de, 0x8000 + OFF_KEY_RINGS
    add hl, de
    ld (hl), b                  ; code
    inc hl
    ld (hl), c                  ; flags
@route_done:
    pop ix
    jp @pump_loop

; ---- Сисколл scr_key_mode(D = id, E = mode) -> A = err ----
scr_key_mode_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @km_bad
    call scr_map_buf
    push ix
    ld a, d
    call scr_calc_desc_ix
    ld a, (ix + 0)
    cp SCR_ST_CLOSED
    jr z, @km_closed
    ld (ix + 8), e
    pop ix
    call scr_unmap_buf
    xor a
    ret
@km_closed:
    pop ix
    call scr_unmap_buf
    ld a, ERR_WRONG_STATE
    scf
    ret
@km_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; ---- Сисколл scr_key_get(D = id, HL = key_event_t *ev) -> A = 1 если прочитано, 0 если пусто ----
scr_key_get_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @kg_empty
    call scr_map_buf
    push de
    push hl
    call scr_input_pump_locked
    pop hl
    pop de
    push ix
    ld a, d
    call scr_calc_desc_ix
    ld a, (ix + 10)             ; q_tail
    cp (ix + 9)                 ; == q_head?
    jr z, @kg_none
    ld c, a
    inc a
    and 15
    ld (ix + 10), a             ; новый q_tail
    ; Читаем событие из OFF_KEY_RINGS + D*32 + C*2
    ld a, d
    add a, a
    add a, a
    add a, a
    add a, a
    add a, a
    ld e, a
    ld d, 0
    ld a, c
    add a, a
    add a, e
    ld e, a
    push hl
    ld hl, 0x8000 + OFF_KEY_RINGS
    add hl, de
    ld c, (hl)
    inc hl
    ld b, (hl)
    pop de                      ; DE = caller key_event_t *
    pop ix
    call scr_unmap_buf
    ld hl, scr_ev_tmp
    ld (hl), c
    inc hl
    ld (hl), b
    ld hl, scr_ev_tmp
    ld bc, 2
    call drv_to_caller
    ld a, 1
    ret
@kg_none:
    pop ix
    call scr_unmap_buf
@kg_empty:
    xor a
    ret

; ---- Сисколл scr_key_poll(D = id): копирует CUR[id] -> PREV[id] и прокачивает ввод ----
scr_key_poll_ovl:
    ld a, d
    cp SCR_MAX
    ret nc
    call scr_map_buf
    ld a, d
    add a, a
    add a, a
    add a, a
    add a, a
    add a, a                    ; id * 32
    ld e, a
    ld d, 0
    ld hl, 0x8000 + OFF_KEY_CUR
    add hl, de
    ld de, 0x0100
    push hl
    add hl, de
    ex de, hl                   ; DE = OFF_KEY_PREV + id*32
    pop hl                      ; HL = OFF_KEY_CUR + id*32
    ld bc, 32
    ldir
    call scr_input_pump_locked
    call scr_unmap_buf
    ret

; Вспомогательная проверка бита E в таблице (HL = OFF_KEY_CUR или OFF_KEY_PREV, D = id)
scr_get_bit_cur_prev:
    ld a, d
    add a, a
    add a, a
    add a, a
    add a, a
    add a, a
    ld c, a
    ld b, 0
    add hl, bc
    ld a, e
    call scr_bit_addr
    ld a, (hl)
    and d
    ld a, 0
    ret z
    inc a
    ret

; ---- Сисколл scr_key_down(D = id, E = code) -> A = 0/1 ----
scr_key_down_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @kd_zero
    call scr_map_buf
    push de
    call scr_input_pump_locked
    pop de
    ld hl, 0x8000 + OFF_KEY_CUR
    call scr_get_bit_cur_prev
    ld b, a
    call scr_unmap_buf
    ld a, b
    ret
@kd_zero:
    xor a
    ret

; ---- Сисколл scr_key_pressed(D = id, E = code) -> A = 1 если CUR && !PREV ----
scr_key_pressed_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @kp_zero
    call scr_map_buf
    push de
    ld hl, 0x8000 + OFF_KEY_CUR
    call scr_get_bit_cur_prev
    ld b, a                     ; B = CUR
    pop de
    ld hl, 0x8000 + OFF_KEY_PREV
    call scr_get_bit_cur_prev   ; A = PREV
    xor 1
    and b                       ; CUR && !PREV
    ld b, a
    call scr_unmap_buf
    ld a, b
    ret
@kp_zero:
    xor a
    ret

; ---- Сисколл scr_key_released(D = id, E = code) -> A = 1 если !CUR && PREV ----
scr_key_released_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @kr_zero
    call scr_map_buf
    push de
    ld hl, 0x8000 + OFF_KEY_CUR
    call scr_get_bit_cur_prev
    xor 1
    ld b, a                     ; B = !CUR
    pop de
    ld hl, 0x8000 + OFF_KEY_PREV
    call scr_get_bit_cur_prev   ; A = PREV
    and b                       ; !CUR && PREV
    ld b, a
    call scr_unmap_buf
    ld a, b
    ret
@kr_zero:
    xor a
    ret

; ---- Сисколл scr_set_auto(D = id, E = entry, H = table_idx, L = vp_idx) ----
scr_set_auto_ovl:
    ld a, d
    cp SCR_MAX
    jr nc, @sa_bad
    call scr_map_buf
    push ix
    ld a, d
    call scr_calc_desc_ix
    ld a, (ix + 0)
    cp SCR_ST_CLOSED
    jr z, @sa_closed
    ld (ix + 11), 1             ; render_mode = SCR_RENDER_AUTO
    ld a, 1
    ld (scr_auto_active), a
    ld (ix + 12), 1             ; dirty = 1
    ld (ix + 13), e             ; auto_entry
    ld (ix + 14), h             ; auto_table
    ld (ix + 15), l             ; auto_vp
    pop ix
    call scr_unmap_buf
    xor a
    ret
@sa_closed:
    pop ix
    call scr_unmap_buf
    ld a, ERR_WRONG_STATE
    scf
    ret
@sa_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
