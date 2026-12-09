// === FILE: tools/p3pack/mod_sprite.c ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p3pack.h"

int mod_pack_sprite(PackContext *ctx, const cJSON *asset_json, const char *json_path) {
    const char *name  = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "name"));
    const char *file  = cJSON_GetStringValue(cJSON_GetObjectItem(asset_json, "file"));
    int fw            = cJSON_GetObjectItem(asset_json, "frame_w")->valueint;
    int fh            = cJSON_GetObjectItem(asset_json, "frame_h")->valueint;
    int count         = cJSON_GetObjectItem(asset_json, "count")->valueint;
    int piv_x         = cJSON_GetObjectItem(asset_json, "pivot_x")->valueint;
    int piv_y         = cJSON_GetObjectItem(asset_json, "pivot_y")->valueint;
    int do_trim       = cJSON_IsTrue(cJSON_GetObjectItem(asset_json, "trim"));

    char img_path[512];
    pack_resolve_path(json_path, file, img_path, sizeof(img_path));
    unsigned img_w = 0, img_h = 0;
    uint8_t *pixels = pack_load_indexed_png(ctx, img_path, &img_w, &img_h);
    int cols = (int)(img_w / (unsigned)fw);

    uint16_t frm_off = pack_alloc_stat(ctx, (uint32_t)(count + 1) * sizeof(FrameDesc), 2);
    FrameDesc *frames = (FrameDesc *)(ctx->bank_mem + frm_off);
    memset(frames, 0, sizeof(FrameDesc));

    {
        char sym0[80];
        snprintf(sym0, sizeof(sym0), "FRM_%s_0", name);
        pack_add_symbol(ctx, sym0, 0);
    }

    uint8_t pix_bank = ctx->bank_id;
    for (int i = 0; i < count; i++) {
        int gx = (i % cols) * fw;
        int gy = (i / cols) * fh;
        int x0 = 0, y0 = 0, x1 = fw - 1, y1 = fh - 1;
        if (do_trim) {
            x0 = fw; y0 = fh; x1 = -1; y1 = -1;
            for (int y = 0; y < fh; y++) {
                for (int x = 0; x < fw; x++) {
                    if (pixels[(gy + y) * img_w + (gx + x)] != 0) {
                        if (x < x0) x0 = x;
                        if (x > x1) x1 = x;
                        if (y < y0) y0 = y;
                        if (y > y1) y1 = y;
                    }
                }
            }
            if (x1 < x0) { x0 = 0; y0 = 0; x1 = 0; y1 = 0; }
        }
        int tw = x1 - x0 + 1;
        int th = y1 - y0 + 1;
        uint16_t p_off = pack_alloc_pixels(ctx, (uint32_t)(tw * th), 2, &pix_bank);
        uint8_t *dst = (pix_bank == ctx->bank_id) ? ctx->bank_mem : ctx->data_mem;
        for (int y = 0; y < th; y++) {
            memcpy(dst + p_off + y * tw,
                   pixels + (gy + y0 + y) * img_w + (gx + x0),
                   (size_t)tw);
        }

        frames[i + 1].offset = p_off;
        frames[i + 1].stride = (uint16_t)tw;
        frames[i + 1].w      = (uint16_t)tw;
        frames[i + 1].h      = (uint16_t)th;
        frames[i + 1].ax     = (int16_t)(piv_x - x0);
        frames[i + 1].ay     = (int16_t)(piv_y - y0);

        char sym[80];
        snprintf(sym, sizeof(sym), "FRM_%s_%d", name, i + 1);
        uint16_t frame_byte_addr = frm_off + (uint16_t)((i + 1) * sizeof(FrameDesc));
        pack_add_symbol(ctx, sym, frame_byte_addr >> 1);
    }

    char frm_sym[80];
    snprintf(frm_sym, sizeof(frm_sym), "%s_FRAMES", name);
    TableDesc *td_frm = NULL;
    int frm_dir = pack_alloc_dir(ctx, frm_sym, &td_frm);
    td_frm->kind       = TBL_FRAMES;
    td_frm->count      = (uint16_t)(count + 1);
    td_frm->src_bank   = ctx->bank_id;
    td_frm->src_offset = frm_off;

    int slots = cJSON_GetObjectItem(asset_json, "slots")->valueint;
    uint16_t spr_off = pack_alloc_ctrl(ctx, (uint32_t)slots * sizeof(Sprite), 2);
    TableDesc *td_spr = NULL;
    pack_alloc_dir(ctx, name, &td_spr);
    td_spr->kind       = TBL_SPRITES;
    td_spr->count      = (uint16_t)slots;
    td_spr->src_bank   = ctx->bank_id;
    td_spr->src_offset = spr_off;
    td_spr->dst_bank   = pix_bank;
    td_spr->aux        = (uint16_t)frm_dir;

    printf("  [sprite ] %-14s: %d frames (16-bit), %d slots in CtrlPage\n", name, count, slots);
    free(pixels);
    return 1;
}
