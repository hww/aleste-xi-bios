#include "gfx2d.h"
#include "drivers/dma.h"
#include "drivers/mmu.h"
#include "hardware/memmap.h"
#include "bios/errors.h"

/* Временная привязка к системному шрифту в ROM/оверлее до подключения font service (Этап 4) */
#define DEFAULT_FONT_PHYS   0xEC0000UL

static surface_t cur_surf;
static int16_t clip_x, clip_y, clip_w, clip_h;
static uint8_t cur_fg = 15;
static uint16_t cur_bg = 0;
static uint8_t cur_font = 0;

void gfx2d_begin(const surface_t *s) {
    if (!s) return;
    cur_surf = *s;
    clip_x = 0;
    clip_y = 0;
    clip_w = (int16_t)s->width;
    clip_h = (int16_t)s->height;
}

uint8_t gfx2d_caps(const surface_t *s) {
    return s ? s->caps : cur_surf.caps;
}

void gfx2d_set_clip(int16_t x, int16_t y, int16_t w, int16_t h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int16_t)cur_surf.width)  w = (int16_t)cur_surf.width - x;
    if (y + h > (int16_t)cur_surf.height) h = (int16_t)cur_surf.height - y;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    clip_x = x; clip_y = y; clip_w = w; clip_h = h;
}

void gfx2d_set_colors(uint8_t fg, uint16_t bg) {
    cur_fg = fg;
    cur_bg = bg;
}

void gfx2d_set_font(uint8_t font_id) {
    cur_font = font_id;
}

/* Перевод X в байтовое смещение внутри строки в зависимости от bpp (1, 2, 4, 8) */
static uint16_t x_to_bytes(int16_t x) {
    switch (cur_surf.bpp) {
        case 1:  return (uint16_t)x >> 3;
        case 2:  return (uint16_t)x >> 2;
        case 4:  return (uint16_t)x >> 1;
        default: return (uint16_t)x;
    }
}

/* Упаковка значения цвета в байт для DMA_MODE_FILL в режимах 1/2/4/8 bpp */
static uint8_t pack_fill_byte(uint8_t color) {
    switch (cur_surf.bpp) {
        case 1:  return (color & 0x01) ? 0xFF : 0x00;
        case 2:  color &= 0x03; return (uint8_t)(color | (color << 2) | (color << 4) | (color << 6));
        case 4:  color &= 0x0F; return (uint8_t)(color | (color << 4));
        default: return color;
    }
}

static uint32_t addr_at(int16_t x, int16_t y) {
    return cur_surf.phys + (uint32_t)(uint16_t)y * cur_surf.pitch + x_to_bytes(x);
}

static uint8_t clip_rect(int16_t *x, int16_t *y, int16_t *w, int16_t *h, int16_t *sx, int16_t *sy) {
    if (*x < clip_x) { int16_t d = clip_x - *x; *w -= d; *sx += d; *x = clip_x; }
    if (*y < clip_y) { int16_t d = clip_y - *y; *h -= d; *sy += d; *y = clip_y; }
    if (*x + *w > clip_x + clip_w) *w = (clip_x + clip_w) - *x;
    if (*y + *h > clip_y + clip_h) *h = (clip_y + clip_h) - *y;
    return (*w > 0 && *h > 0);
}

void gfx2d_clear(uint8_t color) {
    dma_fill(cur_surf.phys, pack_fill_byte(color), (uint16_t)cur_surf.pitch * cur_surf.height);
}

void gfx2d_fill(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
    int16_t sx = 0, sy = 0;
    uint16_t bw;
    if (!clip_rect(&x, &y, &w, &h, &sx, &sy)) return;
    bw = x_to_bytes(w);
    if (!bw && w > 0) bw = 1;
    dma_rect(0, addr_at(x, y), bw, (uint16_t)h, 0, cur_surf.pitch, DMA_MODE_FILL, pack_fill_byte(color));
}

