/* Консоль BIOS и LX-DOS поверх drivers/console/con_drv.asm, mono 640x200.
 *
 * Вызовы драйвера идут с запрещёнными прерываниями и с сохранением IX/IY
 * (IX у компилятора - указатель кадра). Если стек вызывающего ниже окна 3
 * (так у BIOS: окно 2, которое драйвер переключает), на время вызова
 * берётся стек LX-DOS (MM_STACK_TOP).
 */
#include <stdint.h>
#include "console.h"
#include "drivers/kbd.h"

#define CMD_GOTOXY  0x22
#define CMD_GETXY   0x23
#define CMD_CLEAR   0x24
#define CMD_WINDOW  0x25
#define CMD_CURSOR  0x26
#define CMD_BIND    0x27

uint8_t  cd_cmd, cd_char;
uint16_t cd_de, cd_hl, cd_sp;

static uint8_t win_top, win_bot = CON_ROWS - 1;
static void (*idle_fn)(void);

static void drv_init(void) __naked {
    __asm
        EXTERN __con_init
        push ix
        push iy
        ld a, i
        push af
        di
        ld (_cd_sp), sp
        ld hl, 0
        add hl, sp
        ld a, h
        cp 0xC0
        jr nc, drv_sp_1
        ld sp, 0xCA40
    drv_sp_1:
        call __con_init
        ld sp, (_cd_sp)
        pop af
        jp po, drv_init_noei
        ei
    drv_init_noei:
        pop iy
        pop ix
        ret
    __endasm;
}

static void drv_command(void) __naked {
    __asm
        EXTERN __con_command
        push ix
        push iy
        ld a, i
        push af
        di
        ld (_cd_sp), sp
        ld hl, 0
        add hl, sp
        ld a, h
        cp 0xC0
        jr nc, drv_sp_2
        ld sp, 0xCA40
    drv_sp_2:
        ld a, (_cd_cmd)
        ld b, a
        ld de, (_cd_de)
        ld hl, (_cd_hl)
        call __con_command
        ld (_cd_de), de
        ld sp, (_cd_sp)
        pop af
        jp po, drv_command_noei
        ei
    drv_command_noei:
        pop iy
        pop ix
        ret
    __endasm;
}

static void drv_putc(void) __naked {
    __asm
        EXTERN __con_putc
        push ix
        push iy
        ld a, i
        push af
        di
        ld (_cd_sp), sp
        ld hl, 0
        add hl, sp
        ld a, h
        cp 0xC0
        jr nc, drv_sp_3
        ld sp, 0xCA40
    drv_sp_3:
        ld a, (_cd_char)
        ld c, a
        call __con_putc
        ld sp, (_cd_sp)
        pop af
        jp po, drv_putc_noei
        ei
    drv_putc_noei:
        pop iy
        pop ix
        ret
    __endasm;
}

static void command(uint8_t cmd, uint16_t de) {
    cd_cmd = cmd;
    cd_de = de;
    drv_command();
}

static void raw(char c) {
    cd_char = (uint8_t)c;
    drv_putc();
}

/* D = столбец, E = строка */
static uint16_t getxy(void) {
    command(CMD_GETXY, 0);
    return cd_de;
}

uint8_t con_getx(void) { return (uint8_t)(getxy() >> 8); }
uint8_t con_gety(void) { return (uint8_t)getxy(); }
uint8_t con_top(void) { return win_top; }

void con_gotoxy(uint8_t x, uint8_t y) {
    command(CMD_GOTOXY, ((uint16_t)x << 8) | y);
}

void con_clear(void) { command(CMD_CLEAR, 0); }

void con_init(void) {
    win_top = 0;
    win_bot = CON_ROWS - 1;
    drv_init();
    command(CMD_CURSOR, 0);
}

void con_set_window(uint8_t top, uint8_t bottom) {
    uint16_t xy;
    uint8_t y;
    if (bottom >= CON_ROWS) bottom = CON_ROWS - 1;
    if (top > bottom) top = bottom;
    xy = getxy();
    y = (uint8_t)xy;
    win_top = top;
    win_bot = bottom;
    cd_hl = top;                                    /* H = x1 = 0, L = y1 */
    command(CMD_WINDOW, ((uint16_t)(CON_COLS - 1) << 8) | bottom);
    if (y >= top && y <= bottom) command(CMD_GOTOXY, xy);
}

/* Печатает символ в (x, y) и не двигает курсор. Последняя клетка окна
 * пропускается: запись в неё вызвала бы прокрутку. */
void con_draw(char c, uint8_t x, uint8_t y) {
    uint16_t xy;
    if (x >= CON_COLS || y >= CON_ROWS) return;
    if (x == CON_COLS - 1 && y == win_bot) return;
    xy = getxy();
    con_gotoxy(x, y);
    raw((uint8_t)c < 0x20 ? ' ' : c);
    command(CMD_GOTOXY, xy);
}

void con_putc(char c) __z88dk_fastcall {
    switch (c) {
    case '\n': raw('\r'); raw('\n'); return;
    case '\r': raw('\r'); return;
    case '\b': if (con_getx()) { raw('\b'); raw(' '); raw('\b'); } return;
    case '\t': do raw(' '); while (con_getx() & 7); return;
    default:   raw((uint8_t)c < 0x20 ? ' ' : c);
    }
}

void con_puts(const char *s) __z88dk_fastcall {
    while (*s) con_putc(*s++);
}

void con_putu(uint16_t v) __z88dk_fastcall {
    char buf[6];
    int8_t i = 5;
    buf[5] = 0;
    do { buf[--i] = '0' + (v % 10); v /= 10; } while (v);
    con_puts(&buf[i]);
}

void con_puthex(uint8_t v) __z88dk_fastcall {
    static const char hx[] = "0123456789ABCDEF";
    con_putc(hx[v >> 4]);
    con_putc(hx[v & 15]);
}

/* После программы: она могла переключить экран или переинициализировать
 * драйвер (con_drv_*). Вернуть экран 0, окно и выключить курсор. */
void con_restore(void) {
    command(CMD_BIND, 0);
    command(CMD_CURSOR, 0);
    con_set_window(win_top, win_bot);
}

void con_set_idle(void (*idle)(void)) { idle_fn = idle; }

char con_getc(void) {
    char c;
    uint16_t xy = getxy();
    uint8_t x = (uint8_t)(xy >> 8), y = (uint8_t)xy;
    con_draw('_', x, y);
    while (!kbd_hit())
        if (idle_fn) { idle_fn(); con_gotoxy(x, y); }
    c = kbd_getc();
    con_gotoxy(x, y);
    con_draw(' ', x, y);
    return c;
}

uint8_t con_gets(char *buf, uint8_t max) {
    uint8_t n = 0;
    while (1) {
        char c = con_getc();
        if (c == '\r') { buf[n] = 0; con_putc('\n'); return n; }
        if (c == '\b') { if (n) { n--; con_putc('\b'); } continue; }
        if ((uint8_t)c >= 0x20 && (uint8_t)c < 0x7F && n + 1 < max) { buf[n++] = c; con_putc(c); }
    }
}

/* Цвет и P3DE в консоли BIOS появятся на следующих шагах. */
void con_set_color(uint8_t fg, uint8_t bg) { (void)fg; (void)bg; }
uint8_t con_enable_p3de(void) { return 1; }
void con_fallback(void) { }
