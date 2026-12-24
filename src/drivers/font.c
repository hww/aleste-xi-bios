#include "drivers/font.h"
#include "bios/errors.h"

/* В OVL_VBUF_P1: 0xEC0000 + 2 байта заголовка секции = 0xEC0002 */
#define SYS_FONT_PHYS   0xEC0002UL

static font_t fonts[FONT_MAX_COUNT];
static uint8_t font_count;

void font_init(void) {
    uint8_t i;
    for (i = 0; i < FONT_MAX_COUNT; i++) {
        fonts[i].phys = 0;
        fonts[i].count = 0;
    }
    fonts[0].phys        = SYS_FONT_PHYS;
    fonts[0].count       = 224;
    fonts[0].w           = 8;
    fonts[0].h           = 8;
    fonts[0].first       = 0x20;
    fonts[0].glyph_bytes = 8;
    fonts[0].flags       = FONT_1BPP;
    fonts[0]._r          = 0;
    font_count = 1;
}

uint8_t font_default(void) {
    if (!font_count) font_init();
    return 0;
}

uint8_t font_get(uint8_t id, font_t *out) {
    if (!font_count) font_init();
    if (!out || id >= font_count || !fonts[id].count) return ERR_INVALID_PARAM;
    *out = fonts[id];
    return 0;
}

uint8_t font_register(const font_t *f) {
    uint8_t id;
    if (!font_count) font_init();
    if (!f || !f->phys || !f->count || f->w == 0 || f->w > 8 || f->h == 0) {
        return FONT_INVALID_ID;
    }
    if (font_count >= FONT_MAX_COUNT) return FONT_INVALID_ID;
    id = font_count++;
    fonts[id] = *f;
    return id;
}

uint32_t font_glyph(uint8_t id, uint8_t ch) {
    const font_t *f;
    uint16_t idx;
    if (!font_count) font_init();
    if (id >= font_count || !fonts[id].count) id = 0;
    f = &fonts[id];
    if (ch < f->first || (uint16_t)(ch - f->first) >= f->count) {
        ch = (f->first <= '?') ? '?' : f->first;
    }
    idx = (uint16_t)(ch - f->first);
    return f->phys + (uint32_t)idx * f->glyph_bytes;
}
