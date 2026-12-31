; =============================================================================
; DISPLAY.ASM - LX Display Controller Driver (Singleton, Resident + OVL_GPU_P1)
; Specification: LX Display and Input Architecture (v0.1), Section 5
; =============================================================================

module display_driver

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/errors.inc"
include "inc/bios/vhook.inc"

EXTERN __crtc_set_mode
EXTERN __int_set_handler, __int_enable, __int_disable
EXTERN ovl_call, OVL_ID_GPU, drv_from_caller, drv_to_caller

; ---- Флаги и команды ----
defc API_HAS_IRQ_BIT        = 1 << 0
defc API_STATIC_BIT         = 1 << 1
defc ERR_WRONG_STATE        = 0x08

defc CMD_RESET              = 0x00
defc CMD_STATUS             = 0x01
defc CMD_GET_CAPABILITIES   = 0x04
defc CMD_SET_CONFIG         = 0x08
defc CMD_GET_CONFIG         = 0x09

PUBLIC DISP_CMD_BLANK, DISP_CMD_UNBLANK, DISP_CMD_SET_HOOK

defc DISP_CMD_BLANK         = 0x20
defc DISP_CMD_UNBLANK       = 0x21
defc DISP_CMD_SET_HOOK      = 0x22

; ---- Аппаратные константы ----
defc IRQ_LINE_VBLANK        = 2
defc DISPLAY_MODE_M16_640   = 0
defc DISPLAY_MODE_M16_320   = 1
defc DISPLAY_MODE_M16_160   = 2
defc DISPLAY_MODE_M16_80    = 3
defc DISPLAY_MODE_M32_640   = 4
defc DISPLAY_MODE_M32_320   = 5
defc DISPLAY_MODE_M32_160   = 6
defc DISPLAY_MODE_M64_640   = 7
defc DISPLAY_MODE_M64_320   = 8
defc DISPLAY_MODE_COUNT     = 9

defc DISPLAY_FRONT          = 0
defc DISPLAY_BACK           = 1

defc SURF_CPU               = 0x01
defc SURF_DMA               = 0x02
defc SURF_GPU               = 0x04

; ---- Состояния и флаги статуса ----
defc DISP_STATE_ABSENT      = 0
defc DISP_STATE_PRESENT     = 1
defc DISP_STATE_READY       = 2

defc DISP_ST_FLIP_PENDING   = 0x01

; =============================================================================
; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 16 записей = 48 байт)
; =============================================================================
SECTION DRV_VTABLE
ALIGN 32

PUBLIC __display_vtable
PUBLIC __display_detect, __display_init, __display_deinit, __display_get_info, __display_command
PUBLIC __display_flip, __display_get_back, __display_wait_vblank
PUBLIC __display_pal_set, __display_pal_load, __display_status
PUBLIC __display_mode_count, __display_mode_info, __display_set_mode
PUBLIC __display_get_mode, __display_surface

__display_vtable:
__display_detect:       VHOOK_OVL OVL_ID_GPU, 0, disp_detect_ovl        ; +0  (5 bytes)
__display_init:         VHOOK_OVL OVL_ID_GPU, 0, disp_init_ovl          ; +5  (5 bytes)
__display_deinit:       VHOOK_OVL OVL_ID_GPU, 0, disp_deinit_ovl        ; +10 (5 bytes)
__display_get_info:     VHOOK_OVL OVL_ID_GPU, 0, disp_get_info_ovl      ; +15 (5 bytes)
__display_command:      VHOOK_OVL OVL_ID_GPU, 0, disp_command_ovl       ; +20 (5 bytes)
__display_flip:         VHOOK_DIRECT disp_flip_impl                     ; +25 (5 bytes)
__display_get_back:     VHOOK_DIRECT disp_get_back_impl                 ; +30 (5 bytes)
__display_wait_vblank:  VHOOK_OVL OVL_ID_GPU, 0, disp_wait_vblank_ovl   ; +35 (5 bytes)
__display_pal_set:      VHOOK_DIRECT disp_pal_set_impl                  ; +40 (5 bytes)
__display_pal_load:     VHOOK_OVL OVL_ID_GPU, 0, disp_pal_load_ovl      ; +45 (5 bytes)
__display_status:       VHOOK_DIRECT disp_status_impl                   ; +50 (5 bytes)
__display_mode_count:   VHOOK_DIRECT disp_mode_count_impl               ; +55 (5 bytes)
__display_mode_info:    VHOOK_OVL OVL_ID_GPU, 0, disp_mode_info_ovl     ; +60 (5 bytes)
__display_set_mode:     VHOOK_OVL OVL_ID_GPU, 0, disp_set_mode_ovl      ; +65 (5 bytes)
__display_get_mode:     VHOOK_DIRECT disp_get_mode_impl                 ; +70 (5 bytes)
__display_surface:      VHOOK_OVL OVL_ID_GPU, 0, disp_surface_ovl       ; +75 (5 bytes)

