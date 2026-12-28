include "inc/bios/vhook.inc"
; =============================================================================
; PALETTE_12B.ASM - 12-bit RGB Palette Driver (Resident Stubs + OVL_VBUF_P1)
; For Aleste LX BIOS
; =============================================================================

module palette_12b

EXTERN ovl_call, OVL_ID_VBUF, drv_from_caller

; Регистры палитры в MMIO (страница 2)
defc PAL_REG_INDEX     = 0x00
defc PAL_REG_DATA_LO   = 0x01
defc PAL_REG_DATA_HI   = 0x02
defc PAL_REG_BORDER_LO = 0x03
defc PAL_REG_BORDER_HI = 0x04
defc PAL_REG_CTRL      = 0x05
defc PAL_REG_MODIFIER  = 0x06

; Биты управляющего регистра
defc PAL_CTRL_MOD_ENABLE  = 0x80
defc PAL_CTRL_MOD_XOR     = 0x40
defc PAL_CTRL_AUTOINC     = 0x20
defc PAL_CTRL_MODE_MASK   = 0x03

; Режимы палитры
defc PAL_MODE_12BIT    = 0x00
defc PAL_MODE_15BIT    = 0x01
defc PAL_MODE_CPC      = 0x02
defc PAL_MODE_MSX      = 0x03
defc PAL_MODE_YJK      = 0x04

; Команды для palette_command
defc PAL_CMD_SET_MODE      = 0x10
defc PAL_CMD_SET_MODIFIER  = 0x11
defc PAL_CMD_SET_AUTOINC   = 0x12
defc PAL_CMD_SAVE_STATE    = 0x20
defc PAL_CMD_RESTORE_STATE = 0x21

; Системные порты
defc PORT_MMIO_PAGE    = 0xEA          ; MMU v4a: MMIO page of the supervisor (before, F1h)

; -----------------------------------------------------------------------------
; VTable конкретного драйвера
; -----------------------------------------------------------------------------

SECTION DRV_VTABLE
ALIGN 32

PUBLIC __palette_12b_vtable

__palette_12b_vtable:
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_detect_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_install_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_get_info_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_command_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_uninstall_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_set_color_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_set_border_ovl
    VHOOK_OVL OVL_ID_VBUF, 0, _palette_12b_load_ovl

; -----------------------------------------------------------------------------
; Данные драйвера (в резидентной DRV_DATA)
; -----------------------------------------------------------------------------

SECTION DRV_DATA
pal12b_xfer_buf: ds 32

_palette_12b_info:
    dw @name
    db 1, 0        ; Версия 1.0
    dw 0x0002      ; Флаги: DRIVER_FLAG_STATIC
    db 0           ; Нет IRQ
    db 0           ; Резерв
@name:
    db "PALETTE 12-bit RGB", 0

_current_mode:       db PAL_MODE_12BIT
_current_modifier:   db 0
_current_autoinc:    db 0
_current_border:     dw 0x0888
_state_buffer:
    ds 64

if ($ & 1)
    db 0
endif

; -----------------------------------------------------------------------------
; Резидентные переходники (DRV_CODE)
; -----------------------------------------------------------------------------

; -----------------------------------------------------------------------------
; Код в оверлее (OVL_VBUF_P1, сегмент B0h)
; -----------------------------------------------------------------------------

SECTION OVL_VBUF_P1

_select_mmio_page:
    push af
    ld a, 2
    out (PORT_MMIO_PAGE), a
    pop af
    ret

_update_control_reg:
    push af
    push bc
    call _select_mmio_page
    ld a, (_current_autoinc)
    rlca
    rlca
    rlca
    rlca
    rlca
    ld b, a
    ld a, (_current_modifier)
    and 0x01
    rlca
    rlca
    rlca
    rlca
    rlca
    rlca
    or b
    ld b, a
    ld a, (_current_mode)
    and PAL_CTRL_MODE_MASK
    or b
    out (PAL_REG_CTRL), a
    pop bc
    pop af
    ret

_palette_12b_detect_ovl:
    call _select_mmio_page
    ld a, 0xAA
    out (PAL_REG_INDEX), a
    in a, (PAL_REG_INDEX)
    cp 0xAA
    jr nz, @not_found
    xor a
    ret
@not_found:
    ld a, 11
    scf
    ret

_palette_12b_install_ovl:
    call _select_mmio_page
    ld a, PAL_MODE_12BIT
    ld (_current_mode), a
    xor a
    ld (_current_autoinc), a
    ld (_current_modifier), a
    call _update_control_reg
    ld hl, (_current_border)
    ld c, l
    ld b, h
    call _palette_12b_set_border_ovl
    xor a
    ret