void gfx2d_copy(int16_t sx, int16_t sy, int16_t dx, int16_t dy, int16_t w, int16_t h) {
    int16_t ox = 0, oy = 0;
    uint16_t bw;
    if (!clip_rect(&dx, &dy, &w, &h, &ox, &oy)) return;
    sx += ox;
    sy += oy;
    bw = x_to_bytes(w);
    if (!bw) return;
    if (dy > sy) {
        int16_t row;
        for (row = h - 1; row >= 0; row--) {
            dma_copy(addr_at(sx, sy + row), addr_at(dx, dy + row), bw);
        }
    } else {
        dma_rect(addr_at(sx, sy), addr_at(dx, dy), bw, (uint16_t)h, cur_surf.pitch, cur_surf.pitch, DMA_MODE_COPY, 0);
    }
}

void gfx2d_scroll(int16_t lines, uint8_t fill) {
    int16_t h = (int16_t)cur_surf.height;
    int16_t w = (int16_t)cur_surf.width;
    if (lines >= h || lines <= -h) {
        gfx2d_clear(fill);
        return;
    }
    if (lines > 0) {
        int16_t n = h - lines;
        dma_copy(addr_at(0, lines), cur_surf.phys, (uint16_t)n * cur_surf.pitch);
        gfx2d_fill(0, n, w, lines, fill);
    } else if (lines < 0) {
        int16_t row;
        lines = -lines;
        for (row = h - 1; row >= lines; row--) {
            dma_copy(addr_at(0, row - lines), addr_at(0, row), cur_surf.pitch);
        }
        gfx2d_fill(0, 0, w, lines, fill);
    }
}

void gfx2d_blit(uint32_t src_phys, uint16_t stride, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t key) {
    int16_t sx = 0, sy = 0;
    uint16_t bw;
    uint8_t mode = (key == GFX2D_OPAQUE) ? DMA_MODE_COPY : DMA_MODE_KEY;
    if (!clip_rect(&x, &y, &w, &h, &sx, &sy)) return;
    bw = x_to_bytes(w);
    if (!bw) return;
    src_phys += (uint32_t)(uint16_t)sy * stride + x_to_bytes(sx);
    dma_rect(src_phys, addr_at(x, y), bw, (uint16_t)h, stride, cur_surf.pitch, mode, (uint8_t)key);
}

