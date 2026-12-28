#ifndef DRIVERS_FONT_H
#define DRIVERS_FONT_H

#include <stdint.h>

#define FONT_1BPP       0x01
#define FONT_MAX_COUNT  8
#define FONT_INVALID_ID 0xFF

typedef struct {
    uint32_t phys;          /* Физический адрес битовых масок глифов */
    uint16_t count;         /* Количество символов в шрифте */
    uint8_t  w, h;          /* Размер глифа в пикселях (w <= 8 в v1) */
    uint8_t  first;         /* Код первого символа (например, 0x20) */
    uint8_t  glyph_bytes;   /* Байт на один глиф (= h для 1 bpp, w <= 8) */
    uint8_t  flags;         /* FONT_1BPP */
    uint8_t  _r;
} font_t;                   /* 12 байт */

void     font_init(void);
uint8_t  font_default(void);
uint8_t  font_get(uint8_t id, font_t *out);
uint8_t  font_register(const font_t *f);
uint32_t font_glyph(uint8_t id, uint8_t ch);

#endif
