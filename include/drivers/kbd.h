/**
 * @file kbd.h
 * @brief Teclado (driver polimorfico, teclado PS/2 del modo LX)
 * Shaeon (Carlos Palmero), para el modo LX del core aleste520ex.
 *
 * Teclado de EE. UU. Caracteres ASCII; KBD_* para las teclas especiales;
 * control+letra da 01h-1Ah. kbd_install necesita int_install antes.
 */
#ifndef __KBD_H__
#define __KBD_H__

#include <stdint.h>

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
#define KBD_F1      0x90   /* F1-F10: 90h-99h */
#define KBD_ENTER   0x0D
#define KBD_BS      0x08
#define KBD_ESC     0x1B

#define KBD_SH_SHIFT 0x01
#define KBD_SH_CTRL  0x02
#define KBD_SH_CAPS  0x04

void    kbd_activate_lx(void);
uint8_t kbd_detect(void);
uint8_t kbd_install(void);
void*   kbd_get_info(void);
void    kbd_uninstall(void);
uint8_t kbd_hit(void);                          /* 1 si hay caracteres */
uint8_t kbd_getc(void);                         /* espera un caracter */
uint8_t kbd_shift_state(void);                  /* KBD_SH_* */
uint8_t kbd_row(uint8_t row) __z88dk_fastcall;  /* fila 0-10 de la matriz, activo a 0 */

#define KBD_LAYOUT_US 0
#define KBD_LAYOUT_ES 1
void    kbd_set_layout(uint8_t layout) __z88dk_fastcall;
uint8_t kbd_get_layout(void);

/* =========================================================================
 * Unity-style API поверх аппаратной матрицы kbd_row() (без правки ASM)
 * Код клавиши: (строка_матрицы << 8) | битовая_маска
 * ========================================================================= */
#define _KBD_KEY(row, bit) (((uint16_t)(row) << 8) | (1u << (bit)))

/* Проверка удержания клавиши прямо сейчас (аналог Unity Input.GetKey) */
static inline uint8_t kbd_key_state(uint16_t key) {
    return (kbd_row((uint8_t)(key >> 8)) & (uint8_t)(key & 0xFF)) == 0;
}

/* Системные и управляющие клавиши (матрица CPC / Aleste 520EX) */
#define KEY_UP          _KBD_KEY(0, 0)
#define KEY_RIGHT       _KBD_KEY(0, 1)
#define KEY_DOWN        _KBD_KEY(0, 2)
#define KEY_F9          _KBD_KEY(0, 3)
#define KEY_F6          _KBD_KEY(0, 4)
#define KEY_F3          _KBD_KEY(0, 5)
#define KEY_KP_ENTER    _KBD_KEY(0, 6)
#define KEY_KP_DOT      _KBD_KEY(0, 7)

#define KEY_LEFT        _KBD_KEY(1, 0)
#define KEY_ALT         _KBD_KEY(1, 1)
#define KEY_F7          _KBD_KEY(1, 2)
#define KEY_F8          _KBD_KEY(1, 3)
#define KEY_F5          _KBD_KEY(1, 4)
#define KEY_F1          _KBD_KEY(1, 5)
#define KEY_F2          _KBD_KEY(1, 6)
#define KEY_F0          _KBD_KEY(1, 7)

#define KEY_CLR         _KBD_KEY(2, 0)
#define KEY_LBRACKET    _KBD_KEY(2, 1)
#define KEY_ENTER       _KBD_KEY(2, 2)
#define KEY_RBRACKET    _KBD_KEY(2, 3)
#define KEY_F4          _KBD_KEY(2, 4)
#define KEY_SHIFT       _KBD_KEY(2, 5)
#define KEY_BACKSLASH   _KBD_KEY(2, 6)
#define KEY_CTRL        _KBD_KEY(2, 7)

#define KEY_CARET       _KBD_KEY(3, 0)
#define KEY_MINUS       _KBD_KEY(3, 1)
#define KEY_AT          _KBD_KEY(3, 2)
#define KEY_P           _KBD_KEY(3, 3)
#define KEY_SEMICOLON   _KBD_KEY(3, 4)
#define KEY_COLON       _KBD_KEY(3, 5)
#define KEY_SLASH       _KBD_KEY(3, 6)
#define KEY_DOT         _KBD_KEY(3, 7)

#define KEY_0           _KBD_KEY(4, 0)
#define KEY_9           _KBD_KEY(4, 1)
#define KEY_O           _KBD_KEY(4, 2)
#define KEY_I           _KBD_KEY(4, 3)
#define KEY_L           _KBD_KEY(4, 4)
#define KEY_K           _KBD_KEY(4, 5)
#define KEY_M           _KBD_KEY(4, 6)
#define KEY_COMMA       _KBD_KEY(4, 7)

#define KEY_8           _KBD_KEY(5, 0)
#define KEY_7           _KBD_KEY(5, 1)
#define KEY_U           _KBD_KEY(5, 2)
#define KEY_Y           _KBD_KEY(5, 3)
#define KEY_H           _KBD_KEY(5, 4)
#define KEY_J           _KBD_KEY(5, 5)
#define KEY_N           _KBD_KEY(5, 6)
#define KEY_SPACE       _KBD_KEY(5, 7)

#define KEY_6           _KBD_KEY(6, 0)
#define KEY_5           _KBD_KEY(6, 1)
#define KEY_R           _KBD_KEY(6, 2)
#define KEY_T           _KBD_KEY(6, 3)
#define KEY_G           _KBD_KEY(6, 4)
#define KEY_F           _KBD_KEY(6, 5)
#define KEY_B           _KBD_KEY(6, 6)
#define KEY_V           _KBD_KEY(6, 7)

#define KEY_4           _KBD_KEY(7, 0)
#define KEY_3           _KBD_KEY(7, 1)
#define KEY_E           _KBD_KEY(7, 2)
#define KEY_W           _KBD_KEY(7, 3)
#define KEY_S           _KBD_KEY(7, 4)
#define KEY_D           _KBD_KEY(7, 5)
#define KEY_C           _KBD_KEY(7, 6)
#define KEY_X           _KBD_KEY(7, 7)

#define KEY_1           _KBD_KEY(8, 0)
#define KEY_2           _KBD_KEY(8, 1)
#define KEY_ESC         _KBD_KEY(8, 2)
#define KEY_Q           _KBD_KEY(8, 3)
#define KEY_TAB         _KBD_KEY(8, 4)
#define KEY_A           _KBD_KEY(8, 5)
#define KEY_CAPS        _KBD_KEY(8, 6)
#define KEY_Z           _KBD_KEY(8, 7)

#define KEY_JOY_UP      _KBD_KEY(9, 0)
#define KEY_JOY_DOWN    _KBD_KEY(9, 1)
#define KEY_JOY_LEFT    _KBD_KEY(9, 2)
#define KEY_JOY_RIGHT   _KBD_KEY(9, 3)
#define KEY_JOY_FIRE1   _KBD_KEY(9, 4)
#define KEY_JOY_FIRE2   _KBD_KEY(9, 5)
#define KEY_DEL         _KBD_KEY(9, 7)

#endif