; =============================================================================
; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA)
; =============================================================================
SECTION DRV_DATA
disp_xfer_buf: ds 32

disp_front:         db MM_TEXT_PAGE
disp_back:          db MM_TEXT_PAGE
disp_flip_pend:     db 0
disp_frame_cnt:     dw 0
disp_cur_mode:      db DISPLAY_MODE_M16_640
disp_buffers:       db 1

if ($ & 1)
    db 0
endif

; =============================================================================
; РЕЗИДЕНТНЫЙ КОД + КОНФИГУРАЦИЯ (DRV_CODE)
; =============================================================================
SECTION DRV_CODE

disp_mode_count_impl:
    ld a, DISPLAY_MODE_COUNT
    or a
    ret

disp_get_mode_impl:
    ld a, (disp_cur_mode)
    or a
    ret

disp_flip_impl:
    ld a, (disp_state)
    cp DISP_STATE_READY
    jr nz, @not_ready
    ld a, (disp_buffers)
    cp 2
    jr c, @no_flip_needed
    di
    ld a, (disp_flip_pend)
    or a
    jr nz, @busy_ei
    ld a, 1
    ld (disp_flip_pend), a
    ei
@no_flip_needed:
    xor a
    ret
@busy_ei:
    ei
    ld a, ERR_BUSY
    scf
    ret
@not_ready:
    ld a, ERR_WRONG_STATE
    scf
    ret

disp_get_back_impl:
    ld a, (disp_flip_pend)
    or a
    jr nz, @busy
    ld a, (disp_back)
    ld e, a
    ld b, 4
    xor a
    ret
@busy:
    ld a, ERR_BUSY
    scf
    ret

disp_status_impl:
    di
    ld de, (disp_frame_cnt)
    ld a, (disp_flip_pend)
    ei
    or a
    ret

disp_pal_set_impl:
    push af
    push bc
    push hl
    ld c, a
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_PALETTE
    out (MMU_PORT_MMIO_PAGE), a
    ld a, PALETTE_CTRL_MODE_12BIT
    out (PALETTE_REG_CTRL), a
    ld a, c
    out (PALETTE_REG_INDEX), a
    ld a, l
    out (PALETTE_REG_DATA_LO), a
    ld a, h
    and 0x0F
    out (PALETTE_REG_DATA_HI), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    pop hl
    pop bc
    pop af
    xor a
    ret

disp_vblank_isr:
    ld hl, (disp_frame_cnt)
    inc hl
    ld (disp_frame_cnt), hl
    ld a, (disp_flip_pend)
    or a
    jr z, @no_flip
    ld a, (disp_front)
    ld b, a
    ld a, (disp_back)
    ld (disp_front), a
    ld c, a
    ld a, b
    ld (disp_back), a
    xor a
    ld (disp_flip_pend), a
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_HIGH_ADDRESS
    out (CRTC_PORT_ADDR), a
    ld a, c
    out (CRTC_PORT_DATA), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
@no_flip:
    ld hl, (disp_hook)
    ld a, h
    or l
    ret z
    ld de, (disp_frame_cnt)
    jp (hl)

disp_state:         db DISP_STATE_ABSENT
disp_hook:          dw 0
disp_mode:
    dw 320, 200
    db 8, 2
    db 0, 0