void gfx2d_glyph(int16_t x, int16_t y, uint8_t ch) {
    static uint8_t glyph[8], cell[64];
    uint32_t gphys;
    uint8_t r, b, t, key;

    if (ch < 0x20) ch = '?';
    gphys = DEFAULT_FONT_PHYS + (uint16_t)(ch - 0x20) * 8;

    /* Быстрый путь для 1 bpp выровненного по байту вывода (консоль) */
    if (cur_surf.bpp == 1 && (x & 7) == 0 && cur_bg != GFX2D_TRANSPARENT &&
        x >= clip_x && y >= clip_y && x + 8 <= clip_x + clip_w && y + 8 <= clip_y + clip_h) {
        if (cur_fg == 0 && (uint8_t)cur_bg != 0) {
            dma_copy(gphys, dma_phys(glyph), 8);
            for (r = 0; r < 8; r++) glyph[r] = ~glyph[r];
            dma_rect(dma_phys(glyph), addr_at(x, y), 1, 8, 1, cur_surf.pitch, DMA_MODE_COPY, 0);
        } else {
            dma_rect(gphys, addr_at(x, y), 1, 8, 1, cur_surf.pitch, DMA_MODE_COPY, 0);
        }
        return;
    }

    /* Общий путь для 8 bpp (и остальных форматов) */
    dma_copy(gphys, dma_phys(glyph), 8);
    t = (cur_bg == GFX2D_TRANSPARENT);
    key = t ? (uint8_t)(cur_fg ^ 0xFF) : 0;

    if (cur_surf.bpp == 8) {
        for (r = 0; r < 8; r++) {
            for (b = 0; b < 8; b++) {
                cell[r * 8 + b] = (glyph[r] & (0x80 >> b)) ? cur_fg : (t ? key : (uint8_t)cur_bg);
            }
        }
        gfx2d_blit(dma_phys(cell), 8, x, y, 8, 8, t ? key : GFX2D_OPAQUE);
    } else if (cur_surf.bpp == 4) {
        uint8_t fg4 = cur_fg & 0x0F;
        uint8_t bg4 = t ? (uint8_t)(fg4 ^ 0x0F) : ((uint8_t)cur_bg & 0x0F);
        uint8_t k4  = (uint8_t)(bg4 | (bg4 << 4));
        for (r = 0; r < 8; r++) {
            for (b = 0; b < 4; b++) {
                uint8_t p0 = (glyph[r] & (0x80 >> (b * 2)))     ? fg4 : bg4;
                uint8_t p1 = (glyph[r] & (0x80 >> (b * 2 + 1))) ? fg4 : bg4;
                cell[r * 4 + b] = (uint8_t)((p0 << 4) | p1);
            }
        }
        gfx2d_blit(dma_phys(cell), 4, x, y, 8, 8, t ? k4 : GFX2D_OPAQUE);
    } else if (cur_surf.bpp == 2) {
        uint8_t fg2 = cur_fg & 0x03;
        uint8_t bg2 = t ? (uint8_t)(fg2 ^ 0x03) : ((uint8_t)cur_bg & 0x03);
        uint8_t k2  = (uint8_t)(bg2 | (bg2 << 2) | (bg2 << 4) | (bg2 << 6));
        for (r = 0; r < 8; r++) {
            for (b = 0; b < 2; b++) {
                uint8_t p0 = (glyph[r] & (0x80 >> (b * 4)))     ? fg2 : bg2;
                uint8_t p1 = (glyph[r] & (0x80 >> (b * 4 + 1))) ? fg2 : bg2;
                uint8_t p2 = (glyph[r] & (0x80 >> (b * 4 + 2))) ? fg2 : bg2;
                uint8_t p3 = (glyph[r] & (0x80 >> (b * 4 + 3))) ? fg2 : bg2;
                cell[r * 2 + b] = (uint8_t)((p0 << 6) | (p1 << 4) | (p2 << 2) | p3);
            }
        }
        gfx2d_blit(dma_phys(cell), 2, x, y, 8, 8, t ? k2 : GFX2D_OPAQUE);
    }
}

void gfx2d_text(int16_t x, int16_t y, const char *s) {
    if (!s) return;
    for (; *s; s++, x += 8) {
        gfx2d_glyph(x, y, (uint8_t)*s);
    }
}

/* ============================================================================
 * CPU-примитивы для класса 16 КБ (SURF_CPU, отображаются в Окно 2: 0x8000..0xBFFF)
 * ============================================================================ */

static void cpu_put_pixel_raw(int16_t x, int16_t y, uint8_t color) {
    uint8_t old_bank = mmu_get_bank(2);
    uint8_t surf_bank = (uint8_t)(cur_surf.phys >> 14);
    uint16_t off = ((uint16_t)cur_surf.phys & 0x3FFF) + (uint16_t)y * cur_surf.pitch + x_to_bytes(x);
    uint8_t *p = (uint8_t *)(0x8000 + off);

    mmu_map(2, surf_bank);
    if (cur_surf.bpp == 1) {
        uint8_t mask = (uint8_t)(0x80 >> (x & 7));
        if (color & 1) *p |= mask;
        else           *p &= ~mask;
    } else if (cur_surf.bpp == 2) {
        uint8_t shift = (uint8_t)((3 - (x & 3)) * 2);
        *p = (uint8_t)((*p & ~(0x03 << shift)) | ((color & 0x03) << shift));
    } else if (cur_surf.bpp == 4) {
        if (x & 1) *p = (uint8_t)((*p & 0xF0) | (color & 0x0F));
        else       *p = (uint8_t)((*p & 0x0F) | ((color & 0x0F) << 4));
    } else {
        *p = color;
    }
    mmu_map(2, old_bank);
}

uint8_t gfx2d_pixel(int16_t x, int16_t y, uint8_t color) {
    if (!(cur_surf.caps & SURF_CPU)) return ERR_NOT_SUPPORTED;
    if (x < clip_x || y < clip_y || x >= clip_x + clip_w || y >= clip_y + clip_h) return 0;
    cpu_put_pixel_raw(x, y, color);
    return 0;
}

