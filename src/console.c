#include <string.h>
#include "console.h"
#include "gfx2d.h"
#include "drivers/gpu.h"
#include "drivers/display.h"
#include "drivers/font.h"
#include "drivers/dma.h"
#include "drivers/kbd.h"
#include "drivers/screen.h"
#include "drivers/mmu_mem.h"
#include "drivers/p3d_abi.h"
#include "hardware/memmap.h"


static uint8_t bios_gpu_init(void) __naked {
    __asm
        EXTERN __gpu_init
        call __gpu_init
        ld l, a
        ret
    __endasm;
}

static uint8_t bios_mmu_alloc(uint8_t count) __z88dk_fastcall __naked {
    (void)count;
    __asm
        EXTERN __mmu_mgr_alloc
        ld a, l
        call __mmu_mgr_alloc
        jr nc, bma_ok
        ld a, 0xFF
    bma_ok:
        ld l, a
        ret
    __endasm;
}

static void bios_mmu_free(uint8_t start, uint8_t count) __sdcccall(0) __naked {
    (void)start; (void)count;
    __asm
        EXTERN __mmu_mgr_free
        ld hl, 2
        add hl, sp
        ld a, (hl)
        inc hl
        ld b, (hl)
        call __mmu_mgr_free
        ret
    __endasm;
}


#define CON_TBL_OFF_DIR   0x0020U
#define CON_TBL_OFF_VP    0x0180U
#define CON_TBL_OFF_FONT  0x0200U
#define CON_TBL_OFF_TEXT  0x0600U

static surface_t con_surf;
static uint8_t cx, cy, win_top, win_bot = CON_ROWS - 1;
static uint8_t con_ready;
static uint8_t con_p3de_on;
static uint8_t con_scr_id = 0xFF;
static uint8_t con_tbl_seg = 0xFF;
static uint8_t con_tbl_page;
static uint8_t con_fg = 15, con_bg = 0;

static uint8_t win2_swap(uint8_t seg) __z88dk_fastcall __naked {
    (void)seg;
    __asm
        EXTERN __mmu_set_page
        ld b, l
        ld a, 2
        call __mmu_set_page
        ld l, a
        ret
    __endasm;
}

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

static void p3de_fill_cells(uint8_t row_from, uint8_t row_to, char ch) {
    uint8_t prev = win2_swap(con_tbl_seg);
    uint16_t *cells = (uint16_t *)(0x8000U + CON_TBL_OFF_TEXT);
    uint16_t val = P3D_TEXT_CELL_PACK(ch, con_fg, con_bg);
    uint16_t idx = (uint16_t)row_from * CON_COLS;
    uint16_t end = (uint16_t)(row_to + 1) * CON_COLS;
    while (idx < end) cells[idx++] = val;
    win2_swap(prev);
    scr_touch(con_scr_id);
}

static void draw(char c, uint8_t x, uint8_t y) {
    uint8_t ch = (uint8_t)c;
    if (ch < 0x20) ch = 0x20;
    if (con_p3de_on) {
        uint8_t prev = win2_swap(con_tbl_seg);
        uint16_t *cells = (uint16_t *)(0x8000U + CON_TBL_OFF_TEXT);
        cells[(uint16_t)y * CON_COLS + x] = P3D_TEXT_CELL_PACK(ch, con_fg, con_bg);
        win2_swap(prev);
        scr_touch(con_scr_id);
        return;
    }
    bind_console();
    gfx2d_glyph((int16_t)x * 8, (int16_t)y * 8, ch);
}

static void clear_rows(uint8_t from, uint8_t to) {
    if (con_p3de_on) {
        p3de_fill_cells(from, to, ' ');
        return;
    }
    bind_console();
    gfx2d_fill(0, (int16_t)from * 8, (int16_t)con_surf.width, (int16_t)(to - from + 1) * 8, 0);
}

