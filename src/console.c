#include "console.h"
#include "gfx2d.h"
#include "drivers/display.h"
#include "drivers/font.h"
#include "drivers/kbd.h"
#include "drivers/screen.h"
#include "hardware/memmap.h"

static surface_t con_surf;
static uint8_t cx, cy, win_top, win_bot = CON_ROWS - 1;
static uint8_t con_ready;

static uint8_t con_poll_char(void) {
    uint8_t sid = scr_active_id();
    if (sid != 0xFF) {
        key_event_t ev;
        while (scr_key_get(sid, &ev)) {
            if (ev.flags & KEY_EV_DOWN) {
                uint8_t c = key_to_char(ev.code, ev.flags, scr_key_locks());
                if (c) return c;
            }
        }
        return 0;
    }
    return kbd_hit() ? kbd_getc() : 0;
}

static void ensure_surface(void) {
    if (con_ready) return;
    if (display_surface(DISPLAY_FRONT, &con_surf) != 0) {
        /* Fallback уровня L0 на случай раннего старта до display_init() */
        con_surf.phys   = MM_TEXT_PHYS;
        con_surf.width  = 640;
        con_surf.height = 200;
        con_surf.pitch  = 80;
        con_surf.bpp    = 1;
        con_surf.caps   = SURF_CPU | SURF_DMA;
    }
    con_ready = 1;
}

static void bind_console(void) {
    ensure_surface();
    gfx2d_begin(&con_surf);
    gfx2d_set_font(font_default());
    gfx2d_set_colors(1, 0);
}

static void draw(char c, uint8_t x, uint8_t y) {
    uint8_t ch = (uint8_t)c;
    if (ch < 0x20) ch = 0x20;
    bind_console();
    gfx2d_glyph((int16_t)x * 8, (int16_t)y * 8, ch);
}

static void clear_rows(uint8_t from, uint8_t to) {
    bind_console();
    gfx2d_fill(0, (int16_t)from * 8, (int16_t)con_surf.width, (int16_t)(to - from + 1) * 8, 0);
}

static void scroll(void) {
    bind_console();
    if (win_top == 0 && win_bot == CON_ROWS - 1) {
        gfx2d_scroll(8, 0);
    } else {
        if (win_bot > win_top) {
            gfx2d_copy(0, (int16_t)(win_top + 1) * 8,
                       0, (int16_t)win_top * 8,
                       (int16_t)con_surf.width, (int16_t)(win_bot - win_top) * 8);
        }
        clear_rows(win_bot, win_bot);
    }
}

void con_set_window(uint8_t top, uint8_t bottom) {
    if (bottom >= CON_ROWS) bottom = CON_ROWS - 1;
    if (top > bottom) top = bottom;
    win_top = top; win_bot = bottom;
    if (cy < top || cy > bottom) { cx = 0; cy = top; }
}

void con_clear(void) {
    clear_rows(win_top, win_bot);
    cx = 0; cy = win_top;
}

void con_init(void) {
    con_ready = 0;
    win_top = 0; win_bot = CON_ROWS - 1;
    con_clear();
}

void con_gotoxy(uint8_t x, uint8_t y) {
    cx = x < CON_COLS ? x : CON_COLS - 1;
    cy = y < CON_ROWS ? y : CON_ROWS - 1;
}

uint8_t con_getx(void) { return cx; }
uint8_t con_top(void) { return win_top; }
void con_draw(char c, uint8_t x, uint8_t y) { if (x < CON_COLS && y < CON_ROWS) draw(c, x, y); }
uint8_t con_gety(void) { return cy; }

static void newline(void) {
    cx = 0;
    if (cy >= win_bot) scroll();
    else cy++;
}

void con_putc(char c) __z88dk_fastcall {
    switch (c) {
    case '\n': newline(); return;
    case '\r': cx = 0; return;
    case '\b': if (cx) { cx--; draw(' ', cx, cy); } return;
    case '\t': do con_putc(' '); while (cx & 7); return;
    default:
        draw(c, cx, cy);
        if (++cx >= CON_COLS) newline();
    }
}

void con_puts(const char* s) __z88dk_fastcall {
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

static void (*idle_fn)(void);
void con_set_idle(void (*idle)(void)) { idle_fn = idle; }

char con_getc(void) {
    char c;
    uint8_t x = cx, y = cy;
    draw('_', x, y);
    while (!kbd_hit())
        if (idle_fn) { idle_fn(); cx = x; cy = y; }
    c = kbd_getc();
    cx = x; cy = y;
    draw(' ', x, y);
    return c;
}

uint8_t con_gets(char* buf, uint8_t max) {
    uint8_t n = 0;
    while (1) {
        char c = con_getc();
        if (c == '\r') { buf[n] = 0; con_putc('\n'); return n; }
        if (c == '\b') { if (n) { n--; con_putc('\b'); } continue; }
        if ((uint8_t)c >= 0x20 && (uint8_t)c < 0x7F && n + 1 < max) { buf[n++] = c; con_putc(c); }
    }
}
