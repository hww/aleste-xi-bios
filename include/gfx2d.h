#ifndef GFX2D_H
#define GFX2D_H

#include <stdint.h>
#include "drivers/display.h"

#define GFX2D_OPAQUE        0xFFFF
#define GFX2D_TRANSPARENT   0xFFFF

/* Контекст и настройки */
void    gfx2d_begin(const surface_t *s);
uint8_t gfx2d_caps(const surface_t *s);
void    gfx2d_set_clip(int16_t x, int16_t y, int16_t w, int16_t h);
void    gfx2d_set_colors(uint8_t fg, uint16_t bg);
void    gfx2d_set_font(uint8_t font_id);

/* Операции через DMA/блиттер (все классы буферов: 16, 32 и 64 КБ) */
void    gfx2d_clear(uint8_t color);
void    gfx2d_fill(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void    gfx2d_copy(int16_t sx, int16_t sy, int16_t dx, int16_t dy, int16_t w, int16_t h);
void    gfx2d_scroll(int16_t lines, uint8_t fill);
void    gfx2d_blit(uint32_t src_phys, uint16_t stride, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t key);
void    gfx2d_glyph(int16_t x, int16_t y, uint8_t ch);
void    gfx2d_text(int16_t x, int16_t y, const char *s);

/* CPU-примитивы (только для класса 16 КБ с флагом SURF_CPU; в остальных режимах возвращают ERR_NOT_SUPPORTED) */
uint8_t gfx2d_pixel(int16_t x, int16_t y, uint8_t color);
uint8_t gfx2d_get_pixel(int16_t x, int16_t y, uint8_t *out_color);
uint8_t gfx2d_hline(int16_t x, int16_t y, int16_t len, uint8_t color);
uint8_t gfx2d_vline(int16_t x, int16_t y, int16_t len, uint8_t color);
uint8_t gfx2d_line(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t color);
uint8_t gfx2d_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);

#endif
