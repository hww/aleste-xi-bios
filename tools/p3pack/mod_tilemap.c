#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p3pack.h"

#define TILE_FLIP_X  0x0001
#define TILE_FLIP_Y  0x0002
#define TILE_PRIO    0x0004
#define TILE_OPAQUE  0x0008

static int log2_pow2(int v) {
    int k = 0;
    while ((1 << k) < v) k++;
    return ((1 << k) == v) ? k : -1;
}

static void extract_tile(const uint8_t *img, unsigned img_w, int tx, int ty, int tw, int th, uint8_t *dst) {
    for (int y = 0; y < th; y++) {
        memcpy(dst + y * tw, img + (ty * th + y) * img_w + (tx * tw), (size_t)tw);
    }
}

static int compare_tile_flipped(const uint8_t *a, const uint8_t *b, int tw, int th, int fx, int fy) {
    for (int y = 0; y < th; y++) {
        int sy = fy ? (th - 1 - y) : y;
        for (int x = 0; x < tw; x++) {
            int sx = fx ? (tw - 1 - x) : x;
            if (a[y * tw + x] != b[sy * tw + sx]) return 0;
        }
    }
    return 1;
}

int mod_pack_tilemap(PackContext *ctx, const cJSON *asset_json, const char *json_path) {
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "name"));
    const char *file = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "source_image"));
    int tw = cJSON_GetObjectItem(asset_json, "tile_w")->valueint;
    int th = cJSON_GetObjectItem(asset_json, "tile_h")->valueint;

    int l2w = log2_pow2(tw);
    int l2h = log2_pow2(th);
    int tile_bytes = tw * th;
    int k = log2_pow2(tile_bytes);

    if (l2w < 0 || l2h < 0 || k < 4) {
        fprintf(stderr, "Error: Tile size must be power of two >= 16 bytes (got %dx%d)\n", tw, th);
        return 0;
    }

    char img_path[512];
    pack_resolve_path(json_path, file, img_path, sizeof(img_path));

    unsigned img_w = 0, img_h = 0;
    uint8_t *pixels = pack_load_indexed_png(ctx, img_path, &img_w, &img_h);

    int map_w = (int)(img_w / (unsigned)tw);
    int map_h = (int)(img_h / (unsigned)th);
    int max_tiles = 1 << (16 - k);

    uint8_t  *tileset_buf = calloc((size_t)max_tiles, (size_t)tile_bytes);
    uint16_t *map_words   = calloc((size_t)(map_w * map_h), sizeof(uint16_t));
    uint8_t  *cur_tile    = malloc((size_t)tile_bytes);

    /* Слот 0 всегда зарезервирован под пустой прозрачный тайл (offset = 0) */
    int unique_count = 1;

    for (int ty = 0; ty < map_h; ty++) {
        for (int tx = 0; tx < map_w; tx++) {
            extract_tile(pixels, img_w, tx, ty, tw, th, cur_tile);

            /* Проверка на полностью прозрачный тайл (индекс 0) */
            int is_empty = 1, is_opaque = 1;
            for (int i = 0; i < tile_bytes; i++) {
                if (cur_tile[i] != 0) is_empty = 0;
                else is_opaque = 0;
            }

            if (is_empty) {
                map_words[ty * map_w + tx] = 0;
                continue;
            }

            /* Поиск дубликата в словаре (с проверкой FLIP_X / FLIP_Y) */
            int found_idx = -1;
            uint16_t found_flags = is_opaque ? TILE_OPAQUE : 0;

            for (int idx = 1; idx < unique_count; idx++) {
                const uint8_t *cand = tileset_buf + idx * tile_bytes;
                if (compare_tile_flipped(cur_tile, cand, tw, th, 0, 0)) {
                    found_idx = idx; break;
                }
                if (compare_tile_flipped(cur_tile, cand, tw, th, 1, 0)) {
                    found_idx = idx; found_flags |= TILE_FLIP_X; break;
                }
                if (compare_tile_flipped(cur_tile, cand, tw, th, 0, 1)) {
                    found_idx = idx; found_flags |= TILE_FLIP_Y; break;
                }
                if (compare_tile_flipped(cur_tile, cand, tw, th, 1, 1)) {
                    found_idx = idx; found_flags |= (TILE_FLIP_X | TILE_FLIP_Y); break;
                }
            }

            if (found_idx < 0) {
                if (unique_count >= max_tiles) {
                    fprintf(stderr, "Error: Tilemap '%s' exceeded bank limit of %d unique tiles!\n",
                            name, max_tiles);
                    free(pixels); free(tileset_buf); free(map_words); free(cur_tile);
                    return 0;
                }
                found_idx = unique_count++;
                memcpy(tileset_buf + found_idx * tile_bytes, cur_tile, (size_t)tile_bytes);
            }

            uint16_t tile_offset = (uint16_t)(found_idx * tile_bytes);
            map_words[ty * map_w + tx] = tile_offset | found_flags;
        }
    }

    /* Размещение пикселей тайлсета (выравнивание по размеру тайла 2^k) */
    uint8_t pix_bank = 0;
    uint32_t ts_bytes = (uint32_t)(unique_count * tile_bytes);
    uint16_t ts_off = pack_alloc_pixels(ctx, ts_bytes, (uint32_t)tile_bytes, &pix_bank);
    uint8_t *target_mem = (pix_bank == ctx->bank_id) ? ctx->bank_mem : ctx->data_mem;
    memcpy(target_mem + ts_off, tileset_buf, ts_bytes);

    /* Корректируем смещения в карте, если тайлсет лёг не с 0x0000 */
    if (ts_off != 0) {
        for (int i = 0; i < map_w * map_h; i++) {
            if (map_words[i] != 0) map_words[i] += ts_off;
        }
    }

    /* Размещение самой карты слов u16 в статической области */
    uint32_t map_bytes = (uint32_t)(map_w * map_h * 2);
    uint16_t map_off = pack_alloc_stat(ctx, map_bytes, 2);
    memcpy(ctx->bank_mem + map_off, map_words, map_bytes);

    /* Заполнение TableDesc */
    TableDesc *td = NULL;
    pack_alloc_dir(ctx, name, &td);
    td->kind       = TBL_TILEMAP;
    td->count      = (uint16_t)(map_w * map_h);
    td->src_bank   = ctx->bank_id;
    td->src_offset = map_off;
    td->dst_bank   = pix_bank;
    td->w          = (uint16_t)map_w;
    td->h          = (uint16_t)map_h;
    td->param0     = (uint16_t)((l2h << 4) | l2w);
    td->param1     = (uint16_t)(0xFFFF << k); /* tile_mask */

    printf("  [tilemap] %-14s: %dx%d tiles -> %d unique tiles (saved %d)\n",
           name, map_w, map_h, unique_count, (map_w * map_h) - unique_count);

    free(pixels); free(tileset_buf); free(map_words); free(cur_tile);
    return 1;
}