; =============================================================================
; КОД ИНИЦИАЛИЗАЦИИ, 9 РЕЖИМОВ И SURFACE В ОВЕРЛЕЕ (OVL_GPU_P1)
; =============================================================================
SECTION OVL_GPU_P1

; Таблица 9 режимов (по 12 байт на запись):
; +0: width (2), +2: height (2), +4: pitch (2), +6: bpp (1), +7: buffers (1),
; +8: caps (1), +9: crtc_mode (1), +10: front_page (1), +11: back_page (1)
disp_modes_tab:
    ; 0: DISPLAY_MODE_M16_640 (640x200, 1 bpp, pitch 80, CRTC mode 3, 0xFD)
    dw 640, 200, 80
    db 1, 1, SURF_CPU | SURF_DMA, 3, MM_TEXT_PAGE, MM_TEXT_PAGE
    ; 1: DISPLAY_MODE_M16_320 (320x200, 2 bpp, pitch 80, CRTC mode 4, 0xFD)
    dw 320, 200, 80
    db 2, 1, SURF_CPU | SURF_DMA, 4, MM_TEXT_PAGE, MM_TEXT_PAGE
    ; 2: DISPLAY_MODE_M16_160 (160x200, 4 bpp, pitch 80, CRTC mode 5, 0xFD)
    dw 160, 200, 80
    db 4, 1, SURF_CPU | SURF_DMA, 5, MM_TEXT_PAGE, MM_TEXT_PAGE
    ; 3: DISPLAY_MODE_M16_80  (80x200,  8 bpp, pitch 80, CRTC mode 5, 0xFD)
    dw 80,  200, 80
    db 8, 1, SURF_CPU | SURF_DMA, 5, MM_TEXT_PAGE, MM_TEXT_PAGE
    ; 4: DISPLAY_MODE_M32_640 (640x200, 2 bpp, pitch 160, CRTC mode 6, 0xFA)
    dw 640, 200, 160
    db 2, 1, SURF_DMA, 6, MM_GFX8_PAGE0, MM_GFX8_PAGE0
    ; 5: DISPLAY_MODE_M32_320 (320x200, 4 bpp, pitch 160, CRTC mode 7, 0xFA)
    dw 320, 200, 160
    db 4, 1, SURF_DMA, 7, MM_GFX8_PAGE0, MM_GFX8_PAGE0
    ; 6: DISPLAY_MODE_M32_160 (160x200, 8 bpp, pitch 160, CRTC mode 8, 0xFA)
    dw 160, 200, 160
    db 8, 1, SURF_DMA, 8, MM_GFX8_PAGE0, MM_GFX8_PAGE0
    ; 7: DISPLAY_MODE_M64_640 (640x200, 4 bpp, pitch 320, CRTC mode 9, 0xFA/0xFB)
    dw 640, 200, 320
    db 4, 2, SURF_DMA | SURF_GPU, 9, MM_GFX8_PAGE0, MM_GFX8_PAGE1
    ; 8: DISPLAY_MODE_M64_320 (320x200, 8 bpp, pitch 320, CRTC mode 10, 0xFA/0xFB)
    dw 320, 200, 320
    db 8, 2, SURF_DMA | SURF_GPU, 10, MM_GFX8_PAGE0, MM_GFX8_PAGE1

; A = mode_id -> IX = запись в disp_modes_tab (12 байт), CF=1 если неверный id
disp_get_mode_rec:
    cp DISPLAY_MODE_COUNT
    jr nc, @bad
    ld l, a
    ld h, 0
    add hl, hl                  ; *2
    add hl, hl                  ; *4
    ld d, h
    ld e, l
    add hl, hl                  ; *8
    add hl, de                  ; *12
    ld de, disp_modes_tab
    add hl, de
    push hl
    pop ix
    xor a
    ret
@bad:
    ld a, ERR_NOT_SUPPORTED
    scf
    ret

