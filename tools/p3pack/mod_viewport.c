#include "p3pack.h"
#include <stdio.h>
#include <string.h>

int mod_pack_viewports(PackContext *ctx, const cJSON *vp_array) {
    int count = cJSON_GetArraySize(vp_array);
    if (count <= 0) return 1;

    uint16_t off = pack_alloc_ctrl(ctx, (uint32_t)count * sizeof(Viewport), 2);
    Viewport *vps = (Viewport *)(ctx->bank_mem + off);

    for (int i = 0; i < count; i++) {
        cJSON *jv = cJSON_GetArrayItem(vp_array, i);
        cJSON *jr = cJSON_GetObjectItem(jv, "rect");
        vps[i].min_x    = (int16_t)cJSON_GetArrayItem(jr, 0)->valueint;
        vps[i].min_y    = (int16_t)cJSON_GetArrayItem(jr, 1)->valueint;
        vps[i].max_x    = (int16_t)cJSON_GetArrayItem(jr, 2)->valueint;
        vps[i].max_y    = (int16_t)cJSON_GetArrayItem(jr, 3)->valueint;
        vps[i].flags    = 0x01; /* Active */
        vps[i].bg_color = (uint8_t)cJSON_GetObjectItem(jv, "bg_color")->valueint;

        const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(jv, "name"));
        if (name) {
            char sym[80];
            snprintf(sym, sizeof(sym), "VP_%s", name);
            pack_add_symbol(ctx, sym, i);
        }
    }

    TableDesc *td = NULL;
    pack_alloc_dir(ctx, "VIEWPORTS", &td);
    td->kind       = TBL_VIEWPORTS;
    td->count      = (uint16_t)count;
    td->src_bank   = ctx->bank_id;
    td->src_offset = off;
    return 1;
}
