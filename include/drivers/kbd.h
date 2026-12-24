#ifndef __KBD_H__
#define __KBD_H__

#include <stdint.h>

/* Специальные коды, возвращаемые key_to_char() / kbd_getc() */
#define KBD_UP      0x80
#define KBD_DOWN    0x81
#define KBD_LEFT    0x82
#define KBD_RIGHT   0x83
#define KBD_HOME    0x84
#define KBD_END     0x85
#define KBD_PGUP    0x86
#define KBD_PGDN    0x87
#define KBD_INSERT  0x88
#define KBD_DELETE  0x7F
#define KBD_F1      0x90   /* F1-F12: 90h-9Bh */
#define KBD_ENTER   0x0D
#define KBD_BS      0x08
#define KBD_ESC     0x1B

#define KBD_SH_SHIFT 0x01
#define KBD_SH_CTRL  0x02
#define KBD_SH_CAPS  0x04

/* Флаги события key_event_t.flags */
#define KEY_EV_DOWN     0x01
#define KEY_EV_REPEAT   0x02
#define KEY_MOD_SHIFT   0x10
#define KEY_MOD_CTRL    0x20
#define KEY_MOD_ALT     0x40
#define KEY_MOD_ALTGR   0x80

/* Флаги индикаторов kbd_locks() */
#define KBD_LOCK_CAPS   0x01
#define KBD_LOCK_NUM    0x02
#define KBD_LOCK_SCROLL 0x04

/* Коды клавиш USB HID Keyboard Page (0x07) */
#define KEY_NONE        0x00
#define KEY_A           0x04
#define KEY_B           0x05
#define KEY_C           0x06
#define KEY_D           0x07
#define KEY_E           0x08
#define KEY_F           0x09
#define KEY_G           0x0A
#define KEY_H           0x0B
#define KEY_I           0x0C
#define KEY_J           0x0D
#define KEY_K           0x0E
#define KEY_L           0x0F
#define KEY_M           0x10
#define KEY_N           0x11
#define KEY_O           0x12
#define KEY_P           0x13
#define KEY_Q           0x14
#define KEY_R           0x15
#define KEY_S           0x16
#define KEY_T           0x17
#define KEY_U           0x18
#define KEY_V           0x19
#define KEY_W           0x1A
#define KEY_X           0x1B
#define KEY_Y           0x1C
#define KEY_Z           0x1D
#define KEY_1           0x1E
#define KEY_2           0x1F
#define KEY_3           0x20
#define KEY_4           0x21
#define KEY_5           0x22
#define KEY_6           0x23
#define KEY_7           0x24
#define KEY_8           0x25
#define KEY_9           0x26
#define KEY_0           0x27
#define KEY_ENTER       0x28
#define KEY_ESC         0x29
#define KEY_BACKSPACE   0x2A
#define KEY_TAB         0x2B
#define KEY_SPACE       0x2C
#define KEY_MINUS       0x2D
#define KEY_EQUAL       0x2E
#define KEY_LBRACKET    0x2F
#define KEY_RBRACKET    0x30
#define KEY_BACKSLASH   0x31
#define KEY_SEMICOLON   0x33
#define KEY_APOSTROPHE  0x34
#define KEY_GRAVE       0x35
#define KEY_COMMA       0x36
#define KEY_DOT         0x37
#define KEY_SLASH       0x38
#define KEY_CAPS        0x39
#define KEY_F1          0x3A
#define KEY_F2          0x3B
#define KEY_F3          0x3C
#define KEY_F4          0x3D
#define KEY_F5          0x3E
#define KEY_F6          0x3F
#define KEY_F7          0x40
#define KEY_F8          0x41
#define KEY_F9          0x42
#define KEY_F10         0x43
#define KEY_F11         0x44
#define KEY_F12         0x45
#define KEY_INSERT      0x49
#define KEY_HOME        0x4A
#define KEY_PGUP        0x4B
#define KEY_DEL         0x4C
#define KEY_END         0x4D
#define KEY_PGDN        0x4E
#define KEY_RIGHT       0x4F
#define KEY_LEFT        0x50
#define KEY_DOWN        0x51
#define KEY_UP          0x52
#define KEY_KP_ENTER    0x58
#define KEY_LCTRL       0xE0
#define KEY_LSHIFT      0xE1
#define KEY_LALT        0xE2
#define KEY_LGUI        0xE3
#define KEY_RCTRL       0xE4
#define KEY_RSHIFT      0xE5
#define KEY_RALT        0xE6
#define KEY_RGUI        0xE7

typedef struct {
    uint8_t code;   /* USB HID код клавиши */
    uint8_t flags;  /* KEY_EV_* и KEY_MOD_* */
} key_event_t;      /* 2 байта */

void    kbd_activate_lx(void);
uint8_t kbd_detect(void);
uint8_t kbd_install(void);
void*   kbd_get_info(void);
void    kbd_uninstall(void);

/* Новый API событий и состояний (Spec Section 8) */
uint8_t kbd_get_event(key_event_t *e);
uint8_t kbd_is_down(uint8_t code) __z88dk_fastcall;
uint8_t kbd_locks(void);
uint8_t key_to_char(uint8_t code, uint8_t flags, uint8_t locks);

/* Совместимость со старым потоковым и игровым API */
uint8_t kbd_hit(void);
uint8_t kbd_getc(void);
uint8_t kbd_shift_state(void);
uint8_t kbd_row(uint8_t row) __z88dk_fastcall;

static inline uint8_t kbd_key_state(uint8_t code) {
    return kbd_is_down(code);
}

#define KBD_LAYOUT_US 0
#define KBD_LAYOUT_ES 1
void    kbd_set_layout(uint8_t layout) __z88dk_fastcall;
uint8_t kbd_get_layout(void);

#endif
