#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p3pack.h"

int mod_pack_text(PackContext *ctx, const cJSON *asset_json, const char *json_path) {
    const char *name      = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "name"));
    const char *font_file = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "font_file"));
    int glyph_count       = cJSON_GetObjectItem(asset_json, "glyph_count")->valueint;
    int first_char        = cJSON_GetObjectItem(asset_json, "first_char")->valueint;
    int cols              = cJSON_GetObjectItem(asset_json, "cols")->valueint;
    int rows              = cJSON_GetObjectItem(asset_json, "rows")->valueint;

    char img_path[512];
    pack_resolve_path(json_path, font_file, img_path, sizeof(img_path));

    unsigned img_w = 0, img_h = 0;
    uint8_t *pixels = pack_load_indexed_png(ctx, img_path, &img_w, &img_h);
    int sheet_cols = (int)(img_w / 8);

    /* Конвертация 8x8 в 1 bpp (по 8 байт на глиф) */
    /* FONT должен лежать в первых 8 КБ банка (0x0000..0x1FFF) из-за 16-битной битовой адресации 1bpp канала GPU */
    uint16_t fnt_off = pack_alloc_ctrl(ctx, (uint32_t)glyph_count * 8, 2);
    uint8_t *fnt_buf = ctx->bank_mem + fnt_off;

    for (int g = 0; g < glyph_count; g++) {
        int gx = (g % sheet_cols) * 8;
        int gy = (g / sheet_cols) * 8;
        for (int y = 0; y < 8; y++) {
            uint8_t row_bits = 0;
            for (int x = 0; x < 8; x++) {
                if (pixels[(gy + y) * img_w + (gx + x)] != 0) {
                    row_bits |= (uint8_t)(0x80 >> x);
                }
            }
            fnt_buf[g * 8 + y] = row_bits;
        }
    }

    char fnt_sym[80];
    snprintf(fnt_sym, sizeof(fnt_sym), "%s_FONT", name);
    TableDesc *td_fnt = NULL;
    int fnt_dir = pack_alloc_dir(ctx, fnt_sym, &td_fnt);
    td_fnt->kind       = TBL_FONT;
    td_fnt->count      = (uint16_t)glyph_count;
    td_fnt->src_bank   = ctx->bank_id;
    td_fnt->src_offset = fnt_off;
    td_fnt->w          = 8;
    td_fnt->h          = 8;
    td_fnt->param0     = (uint16_t)first_char;

    /* Выделяем TEXT буфер в Control Page (2 байта на ячейку) */
    uint16_t txt_off = pack_alloc_ctrl(ctx, (uint32_t)(cols * rows * 2), 2);
    uint8_t *txt_buf = ctx->bank_mem + txt_off;

    const char *init_str = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "initial"));
    if (init_str) {
        for (int i = 0; init_str[i] && i < cols * rows; i++) {
            txt_buf[i * 2 + 0] = (uint8_t)init_str[i];
            txt_buf[i * 2 + 1] = 0xF0; /* fg=15, bg=0 */
        }
    }

    TableDesc *td_txt = NULL;
    pack_alloc_dir(ctx, name, &td_txt);
    td_txt->kind       = TBL_TEXT;
    td_txt->flags      = 0x01; /* transparent bg */
    td_txt->count      = (uint16_t)(cols * rows);
    td_txt->src_bank   = ctx->bank_id;
    td_txt->src_offset = txt_off;
    td_txt->w          = (uint16_t)cols;
    td_txt->h          = (uint16_t)rows;
    td_txt->aux        = (uint16_t)fnt_dir;

    printf("  [text   ] %-14s: %dx%d buffer + %d 1bpp glyphs\n", name, cols, rows, glyph_count);
    free(pixels);
    return 1;
}
