#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "lodepng.h"

static void save_indexed_png(const char *filename, const uint8_t *pixels, unsigned w, unsigned h) {
    LodePNGState state;
    lodepng_state_init(&state);
    state.info_raw.colortype       = LCT_PALETTE;
    state.info_raw.bitdepth        = 8;
    state.info_png.color.colortype = LCT_PALETTE;
    state.info_png.color.bitdepth  = 8;
    state.encoder.auto_convert     = 0;

    static const uint8_t pal[16][4] = {
        {  0,   0,   0,   0}, /* 0: Transparent */
        { 16,  16,  48, 255}, /* 1: Dark Blue */
        { 32,  32,  96, 255}, /* 2: Mid Blue */
        { 48,  80, 144, 255}, /* 3: Grid Blue */
        { 96,  96, 112, 255}, /* 4: Dark Metal */
        {144, 144, 160, 255}, /* 5: Mid Metal */
        {192, 208, 224, 255}, /* 6: Light Metal */
        {240, 248, 255, 255}, /* 7: Ship Hull White */
        {160,  32,  32, 255}, /* 8: Dark Red */
        {224,  48,  32, 255}, /* 9: Bright Red */
        {255, 144,  32, 255}, /* 10: Flame Orange */
        {255, 224,  80, 255}, /* 11: Flame Yellow */
        { 32, 160,  64, 255}, /* 12: Green */
        { 32, 112, 192, 255}, /* 13: Canopy Dark */
        { 48, 176, 240, 255}, /* 14: Canopy Cyan */
        {255, 255, 255, 255}  /* 15: Pure White */
    };

    for (unsigned i = 0; i < 16; i++) {
        lodepng_palette_add(&state.info_png.color, pal[i][0], pal[i][1], pal[i][2], pal[i][3]);
        lodepng_palette_add(&state.info_raw,       pal[i][0], pal[i][1], pal[i][2], pal[i][3]);
    }

    unsigned char *png = NULL;
    size_t pngsize = 0;
    unsigned err = lodepng_encode(&png, &pngsize, pixels, w, h, &state);
    if (err) {
        fprintf(stderr, "LodePNG error %u: %s\n", err, lodepng_error_text(err));
        exit(1);
    }
    lodepng_save_file(png, pngsize, filename);
    free(png);
    lodepng_state_cleanup(&state);
    printf("Generated: %s (%ux%u)\n", filename, w, h);
}

static void make_bg(void) {
    const unsigned W = 512, H = 256;
    uint8_t *img = calloc(W * H, 1);

    for (unsigned ty = 0; ty < 16; ty++) {
        for (unsigned tx = 0; tx < 32; tx++) {
            unsigned x0 = tx * 16, y0 = ty * 16;
            if ((tx % 4 == 0) && (ty % 4 == 0)) {
                for (unsigned y = 0; y < 16; y++) {
                    for (unsigned x = 0; x < 16; x++) {
                        uint8_t c = 1;
                        if (x == 0 || x == 15 || y == 0 || y == 15) c = 6;
                        else if (x == y || x + y == 15) c = 14;
                        else if ((x + y) % 4 == 0) c = 3;
                        img[(y0 + y) * W + (x0 + x)] = c;
                    }
                }
            } else if (ty % 4 == 0) {
                for (unsigned x = 0; x < 16; x++) {
                    img[(y0 + 7) * W + (x0 + x)] = 3;
                    img[(y0 + 8) * W + (x0 + x)] = (x % 4 == 0) ? 6 : 1;
                }
            } else if (tx % 4 == 0) {
                for (unsigned y = 0; y < 16; y++) {
                    img[(y0 + y) * W + (x0 + 7)] = 3;
                    img[(y0 + y) * W + (x0 + 8)] = (y % 4 == 0) ? 6 : 1;
                }
            } else if (((tx * 7 + ty * 13) % 5) == 0) {
                img[(y0 + 8) * W + (x0 + 8)] = 6;
            }
        }
    }

    save_indexed_png("bg/bg_art.png", img, W, H);
    free(img);
}

static void make_fg(void) {
    const unsigned W = 512, H = 256;
    uint8_t *img = calloc(W * H, 1);

    for (unsigned ty = 0; ty < 16; ty++) {
        for (unsigned tx = 0; tx < 32; tx++) {
            unsigned x0 = tx * 16, y0 = ty * 16;
            if (((tx * 11 + ty * 7) % 13) == 0) {
                for (unsigned y = 4; y < 12; y++) {
                    for (unsigned x = 4; x < 12; x++) {
                        int dx = (int)x - 8, dy = (int)y - 8;
                        int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
                        if (d == 0) img[(y0 + y) * W + (x0 + x)] = 15;
                        else if (d <= 2) img[(y0 + y) * W + (x0 + x)] = 10;
                        else if (d == 3) img[(y0 + y) * W + (x0 + x)] = 9;
                    }
                }
            } else if (((tx * 5 + ty * 17) % 9) == 0) {
                img[(y0 + 6) * W + (x0 + 6)] = 14;
                img[(y0 + 6) * W + (x0 + 7)] = 6;
                img[(y0 + 7) * W + (x0 + 6)] = 6;
            }
        }
    }

    save_indexed_png("fg/fg_art.png", img, W, H);
    free(img);
}