_palette_12b_get_info_ovl:
    ld hl, _palette_12b_info
    ret

_palette_12b_command_ovl:
    cp PAL_CMD_SET_MODE
    jr z, @cmd_set_mode
    cp PAL_CMD_SET_MODIFIER
    jr z, @cmd_set_modifier
    cp PAL_CMD_SET_AUTOINC
    jr z, @cmd_set_autoinc
    cp PAL_CMD_SAVE_STATE
    jr z, @cmd_save_state
    cp PAL_CMD_RESTORE_STATE
    jr z, @cmd_restore_state
    ld a, 1
    scf
    ret

@cmd_set_mode:
    ld a, l
    and 0x0F
    cp 5
    jr nc, @invalid_mode
    ld (_current_mode), a
    call _update_control_reg
    xor a
    ret

@cmd_set_modifier:
    ld a, l
    and 0x01
    ld (_current_modifier), a
    ld a, h
    call _select_mmio_page
    out (PAL_REG_MODIFIER), a
    call _update_control_reg
    xor a
    ret

@cmd_set_autoinc:
    ld a, l
    and 0x01
    ld (_current_autoinc), a
    call _update_control_reg
    xor a
    ret

@cmd_save_state:
    push hl
    pop de
    ld hl, _current_mode
    ld bc, 64
    ldir
    xor a
    ret

@cmd_restore_state:
    push hl
    pop de
    ld hl, _state_buffer
    ld bc, 64
    ldir
    ld a, (_current_mode)
    call _select_mmio_page
    out (PAL_REG_CTRL), a
    ld a, (_current_modifier)
    call _select_mmio_page
    out (PAL_REG_MODIFIER), a
    xor a
    ret

@invalid_mode:
    ld a, 2
    scf
    ret

_palette_12b_uninstall_ovl:
    call _select_mmio_page
    xor a
    out (PAL_REG_CTRL), a
    out (PAL_REG_MODIFIER), a
    ld bc, 0x0888
    call _palette_12b_set_border_ovl
    xor a
    ret

_palette_12b_set_color_ovl:
    call _select_mmio_page
    out (PAL_REG_INDEX), a
    ld a, c
    out (PAL_REG_DATA_LO), a
    ld a, b
    out (PAL_REG_DATA_HI), a
    xor a
    ret

_palette_12b_set_border_ovl:
    call _select_mmio_page
    ld a, c
    out (PAL_REG_BORDER_LO), a
    ld a, b
    out (PAL_REG_BORDER_HI), a
    ld (_current_border), bc
    xor a
    ret

_palette_12b_load_ovl:
    ld a, b
    or a
    jr z, @done
    ld e, c                     ; E = current index
@p12_chunk:
    ld a, b
    cp 16
    jr c, @p12_cnt_ok
    ld a, 16
@p12_cnt_ok:
    ld c, a                     ; C = chunk colors (1..16)
    ld a, b
    sub c
    ld b, a                     ; B = remaining colors
    push bc                     ; [rem, chunk]
    push de                     ; [E = index]
    ld a, c
    add a, a
    ld c, a
    ld b, 0                     ; BC = chunk * 2 bytes
    ld de, pal12b_xfer_buf
    call drv_from_caller        ; HL advances automatically
    pop de                      ; E = index
    pop bc                      ; C = chunk, B = rem
    push hl                     ; [updated caller HL]
    push bc
    call _select_mmio_page
    ld a, e
    out (PAL_REG_INDEX), a
    ld hl, pal12b_xfer_buf
    ld a, (_current_autoinc)
    or a
    jr nz, @loop_autoinc
@loop_manual:
    ld a, (hl)
    inc hl
    out (PAL_REG_DATA_LO), a
    ld a, (hl)
    inc hl
    out (PAL_REG_DATA_HI), a
    in a, (PAL_REG_INDEX)
    inc a
    out (PAL_REG_INDEX), a
    inc e
    dec c
    jr nz, @loop_manual
    jr @chunk_next
@loop_autoinc:
    ld a, (hl)
    inc hl
    out (PAL_REG_DATA_LO), a
    ld a, (hl)
    inc hl
    out (PAL_REG_DATA_HI), a
    inc e
    dec c
    jr nz, @loop_autoinc
@chunk_next:
    pop bc
    pop hl                      ; HL = updated caller HL
    ld a, b
    or a
    jr nz, @p12_chunk
@done:
    xor a
    ret
