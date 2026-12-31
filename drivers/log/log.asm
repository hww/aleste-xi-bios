; =============================================================================
; LOG.ASM - Системный драйвер отладочного логгера поверх порта 0xE4 (DBG_PORT_DATA)
; Реализация в оверлее OVL_ENV_P1 (0 байт в DRV_CODE), управление через DRV_VTABLE.
; =============================================================================

module log_driver

include "inc/hardware/ports_aleste.inc"
include "inc/bios/errors.inc"
include "inc/bios/vhook.inc"
include "inc/bios/dbg.inc"

EXTERN ovl_call, OVL_ID_ENV, ovl_p1_caller
EXTERN dbg_putc, dbg_puts

; ---- Уровни логирования ----
defc LOG_LEVEL_DEBUG    = 0
defc LOG_LEVEL_INFO     = 1
defc LOG_LEVEL_WARN     = 2
defc LOG_LEVEL_ERR      = 3
defc LOG_LEVEL_OFF      = 4

; ---- Команды log_command() ----
defc CMD_RESET          = 0x00
defc CMD_STATUS         = 0x01
defc CMD_GET_CAPABILITIES = 0x04
defc LOG_CMD_SET_LEVEL  = 0x20  ; E = min_level (0..4)
defc LOG_CMD_GET_LEVEL  = 0x21  ; -> A = min_level
defc LOG_CMD_GET_COUNT  = 0x22  ; -> HL = количество записанных сообщений

; =============================================================================
; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 6 записей = 30 байт)
; =============================================================================
SECTION DRV_VTABLE

PUBLIC __log_vtable
PUBLIC __log_detect, __log_init, __log_deinit, __log_get_info, __log_command, __log_write

__log_vtable:
__log_detect:       VHOOK_DIRECT log_detect_impl                    ; +0  (5 bytes)
__log_init:         VHOOK_OVL OVL_ID_ENV, 0, log_init_ovl           ; +5  (5 bytes)
__log_deinit:       VHOOK_OVL OVL_ID_ENV, 0, log_deinit_ovl         ; +10 (5 bytes)
__log_get_info:     VHOOK_OVL OVL_ID_ENV, 0, log_get_info_ovl       ; +15 (5 bytes)
__log_command:      VHOOK_OVL OVL_ID_ENV, 0, log_command_ovl        ; +20 (5 bytes)
__log_write:        VHOOK_OVL OVL_ID_ENV, 0, log_write_ovl          ; +25 (5 bytes)

; =============================================================================
; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA — 6 байт)
; =============================================================================
SECTION DRV_DATA

log_min_level:      db LOG_LEVEL_DEBUG
log_inited:         db 0
log_msg_count:      dw 0
log_xfer_buf:       ds 80

; =============================================================================
; РЕЗИДЕНТНЫЙ КОД (DRV_CODE — только detect, 4 байта)
; =============================================================================
SECTION DRV_CODE

log_detect_impl:
    ld a, 1
    or a
    ret

; =============================================================================
; ОВЕРЛЕЙНАЯ РЕАЛИЗАЦИЯ (OVL_ENV_P1)
; =============================================================================
SECTION OVL_ENV_P1

log_info:
    dw log_name
    db 1, 0
    dw 0x0002                   ; API_STATIC_BIT
    db 0xFF, 0
log_name:
    db "LX Debug Port Logger", 0

log_level_chars:
    db "DIWE"

log_get_info_ovl:
    ld hl, log_info
    xor a
    ret

log_init_ovl:
    ld a, LOG_LEVEL_DEBUG
    ld (log_min_level), a
    ld hl, 0
    ld (log_msg_count), hl
    ld a, 1
    ld (log_inited), a
    xor a
    ret

log_deinit_ovl:
    xor a
    ld (log_inited), a
    ret

log_command_ovl:
    cp CMD_RESET
    jr z, @cmd_reset
    cp CMD_STATUS
    jr z, @cmd_status
    cp CMD_GET_CAPABILITIES
    jr z, @cmd_caps
    cp LOG_CMD_SET_LEVEL
    jr z, @cmd_set_lvl
    cp LOG_CMD_GET_LEVEL
    jr z, @cmd_get_lvl
    cp LOG_CMD_GET_COUNT
    jr z, @cmd_get_cnt
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_reset:
    jp log_init_ovl
@cmd_status:
    ld a, (log_inited)
    or a
    ret
@cmd_caps:
    ld a, 1
    or a
    ret
@cmd_set_lvl:
    ld a, e
    cp LOG_LEVEL_OFF + 1
    jr nc, @bad_param
    ld (log_min_level), a
    xor a
    ret
@cmd_get_lvl:
    ld a, (log_min_level)
    or a
    ret
@cmd_get_cnt:
    ld hl, (log_msg_count)
    xor a
    ret
@bad_param:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; ---- __log_write(A = level 0..3, HL = ASCIIZ string in caller space) ----
log_write_ovl:
    cp LOG_LEVEL_OFF
    jr nc, @lw_bad
    ld b, a
    ld a, (log_min_level)
    cp b
    jr z, @lw_go
    jr c, @lw_go
    xor a                       ; отфильтровано по уровню
    ret
@lw_go:
    push bc                     ; B = level
    ; Безопасное копирование строки из пространства вызывающего (не трогая Окно 1 оверлея!)
    ld de, log_xfer_buf
    ld c, 79
    ld a, h
    cp 0x40
    jr c, @copy_direct          ; < 0x4000: Окно 0 вызывающего всё ещё замаплено
    cp 0x80
    jr nc, @copy_direct         ; >= 0x8000: Окно 2/3 вызывающего замаплено
    ; 0x4000..0x7FFF: временно мапим банк 1 вызывающего в Окно 2 (0x8000..0xBFFF)
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (ovl_p1_caller)
    out (MMU_PORT_BANK_2), a
    set 7, h
    res 6, h                    ; 0x4000..0x7FFF -> 0x8000..0xBFFF
@cp_w2:
    ld a, (hl)
    ld (de), a
    or a
    jr z, @cp_w2_done
    inc hl
    inc de
    dec c
    jr nz, @cp_w2
@cp_w2_done:
    pop af
    out (MMU_PORT_BANK_2), a
    jr @copy_end
@copy_direct:
    ld a, (hl)
    ld (de), a
    or a
    jr z, @copy_end
    inc hl
    inc de
    dec c
    jr nz, @copy_direct
@copy_end:
    xor a
    ld (log_xfer_buf + 79), a
    pop bc

    ; Вывод префикса "[L] " в порт 0xE4
    ld a, '['
    call dbg_putc
    ld e, b
    ld d, 0
    ld hl, log_level_chars
    add hl, de
    ld a, (hl)
    call dbg_putc
    ld a, ']'
    call dbg_putc
    ld a, ' '
    call dbg_putc

    ; Вывод текста сообщения до 0
    ld hl, log_xfer_buf
@lw_loop:
    ld a, (hl)
    or a
    jr z, @lw_eol
    call dbg_putc
    inc hl
    jr @lw_loop
@lw_eol:
    ld a, 13
    call dbg_putc
    ld a, 10
    call dbg_putc

    ld hl, (log_msg_count)
    inc hl
    ld (log_msg_count), hl
    xor a
    ret
@lw_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
