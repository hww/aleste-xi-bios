include "inc/bios/vhook.inc"
; =============================================================================
; KBD_LX.ASM - Клавиатура режима LX (MMIO страница 8, FF0400, MMU v4a порт EAh)
; Хранит 256-битное поле состояний (32 байта) и кольцевой буфер событий USB HID.
; =============================================================================

module kbd_lx

include "inc/hardware/ports_aleste.inc"

defc KIN_PAGE       = 8
defc KIN_STATUS     = 0x00
defc KIN_FLAGS      = 0x01
defc KIN_CODE       = 0x02
defc KIN_CTRL       = 0x03
defc KIN_LAYOUT     = 0x04
defc KIN_ROW        = 0x10
defc KIN_IRQ_LINE   = 7

; Флаги key_event_t.flags
defc EV_DOWN        = 0x01
defc EV_REPEAT      = 0x02
defc MOD_SHIFT      = 0x10
defc MOD_CTRL       = 0x20
defc MOD_ALT        = 0x40
defc MOD_ALTGR      = 0x80

; Локи (kbd_locks)
defc LOCK_CAPS      = 0x01
defc LOCK_NUM       = 0x02
defc LOCK_SCROLL    = 0x04

defc KEY_EV_DOWN    = EV_DOWN
defc KEY_EV_REPEAT  = EV_REPEAT
defc KEY_MOD_SHIFT  = MOD_SHIFT
defc KEY_MOD_CTRL   = MOD_CTRL
defc KEY_MOD_ALT    = MOD_ALT
defc KEY_MOD_ALTGR  = MOD_ALTGR
defc KBD_LOCK_CAPS  = LOCK_CAPS
defc KBD_LOCK_NUM   = LOCK_NUM
defc KBD_LOCK_SCROLL = LOCK_SCROLL

EXTERN __int_set_handler, __int_enable, __int_disable

SECTION DRV_CODE

PUBLIC _ctrl_c_pressed
PUBLIC __kbd_lx_vtable

__kbd_lx_vtable:
    VHOOK_DIRECT kbd_lx_detect
    VHOOK_DIRECT kbd_lx_install
    VHOOK_DIRECT kbd_lx_get_info
    VHOOK_DIRECT kbd_lx_command
    VHOOK_DIRECT kbd_lx_uninstall
    VHOOK_DIRECT kbd_lx_hit_stub
    VHOOK_DIRECT kbd_lx_getc_stub
    VHOOK_DIRECT kbd_lx_shift_state
    VHOOK_DIRECT kbd_lx_row
    VHOOK_DIRECT kbd_lx_get_event
    VHOOK_DIRECT kbd_lx_is_down
    VHOOK_DIRECT kbd_lx_locks


kbd_lx_detect:
    ld a, KIN_PAGE
    out (MMU_PORT_MMIO_PAGE), a
    in a, (KIN_CTRL)
    ld c, a
    ld a, 0x5A
    out (KIN_CTRL), a
    in a, (KIN_CTRL)
    ld b, a
    ld a, c
    out (KIN_CTRL), a
    ld a, b
    cp 0x5A
    ld a, 1
    ret z
    xor a
    ret

kbd_lx_install:
    di
    xor a
    ld (_ctrl_c_pressed), a
    ld (ev_head), a
    ld (ev_tail), a
    ld (mods), a
    ld (locks), a
    ld hl, kbd_state
    ld de, kbd_state + 1
    ld (hl), 0
    ld bc, 31
    ldir
    ld a, KIN_PAGE
    out (MMU_PORT_MMIO_PAGE), a
    in a, (KIN_LAYOUT)
    and 1
    ld (layout), a
    in a, (KIN_STATUS)
kin_drain:
    in a, (KIN_STATUS)
    rrca
    jr nc, kin_empty
    in a, (KIN_CODE)
    jr kin_drain
kin_empty:
    ei
    ld a, KIN_IRQ_LINE
    ld hl, kbd_isr
    call __int_set_handler
    ld a, KIN_PAGE
    out (MMU_PORT_MMIO_PAGE), a
    ld a, 1
    out (KIN_CTRL), a
    ld a, KIN_IRQ_LINE
    call __int_enable
    xor a
    ret

kbd_lx_uninstall:
    ld a, KIN_IRQ_LINE
    call __int_disable
    ld a, KIN_PAGE
    out (MMU_PORT_MMIO_PAGE), a
    xor a
    out (KIN_CTRL), a
    ret

kbd_lx_get_info:
    ld hl, info
    ret

kbd_lx_command:
    cp 1
    jr nz, cmd_get
    ld a, l
    and 1
    ld (layout), a
cmd_get:
    ld a, (layout)
    ld l, a
    ld h, 0
    ret

kbd_lx_hit_stub:
kbd_lx_getc_stub:
    xor a
    ret