; A = mode_id, HL = display_mode_info_t *out (6 байт: width, height, bpp, buffers)
disp_mode_info_ovl:
    push ix
    push hl
    call disp_get_mode_rec
    pop de
    jr c, @mi_err
    push de                     ; [caller out_buf]
    ld hl, disp_xfer_buf
    ld a, (ix + 0)
    ld (hl), a
    inc hl
    ld a, (ix + 1)
    ld (hl), a
    inc hl
    ld a, (ix + 2)
    ld (hl), a
    inc hl
    ld a, (ix + 3)
    ld (hl), a
    inc hl
    ld a, (ix + 6)
    ld (hl), a
    inc hl
    ld a, (ix + 7)
    ld (hl), a
    ld hl, disp_xfer_buf
    pop de                      ; DE = caller out_buf
    ld bc, 6
    call drv_to_caller
    pop ix
    xor a
    ret
@mi_err:
    pop ix
    scf
    ret

; A = mode_id -> устанавливает режим CRTC и буферы
disp_set_mode_ovl:
    push ix
    ld c, a
    ld a, (disp_flip_pend)
    or a
    jr z, @not_busy
    pop ix
    ld a, ERR_BUSY
    scf
    ret
@not_busy:
    ld a, c
    call disp_get_mode_rec
    jr nc, @rec_ok
    pop ix
    scf
    ret
@rec_ok:
    ld a, c
    ld (disp_cur_mode), a
    ld a, (ix + 7)
    ld (disp_buffers), a
    ld a, (ix + 10)
    ld (disp_front), a
    ld a, (ix + 11)
    ld (disp_back), a
    xor a
    ld (disp_flip_pend), a
    ; Обновляем disp_mode (для совместимости CMD_GET_CONFIG)
    ld l, (ix + 0)
    ld h, (ix + 1)
    ld (disp_mode), hl
    ld l, (ix + 2)
    ld h, (ix + 3)
    ld (disp_mode + 2), hl
    ld a, (ix + 6)
    ld (disp_mode + 4), a
    ld a, (ix + 7)
    ld (disp_mode + 5), a
    ; Программируем CRTC и R19
    call disp_prog_crtc
    ld a, (disp_front)
    call disp_set_r19
    ; Устанавливаем VBlank ISR если ещё не готов
    ld a, (disp_state)
    cp DISP_STATE_READY
    jr z, @ready
    call disp_init_ovl
@ready:
    pop ix
    xor a
    ret

; A = which (0=FRONT, 1=BACK), HL = surface_t *out (10 байт)
disp_surface_ovl:
    push ix
    ld b, a                     ; B = which
    push hl
    ld a, (disp_cur_mode)
    call disp_get_mode_rec
    pop hl
    jr nc, @s_rec_ok
    pop ix
    scf
    ret
@s_rec_ok:
    ld a, b
    cp DISPLAY_BACK
    jr nz, @front
    ld a, (disp_flip_pend)
    or a
    jr z, @use_back
    pop ix
    ld a, ERR_BUSY
    scf
    ret
@use_back:
    ld a, (disp_back)
    jr @got_page
@front:
    ld a, (disp_front)
@got_page:
    push hl                     ; [caller out_buf]
    ld hl, disp_xfer_buf
    ld (hl), 0
    inc hl
    ld (hl), 0
    inc hl
    ld (hl), a
    inc hl
    ld (hl), 0
    inc hl
    ld a, (ix + 0)
    ld (hl), a
    inc hl
    ld a, (ix + 1)
    ld (hl), a
    inc hl
    ld a, (ix + 2)
    ld (hl), a
    inc hl
    ld a, (ix + 3)
    ld (hl), a
    inc hl
    ld a, (ix + 4)
    ld (hl), a
    inc hl
    ld a, (ix + 5)
    ld (hl), a
    inc hl
    ld a, (ix + 6)
    ld (hl), a
    inc hl
    ld a, (ix + 8)
    ld (hl), a
    ld hl, disp_xfer_buf
    pop de                      ; DE = caller out_buf
    ld bc, 12
    call drv_to_caller
    pop ix
    xor a
    ret