static void scroll(void) {
    if (con_p3de_on) {
        uint8_t prev = win2_swap(con_tbl_seg);
        uint16_t *cells = (uint16_t *)(0x8000U + CON_TBL_OFF_TEXT);
        if (win_bot > win_top) {
            uint16_t dst = (uint16_t)win_top * CON_COLS;
            uint16_t end = (uint16_t)win_bot * CON_COLS;
            while (dst < end) {
                cells[dst] = cells[dst + CON_COLS];
                dst++;
            }
        }
        win2_swap(prev);
        p3de_fill_cells(win_bot, win_bot, ' ');
        return;
    }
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

void con_set_color(uint8_t fg, uint8_t bg) {
    con_fg = fg & 0x0F;
    con_bg = bg & 0x0F;
}

uint8_t con_enable_p3de(void) {
    static const uint16_t ega16[16] = {
        0x000, 0x00A, 0x0A0, 0x0AA, 0xA00, 0xA0A, 0xA50, 0xAAA,
        0x555, 0x55F, 0x5F5, 0x5FF, 0xF55, 0xF5F, 0xFF5, 0xFFF
    };
    uint8_t seg, page, sid, prev;
    if (con_p3de_on) return 0;
    if (bios_gpu_init() != 0) return 1;
    if (display_init() != 0) return 2;
    if (scr_init() != 0) return 3;

    seg = bios_mmu_alloc(1);
    if (seg == 0xFF) return 4;
    page = (uint8_t)((seg >> 2) | 0xC0);

    prev = win2_swap(seg);
    memset((void *)0x8000U, 0, 0x0600U);
    {
        BankHeader *hdr = (BankHeader *)0x8000U;
        TableDesc  *dir = (TableDesc *)(0x8000U + CON_TBL_OFF_DIR);
        Viewport   *vp  = (Viewport  *)(0x8000U + CON_TBL_OFF_VP);

        hdr->signature   = 0x5033;
        hdr->version     = 7;
        hdr->bank_id     = page;
        hdr->dir_count   = 3;
        hdr->dir_offset  = CON_TBL_OFF_DIR;
        hdr->remap_tbl   = 0xFF;
        hdr->blend_tbl   = 0xFF;
        hdr->shaders_tbl = 0xFF;

        dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1;
        dir[0].src_bank = page; dir[0].src_offset = CON_TBL_OFF_VP;

        dir[1].kind = TBL_FONT; dir[1].count = 96;
        dir[1].src_bank = page; dir[1].src_offset = CON_TBL_OFF_FONT;
        dir[1].w = 8; dir[1].h = 8; dir[1].param0 = 0x20;

        dir[2].kind = TBL_TEXT; dir[2].count = CON_COLS * CON_ROWS;
        dir[2].src_bank = page; dir[2].src_offset = CON_TBL_OFF_TEXT;
        dir[2].w = CON_COLS; dir[2].h = CON_ROWS;
        dir[2].aux = 1; dir[2].param0 = 0;

        vp[0].max_x = 639; vp[0].max_y = 199; vp[0].bg_color = 0;

        win2_swap(prev);
        dma_copy(font_glyph(font_default(), 0x20), ((uint32_t)seg << 14) + CON_TBL_OFF_FONT, 96 * 8);
        dma_wait();
        prev = win2_swap(seg);
    }
    win2_swap(prev);

    sid = scr_open(DISPLAY_MODE_M64_640, page, NULL);
    if (sid == 0xFF) {
        bios_mmu_free(seg, 1);
        return 5;
    }

    con_tbl_seg  = seg;
    con_tbl_page = page;
    con_scr_id   = sid;
    con_p3de_on  = 1;

    scr_palette_load(sid, 0, 16, ega16);
    scr_set_auto(sid, SH_TEXT, 2, 0);
    scr_activate(sid);
    con_clear();
    return 0;
}

void con_fallback(void) {
    if (!con_p3de_on) return;
    con_p3de_on = 0;
    if (con_scr_id != 0xFF) {
        scr_close(con_scr_id);
        con_scr_id = 0xFF;
    }
    if (con_tbl_seg != 0xFF) {
        bios_mmu_free(con_tbl_seg, 1);
        con_tbl_seg = 0xFF;
    }
    display_set_mode(DISPLAY_MODE_M16_640);
    display_pal_set(0, 0x000);
    display_pal_set(1, 0xFFF);
    con_ready = 0;
    con_clear();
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