kbd_lx_shift_state:
    ld a, (mods)
    ld c, 0
    bit 4, a
    jr z, @no_sh
    set 0, c
@no_sh:
    bit 5, a
    jr z, @no_ct
    set 1, c
@no_ct:
    ld a, (locks)
    bit 0, a
    jr z, @no_cp
    set 2, c
@no_cp:
    ld a, c
    ret

kbd_lx_row:
    and 0x0F
    or KIN_ROW
    ld c, a
    ld a, KIN_PAGE
    out (MMU_PORT_MMIO_PAGE), a
    in a, (c)
    ret

; ---- kbd_lx_is_down(A = hid_code) -> A = 1 если нажата, 0 если отпущена ----
kbd_lx_is_down:
    ld c, a
    rrca
    rrca
    rrca
    and 0x1F
    ld e, a
    ld d, 0
    ld hl, kbd_state
    add hl, de
    ld b, (hl)              ; B = байт состояния
    ld a, c
    and 0x07
    ld c, a
    ld a, 0x01
    jr z, @mask_ok
@mk_bit:
    rlca
    dec c
    jr nz, @mk_bit
@mask_ok:
    and b                   ; A != 0 если бит установлен
    ld a, 0
    ret z
    inc a                   ; A = 1
    ret

; ---- __kbd_locks() -> A = LOCK_* ----
kbd_lx_locks:
    ld a, (locks)
    ret

; ---- __kbd_get_event(HL = key_event_t *) -> A = 1 если событие прочитано, 0 если пусто ----
kbd_lx_get_event:
    di
    ld a, (ev_head)
    ld b, a
    ld a, (ev_tail)
    cp b
    jr z, @empty
    ld e, a
    ld d, 0
    push hl
    ld hl, ev_ring
    add hl, de
    add hl, de                  ; *2 (2 байта на событие)
    ld c, (hl)
    inc hl
    ld b, (hl)
    pop hl
    ld (hl), c                  ; code
    inc hl
    ld (hl), b                  ; flags
    inc a
    and 31
    ld (ev_tail), a
    ei
    ld a, 1
    ret
@empty:
    ei
    xor a
    ret

; ---- ISR: считывает PS/2 код, переводит в USB HID, обновляет kbd_state и кольцо событий ----
kbd_isr:
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, KIN_PAGE
    out (MMU_PORT_MMIO_PAGE), a
@loop:
    in a, (KIN_STATUS)
    rrca
    jr nc, @done
    in a, (KIN_FLAGS)
    ld b, a                     ; bit 0 = down, bit 1 = extended (E0)
    in a, (KIN_CODE)
    ld c, a
    call kbd_process_ps2
    jr @loop
@done:
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    ret

kbd_process_ps2:
    bit 1, b
    jr nz, @ext
    ld a, c
    cp 0x80
    ret nc
    ld e, a
    ld d, 0
    ld hl, ps2_to_hid
    add hl, de
    ld a, (hl)
    jr @got_hid
@ext:
    ld hl, ps2_ext_to_hid
@ext_scan:
    ld a, (hl)
    or a
    ret z
    inc hl
    cp c
    ld a, (hl)
    inc hl
    jr nz, @ext_scan
@got_hid:
    or a
    ret z
    ld c, a                     ; C = HID code
    ; Обновляем бит в kbd_state[C >> 3]
    ld a, c
    rrca
    rrca
    rrca
    and 0x1F
    ld e, a
    ld d, 0
    ld hl, kbd_state
    add hl, de
    ld a, c
    and 0x07
    ld d, a
    inc d
    ld a, 0x80
@mk_mask:
    rlca
    dec d
    jr nz, @mk_mask             ; A = (1 << (C & 7))
    ld d, a
    bit 0, b
    jr z, @key_up
    ld a, (hl)
    and d
    ld e, 0
    jr z, @not_rep
    ld e, EV_REPEAT
@not_rep:
    ld a, (hl)
    or d
    ld (hl), a
    ld a, e
    or EV_DOWN
    ld e, a                     ; E = EV_DOWN [| EV_REPEAT]
    jr @upd_mods
@key_up:
    ld a, d
    cpl
    and (hl)
    ld (hl), a
    ld e, 0                     ; E = 0 (key up)
@upd_mods:
    ; Обновляем модификаторы и CapsLock
    ld a, c
    cp 0x39                     ; KEY_CAPS
    jr nz, @chk_mods
    bit 0, e
    jr z, @push_ev
    bit 1, e
    jr nz, @push_ev
    ld a, (locks)
    xor LOCK_CAPS
    ld (locks), a
    jr @push_ev
@chk_mods:
    cp 0xE0
    jr c, @chk_ctrlc
    cp 0xE8
    jr nc, @chk_ctrlc
    ; Пересчитываем маску модификаторов из kbd_state[0x1C] (0xE0..0xE7)
    ld a, (kbd_state + 0x1C)
    ld d, 0
    bit 1, a                    ; LSHIFT (0xE1)
    jr z, @m1
    set 4, d
