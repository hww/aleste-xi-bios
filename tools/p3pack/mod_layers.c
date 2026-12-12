#include <stdio.h>
#include <string.h>
#include "p3pack.h"
#include "drivers/p3d_abi.h"
#include "drivers/p3d_shaders.h"

int mod_pack_layers(PackContext *ctx, const cJSON *layers_array) {
    int count = cJSON_GetArraySize(layers_array);
    if (count <= 0) return 1;

    uint16_t off = pack_alloc_ctrl(ctx, (uint32_t)count * sizeof(Layer), 2);
    Layer *layers = (Layer *)(ctx->bank_mem + off);
    memset(layers, 0, (size_t)count * sizeof(Layer));

    for (int i = 0; i < count; i++) {
        cJSON *jl = cJSON_GetArrayItem(layers_array, i);
        const char *name   = cJSON_GetStringValue(cJSON_GetObjectItem(jl, "name"));
        const char *vp_ref = cJSON_GetStringValue(cJSON_GetObjectItem(jl, "viewport"));
        const char *mp_ref = cJSON_GetStringValue(cJSON_GetObjectItem(jl, "map"));
        const char *sh_str = cJSON_GetStringValue(cJSON_GetObjectItem(jl, "shader"));

        int vp_idx = 0, map_idx = 0;
        if (vp_ref) {
            char sym[80];
            snprintf(sym, sizeof(sym), "VP_%s", vp_ref);
            if (!pack_find_symbol(ctx, sym, &vp_idx)) {
                fprintf(stderr, "Error: Unknown viewport '%s' in layer '%s'\n", vp_ref, name ? name : "?");
                return 0;
            }
        }
        if (mp_ref) {
            char sym[80];
            snprintf(sym, sizeof(sym), "DIR_%s", mp_ref);
            if (!pack_find_symbol(ctx, sym, &map_idx)) {
                fprintf(stderr, "Error: Unknown map '%s' in layer '%s'\n", mp_ref, name ? name : "?");
                return 0;
            }
        }

        uint8_t flags = 0x01; /* Active */
        if (cJSON_IsTrue(cJSON_GetObjectItem(jl, "opaque"))) flags |= 0x02;
        if (cJSON_IsTrue(cJSON_GetObjectItem(jl, "wrap_x"))) flags |= 0x04;
        if (cJSON_IsTrue(cJSON_GetObjectItem(jl, "wrap_y"))) flags |= 0x08;

        uint8_t shader_id = SH_TILEMAP;
        if (sh_str) {
            if (strcmp(sh_str, "BITMAP") == 0) shader_id = SH_BITMAP;
            else if (strcmp(sh_str, "FLOOR") == 0) shader_id = SH_FLOOR;
        }

        cJSON *j_px = cJSON_GetObjectItem(jl, "par_x");
        cJSON *j_py = cJSON_GetObjectItem(jl, "par_y");
        uint16_t par_x = j_px ? (uint16_t)(j_px->valuedouble * 256.0 + 0.5) : 0x0100;
        uint16_t par_y = j_py ? (uint16_t)(j_py->valuedouble * 256.0 + 0.5) : 0x0100;

        layers[i].flags     = flags;
        layers[i].shader    = shader_id;
        layers[i].vp        = (uint8_t)vp_idx;
        layers[i].map       = (uint8_t)map_idx;
        layers[i].shift_tbl = 0xFF;
        layers[i].par_x     = par_x;
        layers[i].par_y     = par_y;

        if (name) {
            char sym[80];
            snprintf(sym, sizeof(sym), "LYR_%s", name);
            pack_add_symbol(ctx, sym, i);
        }
    }

    TableDesc *td = NULL;
    pack_alloc_dir(ctx, "LAYERS", &td);
    td->kind       = TBL_LAYERS;
    td->count      = (uint16_t)count;
    td->src_bank   = ctx->bank_id;
    td->src_offset = off;

    printf("  [layers ] LAYERS        : %d layer(s) in CtrlPage\n", count);
    return 1;
}