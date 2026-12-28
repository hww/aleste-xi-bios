#include "drivers/kbd.h"

void kbd_activate_lx(void) __naked {
    __asm
        EXTERN __kbd_lx_vtable, __kbd_activate_driver
        ld hl, __kbd_lx_vtable
        jp __kbd_activate_driver
    __endasm;
}

uint8_t kbd_detect(void) __naked {
    __asm
        EXTERN __kbd_detect
        call __kbd_detect
        ld l, a
        ret
    __endasm;
}

uint8_t kbd_install(void) __naked {
    __asm
        EXTERN __kbd_install
        call __kbd_install
        ld l, a
        ret
    __endasm;
}

uint8_t kbd_shift_state(void) __naked {
    __asm
        EXTERN __kbd_shift_state
        call __kbd_shift_state
        ld l, a
        ret
    __endasm;
}

void* kbd_get_info(void) __naked {
    __asm
        EXTERN __kbd_get_info
        jp __kbd_get_info
    __endasm;
}

void kbd_uninstall(void) __naked {
    __asm
        EXTERN __kbd_uninstall
        jp __kbd_uninstall
    __endasm;
}

uint8_t kbd_row(uint8_t row) __z88dk_fastcall __naked {
    (void)row;
    __asm
        EXTERN __kbd_row
        ld a, l
        call __kbd_row
        ld l, a
        ret
    __endasm;
}

void kbd_set_layout(uint8_t layout) __z88dk_fastcall __naked {
    (void)layout;
    __asm
        EXTERN __kbd_command
        ld h, 0
        ld a, 1
        jp __kbd_command
    __endasm;
}

uint8_t kbd_get_layout(void) __naked {
    __asm
        EXTERN __kbd_command
        ld a, 2
        jp __kbd_command
    __endasm;
}

uint8_t kbd_get_event(key_event_t *e) __naked {
    (void)e;
    __asm
        EXTERN __kbd_get_event
        ld hl, 2
        add hl, sp
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        call __kbd_get_event
        ld l, a
        ret
    __endasm;
}

uint8_t kbd_is_down(uint8_t code) __z88dk_fastcall __naked {
    (void)code;
    __asm
        EXTERN __kbd_is_down
        ld a, l
        call __kbd_is_down
        ld l, a
        ret
    __endasm;
}

uint8_t kbd_locks(void) __naked {
    __asm
        EXTERN __kbd_locks
        call __kbd_locks
        ld l, a
        ret
    __endasm;
}

/* Таблицы преобразования HID 0x1E..0x38 (1..0, Enter..Slash) для US */
static const uint8_t us_num_norm[]  = "1234567890\r\x1B\x08\t -=[]\\#;'`,./";
static const uint8_t us_num_shift[] = "!@#$%^&*()\r\x1B\x08\t _+{}|~:\"~<>?";

uint8_t key_to_char(uint8_t code, uint8_t flags, uint8_t locks) {
    uint8_t ch = 0;
    uint8_t shift = (flags & KEY_MOD_SHIFT) != 0;

    if (code >= KEY_A && code <= KEY_Z) {
        ch = (uint8_t)('a' + (code - KEY_A));
        if (flags & KEY_MOD_CTRL) return (uint8_t)(ch & 0x1F);
        if (shift ^ ((locks & KBD_LOCK_CAPS) != 0)) ch -= 0x20;
        return ch;
    }

    if (code >= KEY_1 && code <= KEY_SLASH) {
        uint8_t idx = (uint8_t)(code - KEY_1);
        if (kbd_get_layout() == KBD_LAYOUT_ES) {
            if (code == KEY_SEMICOLON) return shift ? 0xD1 : 0xF1; /* Ñ / ñ */
            if (flags & KEY_MOD_ALTGR) {
                if (code == KEY_GRAVE)    return '\\';
                if (code == KEY_1)        return '|';
                if (code == KEY_2)        return '@';
                if (code == KEY_3)        return '#';
                if (code == KEY_4)        return '~';
                if (code == KEY_LBRACKET) return '[';
                if (code == KEY_RBRACKET) return ']';
            }
        }
        return shift ? us_num_shift[idx] : us_num_norm[idx];
    }

    if (code == KEY_KP_ENTER) return KBD_ENTER;
    if (code >= KEY_F1 && code <= KEY_F12) return (uint8_t)(KBD_F1 + (code - KEY_F1));

    switch (code) {
        case KEY_UP:     return KBD_UP;
        case KEY_DOWN:   return KBD_DOWN;
        case KEY_LEFT:   return KBD_LEFT;
        case KEY_RIGHT:  return KBD_RIGHT;
        case KEY_HOME:   return KBD_HOME;
        case KEY_END:    return KBD_END;
        case KEY_PGUP:   return KBD_PGUP;
        case KEY_PGDN:   return KBD_PGDN;
        case KEY_INSERT: return KBD_INSERT;
        case KEY_DEL:    return KBD_DELETE;
        default:         return 0;
    }
}

/* Тонкие обёртки потокового ввода поверх kbd_get_event + key_to_char */
static uint8_t pending_char;

uint8_t kbd_hit(void) {
    key_event_t ev;
    if (pending_char) return 1;
    while (kbd_get_event(&ev)) {
        if (ev.flags & KEY_EV_DOWN) {
            uint8_t c = key_to_char(ev.code, ev.flags, kbd_locks());
            if (c) {
                pending_char = c;
                return 1;
            }
        }
    }
    return 0;
}

uint8_t kbd_getc(void) {
    uint8_t c;
    while (!kbd_hit()) {}
    c = pending_char;
    pending_char = 0;
    return c;
}