@m1:
    bit 5, a                    ; RSHIFT (0xE5)
    jr z, @m2
    set 4, d
@m2:
    bit 0, a                    ; LCTRL (0xE0)
    jr z, @m3
    set 5, d
@m3:
    bit 4, a                    ; RCTRL (0xE4)
    jr z, @m4
    set 5, d
@m4:
    bit 2, a                    ; LALT (0xE2)
    jr z, @m5
    set 6, d
@m5:
    bit 6, a                    ; RALT / ALTGR (0xE6)
    jr z, @m6
    set 7, d
@m6:
    ld a, d
    ld (mods), a
@chk_ctrlc:
    ; Проверка Ctrl+C (KEY_C = 0x06 при нажатии с MOD_CTRL)
    ld a, c
    cp 0x06
    jr nz, @push_ev
    bit 0, e
    jr z, @push_ev
    ld a, (mods)
    and MOD_CTRL
    jr z, @push_ev
    ld a, 1
    ld (_ctrl_c_pressed), a
    ret
@push_ev:
    ld a, (mods)
    or e
    ld d, a                     ; D = flags (EV_* | MOD_*)
    ld a, (ev_head)
    ld e, a
    inc a
    and 31
    ld b, a
    ld a, (ev_tail)
    cp b
    ret z
    push de
    ld d, 0
    ld hl, ev_ring
    add hl, de
    add hl, de
    pop de
    ld (hl), c                  ; code
    inc hl
    ld (hl), d                  ; flags
    ld a, b
    ld (ev_head), a
    ret

; ---- Таблица PS/2 Set 2 (0x00..0x7F) -> USB HID ----
ps2_to_hid:
    db 0x00, 0x42, 0x00, 0x3E, 0x3C, 0x3A, 0x3B, 0x45, 0x00, 0x43, 0x41, 0x3F, 0x3D, 0x2B, 0x35, 0x00
    db 0x00, 0xE2, 0xE1, 0x00, 0xE0, 0x14, 0x1E, 0x00, 0x00, 0x00, 0x1D, 0x16, 0x04, 0x1A, 0x1F, 0x00
    db 0x00, 0x06, 0x1B, 0x07, 0x08, 0x21, 0x20, 0x00, 0x00, 0x2C, 0x19, 0x09, 0x17, 0x15, 0x22, 0x00
    db 0x00, 0x11, 0x05, 0x0B, 0x0A, 0x1C, 0x23, 0x00, 0x00, 0x00, 0x10, 0x0D, 0x18, 0x24, 0x25, 0x00
    db 0x00, 0x36, 0x0E, 0x0C, 0x12, 0x27, 0x26, 0x00, 0x00, 0x37, 0x38, 0x0F, 0x33, 0x13, 0x2D, 0x00
    db 0x00, 0x00, 0x34, 0x00, 0x2F, 0x2E, 0x00, 0x00, 0x39, 0xE5, 0x28, 0x30, 0x00, 0x31, 0x00, 0x00
    db 0x00, 0x64, 0x00, 0x00, 0x00, 0x00, 0x2A, 0x00, 0x00, 0x59, 0x00, 0x5C, 0x5F, 0x00, 0x00, 0x00
    db 0x62, 0x63, 0x5A, 0x5D, 0x5E, 0x60, 0x29, 0x53, 0x44, 0x57, 0x5B, 0x56, 0x55, 0x61, 0x47, 0x00

; ---- Расширенные коды PS/2 (E0 xx) -> USB HID ----
ps2_ext_to_hid:
    db 0x75, 0x52   ; UP
    db 0x72, 0x51   ; DOWN
    db 0x6B, 0x50   ; LEFT
    db 0x74, 0x4F   ; RIGHT
    db 0x6C, 0x4A   ; HOME
    db 0x69, 0x4D   ; END
    db 0x7D, 0x4B   ; PGUP
    db 0x7A, 0x4E   ; PGDN
    db 0x70, 0x49   ; INSERT
    db 0x71, 0x4C   ; DELETE
    db 0x5A, 0x58   ; KP_ENTER
    db 0x4A, 0x54   ; KP_SLASH
    db 0x14, 0xE4   ; RCTRL
    db 0x11, 0xE6   ; RALT (ALTGR)
    db 0x1F, 0xE3   ; LGUI
    db 0x27, 0xE7   ; RGUI
    db 0x00

SECTION DRV_DATA

info:
    dw info_name
    db 1, 0
    dw 0x0003
    db KIN_IRQ_LINE, 0
info_name:
    db "KBD LX HID", 0

ev_head:   db 0
ev_tail:   db 0
mods:      db 0
locks:     db 0
layout:    db 0
kbd_state: ds 32
ev_ring:   ds 64
_ctrl_c_pressed: db 0

if ($ & 1)
    db 0
endif
