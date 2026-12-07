/* tools/p3pack/sample_scene/gen_assets.c
 * Компиляция: cc -O2 -I../depts gen_assets.c ../depts/lodepng.c -o gen_assets && ./gen_assets
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "lodepng.h"


static void save_indexed_png(const char *filename, const uint8_t *idx_buf, unsigned w, unsigned h) {
    LodePNGState state;
    lodepng_state_init(&state);
    state.info_raw.colortype = LCT_PALETTE;
    state.info_raw.bitdepth  = 8;
    state.info_png.color.colortype = LCT_PALETTE;
    state.info_png.color.bitdepth  = 8;

    /* Палитра 16 цветов (индекс 0 = прозрачный) */
    const uint8_t pal[16][4] = {
        {0,0,0,0},       {12,16,40,255},   {24,36,80,255},   {48,72,140,255},
        {60,60,70,255},  {110,115,130,255},{180,190,210,255},{240,245,255,255},
        {140,30,30,255}, {220,60,40,255},  {250,150,40,255}, {255,230,80,255},
        {30,120,60,255}, {60,200,100,255}, {40,160,220,255}, {255,255,255,255}
    };
    for (int i = 0; i < 16; i++) {
        lodepng_palette_add(&state.info_png.color, pal[i][0], pal[i][1], pal[i][2], pal[i][3]);
        lodepng_palette_add(&state.info_raw,       pal[i][0], pal[i][1], pal[i][2], pal[i][3]);
    }

    unsigned char *png = NULL;
    size_t pngsize = 0;
    state.encoder.auto_convert = 0; /* строго сохранить наши индексы 0..15 без пересортировки! */
    lodepng_encode(&png, &pngsize, idx_buf, w, h, &state);
    lodepng_save_file(png, pngsize, filename);
    free(png);
    lodepng_state_cleanup(&state);
    printf("Generated: %s (%ux%u)\n", filename, w, h);
}

/* 1. Фон 320x200: симметричные панели, звезды и пустые зоны (проверка FLIP_X/Y и OPAQUE) */
static void make_bg(void) {
    uint8_t img[320 * 200];
    memset(img, 0, sizeof(img)); /* 0 = пустой прозрачный тайл (offset=0) */

    /* Рисуем несимметричный угловой блок 16x16 и отражаем его по всем 4 углам экрана */
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            uint8_t c = 1; /* фон блока (непрозрачный -> сработает флаг OPAQUE!) */
            if (x < 2 || y < 2) c = 6;
            else if (x == y) c = 14;
            else if (x > 10 && y > 10) c = 9;

            img[y * 320 + x] = c;                         /* Top-Left (нормальный) */
            img[y * 320 + (319 - x)] = c;                 /* Top-Right (FLIP_X) */
            img[(191 - y) * 320 + x] = c;                 /* Bottom-Left (FLIP_Y) */
            img[(191 - y) * 320 + (319 - x)] = c;         /* Bottom-Right (FLIP_X | FLIP_Y) */

        }
    }

    /* Повторяющаяся полоса решетки посередине */
    for (int tx = 2; tx < 18; tx++) {
        for (int y = 0; y < 16; y++) {
            for (int x = 0; x < 16; x++) {
                uint8_t c = ((x + y) % 4 == 0) ? 3 : 1;
                img[(6 * 16 + y) * 320 + (tx * 16 + x)] = c;
            }
        }
    }
    save_indexed_png("bg/bg_art.png", img, 320, 200);
}

/* 2. Спрайт-лист 128x32 (4 кадра 32x32 с разным размером пламени для проверки авто-тримминга) */
static void make_ship(void) {
    uint8_t img[128 * 32];
    memset(img, 0, sizeof(img));

    for (int f = 0; f < 4; f++) {
        int ox = f * 32;
        /* Корпус корабля (смещен от краев 32x32, чтобы проверить обрезку полей) */
        for (int y = 8; y < 22; y++) {
            int half_w = (y - 7) / 2 + 1;
            for (int x = 16 - half_w; x <= 16 + half_w; x++) {
                img[y * 128 + ox + x] = (x == 16) ? 14 : 7;
            }
        }
        /* Анимированное пламя сопла (разная длина на каждом кадре -> разный h после тримминга!) */
        int flame_len = 2 + (f % 3) * 2;
        for (int y = 22; y < 22 + flame_len; y++) {
            img[y * 128 + ox + 15] = (y % 2) ? 10 : 11;
            img[y * 128 + ox + 16] = (y % 2) ? 11 : 9;
        }
    }
    save_indexed_png("ship/ship_sheet.png", img, 128, 32);
}

/* 3. Шрифт 128x32 (64 глифа 8x8, ASCII 0x20..0x5F) */
static void make_font(void) {
    uint8_t img[128 * 32];
    memset(img, 0, sizeof(img));

    struct { char ch; uint8_t rows[8]; } glyphs[] = {
        {'A', {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}},
        {'C', {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}},
        {'E', {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}},
        {'L', {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}},
        {'O', {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}},
        {'R', {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}},
        {'S', {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}},
        {'T', {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}},
        {'X', {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}},
        {'0', {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}},
        {'1', {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}},
        {'2', {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}}
    };

    for (size_t i = 0; i < sizeof(glyphs)/sizeof(glyphs[0]); i++) {
        int idx = glyphs[i].ch - 0x20;
        int gx = (idx % 16) * 8;
        int gy = (idx / 16) * 8;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                if (glyphs[i].rows[y] & (0x80 >> x)) {
                    img[(gy + y) * 128 + (gx + x)] = 15;
                }
            }
        }
    }
    save_indexed_png("hud/font8x8.png", img, 128, 32);
}

int main(void) {
    make_bg();
    make_ship();
    make_font();
    return 0;
}