uint8_t gfx2d_get_pixel(int16_t x, int16_t y, uint8_t *out_color) {
    uint8_t old_bank, surf_bank, v;
    uint16_t off;
    uint8_t *p;

    if (!(cur_surf.caps & SURF_CPU)) return ERR_NOT_SUPPORTED;
    if (!out_color) return ERR_INVALID_PARAM;
    if (x < 0 || y < 0 || x >= (int16_t)cur_surf.width || y >= (int16_t)cur_surf.height) return ERR_INVALID_PARAM;

    old_bank = mmu_get_bank(2);
    surf_bank = (uint8_t)(cur_surf.phys >> 14);
    off = ((uint16_t)cur_surf.phys & 0x3FFF) + (uint16_t)y * cur_surf.pitch + x_to_bytes(x);
    p = (uint8_t *)(0x8000 + off);

    mmu_map(2, surf_bank);
    v = *p;
    mmu_map(2, old_bank);

    if (cur_surf.bpp == 1)      *out_color = (v >> (7 - (x & 7))) & 0x01;
    else if (cur_surf.bpp == 2) *out_color = (v >> ((3 - (x & 3)) * 2)) & 0x03;
    else if (cur_surf.bpp == 4) *out_color = (x & 1) ? (v & 0x0F) : (v >> 4);
    else                        *out_color = v;
    return 0;
}

uint8_t gfx2d_hline(int16_t x, int16_t y, int16_t len, uint8_t color) {
  int16_t i;
  if (!(cur_surf.caps & SURF_CPU))
    return ERR_NOT_SUPPORTED;
  if (y < clip_y || y >= clip_y + clip_h || len <= 0)
    return 0;
  if (x < clip_x) {
    len -= (clip_x - x);
    x = clip_x;
  }
  if (x + len > clip_x + clip_w)
    len = (clip_x + clip_w) - x;
  for (i = 0; i < len; i++)
    cpu_put_pixel_raw(x + i, y, color);
  return 0;
}
uint8_t gfx2d_vline(int16_t x, int16_t y, int16_t len, uint8_t color) {
  int16_t i;
  if (!(cur_surf.caps & SURF_CPU))
    return ERR_NOT_SUPPORTED;
  if (x < clip_x || x >= clip_x + clip_w || len <= 0)
    return 0;
  if (y < clip_y) {
    len -= (clip_y - y);
    y = clip_y;
  }
  if (y + len > clip_y + clip_h)
    len = (clip_y + clip_h) - y;
  for (i = 0; i < len; i++)
    cpu_put_pixel_raw(x, y + i, color);
  return 0;
}
uint8_t gfx2d_line(int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                   uint8_t color) {
  int16_t dx, dy, sx, sy, err, e2;
  if (!(cur_surf.caps & SURF_CPU))
    return ERR_NOT_SUPPORTED;
  dx = (x2 >= x1) ? (x2 - x1) : (x1 - x2);
  dy = (y2 >= y1) ? (y1 - y2) : (y2 - y1);
  sx = (x1 < x2) ? 1 : -1;
  sy = (y1 < y2) ? 1 : -1;
  err = dx + dy;
  while (1) {
    if (x1 >= clip_x && y1 >= clip_y && x1 < clip_x + clip_w &&
        y1 < clip_y + clip_h) {
      cpu_put_pixel_raw(x1, y1, color);
    }
    if (x1 == x2 && y1 == y2)
      break;
    e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x1 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y1 += sy;
    }
  }
  return 0;
}
uint8_t gfx2d_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
  if (!(cur_surf.caps & SURF_CPU))
    return ERR_NOT_SUPPORTED;
  if (w <= 0 || h <= 0)
    return 0;
  gfx2d_hline(x, y, w, color);
  if (h > 1)
    gfx2d_hline(x, y + h - 1, w, color);
  if (h > 2) {
    gfx2d_vline(x, y + 1, h - 2, color);
    if (w > 1)
      gfx2d_vline(x + w - 1, y + 1, h - 2, color);
  }
  return 0;
}