static void make_ship(void) {
    const unsigned W = 128, H = 32;
    uint8_t *img = calloc(W * H, 1);

    for (unsigned f = 0; f < 4; f++) {
        unsigned ox = f * 32;
        for (int y = 8; y <= 23; y++) {
            int hw = (y - 7) / 2;
            if (hw > 8) hw = 8;
            for (int x = 16 - hw; x <= 16 + hw; x++) {
                uint8_t c = 7;
                if (x == 16 - hw || x == 16 + hw) c = 5;
                if (y >= 18 && (x == 16 - hw + 1 || x == 16 + hw - 1)) c = 9;
                img[y * W + ox + x] = c;
            }
        }
        for (int y = 12; y <= 17; y++)
            for (int x = 15; x <= 17; x++)
                img[y * W + ox + x] = (x == 16) ? 14 : 13;

        int flen = (f == 0) ? 2 : (f == 1) ? 4 : (f == 2) ? 6 : 3;
        for (int dy = 0; dy < flen; dy++) {
            uint8_t fc = (dy < flen / 2) ? 11 : 10;
            img[(24 + dy) * W + ox + 15] = fc;
            img[(24 + dy) * W + ox + 16] = fc;
            img[(24 + dy) * W + ox + 17] = fc;
        }
    }

    save_indexed_png("ship/ship_sheet.png", img, W, H);
    free(img);
}

static void make_enemy(void) {
    const unsigned W = 64, H = 16;
    uint8_t *img = calloc(W * H, 1);
    static const uint8_t core_cols[4] = { 9, 10, 11, 14 };

    for (unsigned f = 0; f < 4; f++) {
        unsigned ox = f * 16;
        for (int y = 2; y <= 13; y++) {
            for (int x = 2; x <= 13; x++) {
                int dx = x - 8, dy = y - 8;
                int adx = dx < 0 ? -dx : dx;
                int ady = dy < 0 ? -dy : dy;
                if (adx + ady <= 6 && adx <= 5 && ady <= 5) {
                    uint8_t c = 8;
                    if (adx + ady == 6 || adx == 5 || ady == 5) c = 5;
                    else if (adx <= 2 && ady <= 2) c = core_cols[f];
                    img[y * W + ox + x] = c;
                }
            }
        }
    }

    save_indexed_png("enemy/enemy_sheet.png", img, W, H);
    free(img);
}

/* Двойной лазерный луч игрока (2 кадра 8x16 = 16x16) */
static void make_bullet(void) {
    const unsigned W = 16, H = 16;
    uint8_t *img = calloc(W * H, 1);

    for (unsigned f = 0; f < 2; f++) {
        unsigned ox = f * 8;
        uint8_t core = (f == 0) ? 15 : 11;
        uint8_t glow = (f == 0) ? 14 : 10;
        for (int y = 2; y < 14; y++) {
            /* Левый и правый лучи */
            img[y * W + ox + 1] = glow;
            img[y * W + ox + 2] = core;
            img[y * W + ox + 5] = core;
            img[y * W + ox + 6] = glow;
        }
    }

    save_indexed_png("bullet/bullet_sheet.png", img, W, H);
    free(img);
}

static void make_explosion(void) {
    const unsigned W = 64, H = 16;
    uint8_t *img = calloc(W * H, 1);

    for (unsigned f = 0; f < 4; f++) {
        unsigned ox = f * 16;
        int r_outer = 3 + (int)f * 2;
        int r_inner = (f < 2) ? (3 - (int)f) : 0;
        for (int y = 0; y < 16; y++) {
            for (int x = 0; x < 16; x++) {
                int dx = x - 8, dy = y - 8;
                int d2 = dx * dx + dy * dy;
                if (f == 3 && ((x ^ y) & 1)) continue; /* рассыпающиеся искры на 4-м кадре */
                if (d2 <= r_inner * r_inner) {
                    img[y * W + ox + x] = 15; /* белое ядро */
                } else if (d2 <= (r_outer - 2) * (r_outer - 2)) {
                    img[y * W + ox + x] = 11; /* жёлтый */
                } else if (d2 <= r_outer * r_outer) {
                    img[y * W + ox + x] = (f < 2) ? 10 : 9; /* оранжевый / красный */
                }
            }
        }
    }

    save_indexed_png("explosion/explosion_sheet.png", img, W, H);
    free(img);
}

static void make_font(void) {
    const unsigned W = 128, H = 32;
    uint8_t *img = calloc(W * H, 1);

    static const struct { char ch; uint8_t rows[8]; } glyphs[] = {
        {'0', {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}},
        {'1', {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}},
        {'2', {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}},
        {'3', {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}},
        {'4', {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}},
        {'5', {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}},
        {'6', {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}},
        {'7', {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}},
        {'8', {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}},
        {'9', {0x3C,0x66,0x66,0x3E,0x06,0x66,0x3C,0x00}},
        {'A', {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}},
        {'C', {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}},
        {'E', {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}},
        {'L', {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}},
        {'O', {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}},
        {'R', {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}},
        {'S', {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}},
        {'T', {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}},
        {'X', {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}},
    {'F', {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}},
    {'I', {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}},
    {'M', {0x66,0x7E,0x7E,0x66,0x66,0x66,0x66,0x00}},        
    };

    for (unsigned i = 0; i < sizeof(glyphs)/sizeof(glyphs[0]); i++) {
        int idx = glyphs[i].ch - 32;
        int gx = (idx % 16) * 8;
        int gy = (idx / 16) * 8;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                if (glyphs[i].rows[y] & (0x80 >> x)) {
                    img[(gy + y) * W + (gx + x)] = 15;
                }
            }
        }
    }

    save_indexed_png("hud/font8x8.png", img, W, H);
    free(img);
}

int main(void) {
    make_bg();
    make_fg();
    make_ship();
    make_enemy();
    make_bullet();
    make_explosion();
    make_font();
    return 0;
}