disp_info:
    dw disp_name
    db 1, 0
    dw API_STATIC_BIT | API_HAS_IRQ_BIT
    db IRQ_LINE_VBLANK, 0

disp_name:
    db "LX Display Driver", 0

disp_get_info_ovl:
    ld hl, disp_info
    xor a
    ret

disp_detect_ovl:
    ld a, (disp_state)
    or a
    jr nz, @ok
    ld a, DISP_STATE_PRESENT
    ld (disp_state), a
@ok:
    ld a, 1
    or a
    ret

disp_init_ovl:
    ld a, (disp_state)
    cp DISP_STATE_READY
    jr z, @init_done
    call disp_detect_ovl
    ld hl, 0
    ld (disp_frame_cnt), hl
    ld a, IRQ_LINE_VBLANK
    ld hl, disp_vblank_isr
    call __int_set_handler
    ld a, IRQ_LINE_VBLANK
    call __int_enable
    ld a, DISP_STATE_READY
    ld (disp_state), a
@init_done:
    xor a
    ret

disp_set_r19:
    ld c, a
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_HIGH_ADDRESS
    out (CRTC_PORT_ADDR), a
    ld a, c
    out (CRTC_PORT_DATA), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    ret

disp_deinit_ovl:
    ld a, IRQ_LINE_VBLANK
    call __int_disable
    ld a, IRQ_LINE_VBLANK
    ld hl, 0
    call __int_set_handler
    ld hl, 0
    ld (disp_hook), hl
    ld a, DISP_STATE_PRESENT
    ld (disp_state), a
    xor a
    ret
    
disp_wait_vblank_ovl:
    ld a, d
    or e
    jr nz, @frames
    ld de, 1
@frames:
@next:
    ld a, (disp_frame_cnt)
    ld b, a
    ld hl, 0
@spin:
    ld a, (disp_frame_cnt)
    cp b
    jr nz, @got
    dec hl
    ld a, h
    or l
    jr nz, @spin
    ld a, ERR_TIMEOUT
    scf
    ret
@got:
    dec de
    ld a, d
    or e
    jr nz, @next
    xor a
    ret
    disp_pal_load_ovl:
    push af
    push bc
    push de
    push hl
    ld e, a                     ; E = first palette index
    ld a, c
    or a
    jr z, @pal_done_all
    ld b, a                     ; B = remaining colors
@pal_chunk:
    ld a, b
    cp 16
    jr c, @pal_cnt_ok
    ld a, 16
@pal_cnt_ok:
    ld c, a                     ; C = chunk colors (1..16)
    ld a, b
    sub c
    ld b, a                     ; B = remaining after chunk
    push bc                     ; [rem_colors, chunk_colors]
    push de                     ; [E = cur_idx]
    ld a, c
    add a, a
    ld c, a
    ld b, 0                     ; BC = chunk_colors * 2 bytes
    ld de, disp_xfer_buf
    call drv_from_caller        ; HL advances automatically
    pop de                      ; E = cur_idx
    pop bc                      ; C = chunk_colors, B = rem_colors
    push hl                     ; [updated caller HL]
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_PALETTE
    out (MMU_PORT_MMIO_PAGE), a
    ld a, PALETTE_CTRL_MODE_12BIT
    out (PALETTE_REG_CTRL), a
    ld hl, disp_xfer_buf
@pal_loop:
    ld a, e
    out (PALETTE_REG_INDEX), a
    ld a, (hl)
    inc hl
    out (PALETTE_REG_DATA_LO), a
    ld a, (hl)
    inc hl
    and 0x0F
    out (PALETTE_REG_DATA_HI), a
    inc e
    dec c
    jr nz, @pal_loop
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    pop hl                      ; HL = updated caller HL
    ld a, b
    or a
    jr nz, @pal_chunk
