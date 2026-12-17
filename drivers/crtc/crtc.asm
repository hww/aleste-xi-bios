; ==============================================================================
; CRTC 6845 DRIVER (ALESTE LX) - SINGLETON DRIVER (Resident Stubs + OVL_VBUF_P1)
; ==============================================================================

include "../../inc/hardware/ports_aleste.inc"
include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

EXTERN ovl_call, OVL_ID_VBUF

; Базовые команды для всех драйверов
defc CRTC_CMD_RESET    = 0x00
defc CRTC_CMD_STATUS   = 0x01
defc CRTC_CMD_SUSPEND  = 0x02
defc CRTC_CMD_RESUME   = 0x03

; Диапазоны команд по устройствам
defc CRTC_CMD_VIDEO_BASE      = 0x10
defc CRTC_CMD_AUDIO_BASE      = 0x20
defc CRTC_CMD_STORAGE_BASE    = 0x30
defc CRTC_CMD_MMU_BASE        = 0x60

; Флаги драйверов
defc CRTC_FLAG_IRQ_BIT     = 1 << 0
defc CRTC_FLAG_STATIC_BIT  = 1 << 1
defc CRTC_FLAG_DMA_BIT     = 1 << 2
defc CRTC_FLAG_BANKED_BIT  = 1 << 3
defc CRTC_FLAG_POWER_SAVE  = 1 << 4

; ===================================================================
; ТАБЛИЦА ПЕРЕХОДОВ (15 байт + специфичные методы)
; ===================================================================
PUBLIC __crtc_vtable
PUBLIC __crtc_detect, __crtc_install, __crtc_get_info, __crtc_command
PUBLIC __crtc_uninstall, __crtc_set_mode, __crtc_set_view

SECTION DRV_VTABLE
align 32

__crtc_vtable:
__crtc_detect:      jp crtc_detect       ; +0  - проверка наличия
__crtc_install:     jp crtc_install      ; +3  - инициализация
__crtc_get_info:    jp crtc_get_info     ; +6  - информация
__crtc_command:     jp crtc_command      ; +9  - универсальные команды
__crtc_uninstall:   jp crtc_uninstall    ; +12 - выгрузка
; Специфичные методы CRTC
__crtc_set_mode:    jp crtc_set_mode     ; +15 - установка видеорежима
__crtc_set_view:    jp crtc_set_view     ; +18 - установка адреса отображения
__crtc_vtable_end:

; ===================================================================
; ДАННЫЕ ДРАЙВЕРА (в резидентной DRV_DATA)
; ===================================================================
SECTION DRV_DATA

DEPENDS_ON:
    db "MMU", 0
    db 0

crtc_current_mode:  db 0xFF        ; 0xFF = неинициализировано
crtc_lock_count:    db 0           ; Счётчик блокировок

crtc_info:
    dw @name
    db 1, 0                        ; Версия 1.0
    dw CRTC_FLAG_STATIC_BIT        ; Статическое устройство
    db 0                           ; IRQ не используем
    db 0                           ; резерв
@name:
    db "CRTC 6845 v1.0", 0

if ($ & 1)
    db 0
endif

; ===================================================================
; РЕЗИДЕНТНЫЕ ПЕРЕХОДНИКИ (DRV_CODE)
; ===================================================================
SECTION DRV_CODE

crtc_detect:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_detect_ovl

crtc_install:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_install_ovl

crtc_get_info:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_get_info_ovl

crtc_command:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_command_ovl

crtc_uninstall:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_uninstall_ovl

crtc_set_mode:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_set_mode_ovl

crtc_set_view:
    call ovl_call
    db OVL_ID_VBUF, 0
    dw crtc_set_view_ovl

; ===================================================================
; КОД И ТАБЛИЦЫ РЕЖИМОВ В ОВЕРЛЕЕ (OVL_VBUF_P1, сегмент B0h)
; ===================================================================
SECTION OVL_VBUF_P1

crtc_detect_ovl:
    call crtc_select_page
    push bc
    ld a, 0x0C
    out (CRTC_PORT_ADDR), a
    ld a, 0x55
    out (CRTC_PORT_DATA), a
    ld a, 0x0C
    out (CRTC_PORT_ADDR), a
    in a, (CRTC_PORT_DATA)
    cp 0x55
    jr nz, @not_found
    ld a, 1
    and a
    pop bc
    ret
@not_found:
    xor a
    scf
    pop bc
    ret

crtc_install_ovl:
    ld a, 0
    call crtc_set_mode_ovl
    xor a
    ret

crtc_get_info_ovl:
    ld hl, crtc_info
    xor a
    ret

crtc_command_ovl:
    cp CRTC_CMD_RESET
    jp z, crtc_install_ovl
    cp CMD_VIDEO_BASE + 0
    jr z, @write_reg
    cp CMD_VIDEO_BASE + 1
    jr z, @read_reg
    cp CMD_VIDEO_BASE + 2
    jr z, @wait_vsync
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@write_reg:
    call crtc_select_page
    ld a, b
    out (CRTC_PORT_ADDR), a
    ld a, c
    out (CRTC_PORT_DATA), a
    xor a
    ret
@read_reg:
    call crtc_select_page
    ld a, b
    out (CRTC_PORT_ADDR), a
    in a, (CRTC_PORT_DATA)
    or a
    ret
@wait_vsync:
    xor a
    ret

crtc_uninstall_ovl:
    call crtc_select_page
    ld hl, crtc_safe_regs
    ld b, 16
    ld c, CRTC_PORT_ADDR
@reset_loop:
    ld a, (hl)
    out (c), a
    inc hl
    inc c
    ld a, (hl)
    out (c), a
    dec c
    inc hl
    djnz @reset_loop
    xor a
    ret

crtc_set_mode_ovl:
    push af
    call crtc_select_page
    pop af
    ld (crtc_current_mode), a
    call get_mode_table
    ld b, (hl)
    inc hl
    ld c, CRTC_PORT_ADDR
@write_loop:
    ld a, (hl)
    out (c), a
    inc hl
    inc c
    ld a, (hl)
    out (c), a
    dec c
    inc hl
    djnz @write_loop
    xor a
    ret

crtc_set_view_ovl:
    call crtc_select_page
    ld a, CRTC_REG_START_H
    out (CRTC_PORT_ADDR), a
    ld a, h
    out (CRTC_PORT_DATA), a
    ld a, CRTC_REG_START_L
    out (CRTC_PORT_ADDR), a
    ld a, l
    out (CRTC_PORT_DATA), a
    xor a
    ret

crtc_select_page:
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ret

get_mode_table:
    ld l, a
    ld h, 0
    add hl, hl
    ld de, __crtc_mode_tables
    add hl, de
    ld e, (hl)
    inc hl
    ld d, (hl)
    ex de, hl
    ret

crtc_safe_regs:
    db 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x03, 0x00
    db 0x04, 0x00, 0x05, 0x00, 0x06, 0x00, 0x07, 0x00
    db 0x08, 0x00, 0x09, 0x00, 0x0A, 0x00, 0x0B, 0x00
    db 0x0C, 0x00, 0x0D, 0x00, 0x0E, 0x00, 0x0F, 0x00

include "crtc_modes.asm"