@pal_done_all:
    pop hl
    pop de
    pop bc
    pop af
    xor a
    ret
    disp_command_ovl:
    cp CMD_RESET
    jr z, @cmd_reset
    cp CMD_STATUS
    jr z, @cmd_status
    cp CMD_GET_CAPABILITIES
    jr z, @cmd_caps
    cp CMD_SET_CONFIG
    jr z, @cmd_set_cfg
    cp CMD_GET_CONFIG
    jr z, @cmd_get_cfg
    cp DISP_CMD_BLANK
    jr z, @cmd_blank
    cp DISP_CMD_UNBLANK
    jr z, @cmd_unblank
    cp DISP_CMD_SET_HOOK
    jr z, @cmd_set_hook
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_reset:
    jp disp_init_ovl
@cmd_status:
    jp disp_status_impl
@cmd_caps:
@cmd_get_cfg:
    ex de, hl
    ld hl, disp_mode
    ld bc, 8
    ldir
    xor a
    ret
@cmd_set_cfg:
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld a, e
    cp 0x40
    jr nz, @bad_mode
    ld a, d
    cp 0x01
    jr nz, @bad_mode
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld a, e
    cp 200
    jr nz, @bad_mode
    ld a, d
    or a
    jr nz, @bad_mode
    ld a, (hl)
    cp 8
    jr nz, @bad_mode
    jp disp_init_ovl
@bad_mode:
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_blank:
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_VIDEO_CTRL
    out (CRTC_PORT_ADDR), a
    xor a
    out (CRTC_PORT_DATA), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    xor a
    ret
@cmd_unblank:
    ld a, (disp_cur_mode)
    jp disp_set_mode_ovl
@cmd_set_hook:
    ld a, i
    push af
    di
    ld (disp_hook), hl
    pop af
    ret po
    ei
    xor a
    ret

; Программирует CRTC напрямую из дескриптора режима IX (без вложенного ovl_call)
disp_prog_crtc:
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a

    ; 1. Базовые тайминги R0..R13 (12 пар)
    ld hl, disp_crtc_base
    ld b, 12
    ld c, CRTC_PORT_ADDR
@base_loop:
    ld a, (hl)
    out (c), a
    inc hl
    inc c
    ld a, (hl)
    out (c), a
    dec c
    inc hl
    djnz @base_loop

    ; 2. R18 (0x12): режим bpp (0x10 | log2(bpp))
    ld a, (ix + 6)              ; bpp: 1, 2, 4, 8
    ld b, 0x10                  ; 0x10 = 1 bpp
    cp 1
    jr z, @r18_ok
    inc b                       ; 0x11 = 2 bpp
    cp 2
    jr z, @r18_ok
    inc b                       ; 0x12 = 4 bpp
    cp 4
    jr z, @r18_ok
    inc b                       ; 0x13 = 8 bpp
@r18_ok:
    ld a, 0x12
    out (CRTC_PORT_ADDR), a
    ld a, b
    out (CRTC_PORT_DATA), a

    ; 3. R20 (0x14) и R21 (0x15): размер окна (16 КБ / 32 КБ / 64 КБ)
    ;    16 КБ (caps & SURF_CPU): R20 = 0x01, R21 = 0x00
    ;    32 КБ (pitch == 160):    R20 = 0x03, R21 = 0x01
    ;    64 КБ (pitch == 320):    R20 = 0x07, R21 = 0x02
    ld d, 0x01
    ld e, 0x00
    bit 0, (ix + 8)             ; SURF_CPU ?
    jr nz, @r20_ok
    ld d, 0x03
    ld e, 0x01
    ld a, (ix + 5)              ; старший байт pitch (320 = 0x0140 -> hi = 1)
    or a
    jr z, @r20_ok
    ld d, 0x07
    ld e, 0x02
@r20_ok:
    ld a, 0x14
    out (CRTC_PORT_ADDR), a
    ld a, d
    out (CRTC_PORT_DATA), a
    ld a, 0x15
    out (CRTC_PORT_ADDR), a
    ld a, e
    out (CRTC_PORT_DATA), a

    pop af
    out (MMU_PORT_MMIO_PAGE), a
    ret

disp_crtc_base:
    db 0x00, 63, 0x01, 40, 0x02, 46, 0x03, 142, 0x04, 38
    db 0x05, 0,  0x06, 25, 0x07, 30, 0x08, 0,   0x09, 7
    db 0x0C, 0,  0x0D, 0
