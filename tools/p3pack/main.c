#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p3pack.h"
#include "depts/lodepng.h"

#include <sys/stat.h>
#include <errno.h>

static void ensure_parent_dir(const char *filepath) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", filepath);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
}

void pack_add_dep(PackContext *ctx, const char *path) {
    for (int i = 0; i < ctx->dep_count; i++) {
        if (strcmp(ctx->deps[i], path) == 0) return;
    }
    if (ctx->dep_count < MAX_DEPS) {
        strncpy(ctx->deps[ctx->dep_count++], path, 255);
    }
}

void pack_add_symbol(PackContext *ctx, const char *name, int value) {
    if (!name || !name[0] || ctx->symbol_count >= MAX_SYMBOLS) return;
    strncpy(ctx->symbols[ctx->symbol_count].name, name, 63);
    ctx->symbols[ctx->symbol_count].value = value;
    ctx->symbol_count++;
}

int pack_find_symbol(const PackContext *ctx, const char *name, int *out_val) {
    for (int i = 0; i < ctx->symbol_count; i++) {
        if (strcmp(ctx->symbols[i].name, name) == 0) {
            *out_val = ctx->symbols[i].value;
            return 1;
        }
    }
    return 0;
}

int pack_alloc_dir(PackContext *ctx, const char *sym_name, TableDesc **out_desc) {
    if (ctx->dir_count >= MAX_DIR_ENTRIES) {
        fprintf(stderr, "Error: Directory overflow (max %d)\n", MAX_DIR_ENTRIES);
        return -1;
    }
    int idx = ctx->dir_count++;
    memset(&ctx->dir[idx], 0, sizeof(TableDesc));
    *out_desc = &ctx->dir[idx];
    if (sym_name) {
        char buf[80];
        snprintf(buf, sizeof(buf), "DIR_%s", sym_name);
        pack_add_symbol(ctx, buf, idx);
    }
    return idx;
}

static uint32_t align_up(uint32_t val, uint32_t align) {
    if (align <= 1) return val;
    return (val + align - 1) & ~(align - 1);
}

uint16_t pack_alloc_ctrl(PackContext *ctx, uint32_t size, uint32_t align) {
    uint32_t off = align_up(ctx->ctrl_ptr, align);
    if (off + size > CTRL_PAGE_LIMIT) {
        fprintf(stderr, "Error: Control Page (16 KB) overflow! Need %u bytes\n", off + size);
        exit(1);
    }
    ctx->ctrl_ptr = off + size;
    return (uint16_t)off;
}

uint16_t pack_alloc_stat(PackContext *ctx, uint32_t size, uint32_t align) {
    uint32_t off = align_up(ctx->stat_ptr, align);
    if (off + size > BANK_SIZE) {
        fprintf(stderr, "Error: Table Bank Static Area (64 KB) overflow!\n");
        exit(1);
    }
    ctx->stat_ptr = off + size;
    return (uint16_t)off;
}

uint16_t pack_alloc_pixels(PackContext *ctx, uint32_t size, uint32_t align, uint8_t *out_bank) {
    if (!ctx->has_separate_data_bank) {
        *out_bank = ctx->bank_id;
        return pack_alloc_stat(ctx, size, align);
    }
    uint32_t off = align_up(ctx->data_ptr, align);
    if (off + size > BANK_SIZE) {
        fprintf(stderr, "Error: Data Bank (64 KB) overflow!\n");
        exit(1);
    }
    ctx->data_ptr = off + size;
    *out_bank = ctx->data_bank_id;
    return (uint16_t)off;
}

void pack_resolve_path(const char *base_json, const char *rel_path, char *out_buf, size_t buf_size) {
    const char *slash = strrchr(base_json, '/');
    if (!slash) slash = strrchr(base_json, '\\');
    if (!slash || rel_path[0] == '/') {
        snprintf(out_buf, buf_size, "%s", rel_path);
    } else {
        size_t dir_len = (size_t)(slash - base_json + 1);
        snprintf(out_buf, buf_size, "%.*s%s", (int)dir_len, base_json, rel_path);
    }
}

uint8_t* pack_load_indexed_png(PackContext *ctx, const char *path, unsigned *w, unsigned *h) {
    pack_add_dep(ctx, path);
    unsigned char *image = NULL;
    LodePNGState state;
    lodepng_state_init(&state);
    state.info_raw.colortype = LCT_PALETTE;
    state.info_raw.bitdepth  = 8;
    state.decoder.color_convert = 0; /* сохранить сырые индексы палитры 0..255 */

    unsigned char *png = NULL;
    size_t pngsize = 0;
    if (lodepng_load_file(&png, &pngsize, path) != 0) {
        fprintf(stderr, "Error: Cannot read PNG '%s'\n", path);
        exit(1);
    }
    unsigned err = lodepng_decode(&image, w, h, &state, png, pngsize);
    free(png);
    if (err) {
        fprintf(stderr, "Error decoding PNG '%s': %s\n", path, lodepng_error_text(err));
        exit(1);
    }
    if (state.info_png.color.colortype != LCT_PALETTE) {
        fprintf(stderr, "Warning: '%s' is not an indexed PNG! Use indexed palette mode.\n", path);
    }
    lodepng_state_cleanup(&state);
    return image;
}

static cJSON* load_json_file(PackContext *ctx, const char *path) {
    pack_add_dep(ctx, path);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Error: Cannot open JSON '%s'\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)len + 1);
    size_t nread = fread(buf, 1, (size_t)len, f);
    buf[nread] = '\0';
    fclose(f);

    cJSON *root = cJSON_Parse(buf);
    free(buf);
    if (!root) fprintf(stderr, "Error: Invalid JSON syntax in '%s'\n", path);
    return root;
}

static int dispatch_asset(PackContext *ctx, const char *asset_json_path) {
    cJSON *doc = load_json_file(ctx, asset_json_path);
    if (!doc) return 0;

    cJSON *jtype = cJSON_GetObjectItem(doc, "type");
    if (!cJSON_IsString(jtype)) {
        fprintf(stderr, "Error: Missing 'type' in '%s'\n", asset_json_path);
        cJSON_Delete(doc);
        return 0;
    }

    int ok = 0;
    if (strcmp(jtype->valuestring, "sprite") == 0) {
        ok = mod_pack_sprite(ctx, doc, asset_json_path);
    } else if (strcmp(jtype->valuestring, "tilemap") == 0) {
        ok = mod_pack_tilemap(ctx, doc, asset_json_path);
    } else if (strcmp(jtype->valuestring, "text") == 0) {
        ok = mod_pack_text(ctx, doc, asset_json_path);
    } else {
        fprintf(stderr, "Error: Unknown asset type '%s' in '%s'\n", jtype->valuestring, asset_json_path);
    }

    cJSON_Delete(doc);
    return ok;
}int main(int argc, char **argv) {
    if (argc < 2) {
        printf("Usage: %s <root_manifest.json>\n", argv[0]);
        return 1;
    }

    if (argc == 3 && strcmp(argv[1], "--dump") == 0) {
        return mod_dump_bank(argv[2]);
    }

    PackContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.ctrl_ptr = 0x0020 + MAX_DIR_ENTRIES * sizeof(TableDesc); /* место под заголовок и каталог */
    ctx.stat_ptr = 0x4000; /* статика начинается после Control Page */

    cJSON *root = load_json_file(&ctx, argv[1]);
    if (!root) return 1;

    cJSON *jbank = cJSON_GetObjectItem(root, "bank_id");
    ctx.bank_id = cJSON_IsString(jbank) ? (uint8_t)strtol(jbank->valuestring, NULL, 0) : 0xFD;

    cJSON *jdbank = cJSON_GetObjectItem(root, "data_bank_id");
    if (cJSON_IsString(jdbank)) {
        ctx.data_bank_id = (uint8_t)strtol(jdbank->valuestring, NULL, 0);
        ctx.has_separate_data_bank = (ctx.data_bank_id != ctx.bank_id);
    } else {
        ctx.data_bank_id = ctx.bank_id;
    }

    /* 1. Вьюпорты из корневого манифеста */
    cJSON *jvps = cJSON_GetObjectItem(root, "viewports");
    if (jvps && !mod_pack_viewports(&ctx, jvps)) return 1;

    /* 2. Подключённые локальные манифесты ассетов */
    cJSON *jinc = cJSON_GetObjectItem(root, "include");
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, jinc) {
        if (cJSON_IsString(item)) {
            char sub_path[512];
            pack_resolve_path(argv[1], item->valuestring, sub_path, sizeof(sub_path));
            if (!dispatch_asset(&ctx, sub_path)) return 1;
        }
    }

    /* 3. Слои из корневого манифеста (после include, чтобы разрешить имена карт) */
    cJSON *jlayers = cJSON_GetObjectItem(root, "layers");
    if (jlayers && !mod_pack_layers(&ctx, jlayers)) return 1;

    /* 4. Запись BankHeader и Directory в начало банка */
    BankHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.signature   = 0x5033; /* "P3" */
    hdr.version     = 7;
    hdr.bank_id     = ctx.bank_id;
    hdr.dir_count   = ctx.dir_count;
    hdr.dir_offset  = 0x0020;
    hdr.remap_tbl   = 0xFF;
    hdr.blend_tbl   = 0xFF;
    hdr.shaders_tbl = 0xFF;

    memcpy(ctx.bank_mem + 0x0000, &hdr, sizeof(hdr));
    memcpy(ctx.bank_mem + 0x0020, ctx.dir, ctx.dir_count * sizeof(TableDesc));

    /* 5. Сохранение бинарника банка (.bnk) */
    const char *out_bin = cJSON_GetStringValue(cJSON_GetObjectItem(root, "out_bin"));
    if (!out_bin) out_bin = "build/bank.bnk";
    ensure_parent_dir(out_bin);
    uint32_t final_size = ctx.stat_ptr > 0x4000 ? ctx.stat_ptr : ctx.ctrl_ptr;

    FILE *fb = fopen(out_bin, "wb");
    if (!fb) { perror(out_bin); return 1; }
    fwrite(ctx.bank_mem, 1, final_size, fb);
    fclose(fb);

    /* 6. Сохранение заголовочных файлов (.h и .inc) */
    const char *out_h = cJSON_GetStringValue(cJSON_GetObjectItem(root, "out_h"));
    if (out_h) {
        ensure_parent_dir(out_h);
        FILE *fh = fopen(out_h, "w");
        fprintf(fh, "/* Auto-generated by p3pack */\n#ifndef P3PACK_RES_H\n#define P3PACK_RES_H\n");
        for (int i = 0; i < ctx.symbol_count; i++) {
            fprintf(fh, "#define %-28s 0x%04X\n", ctx.symbols[i].name, ctx.symbols[i].value);
        }
        fprintf(fh, "#endif\n");
        fclose(fh);
    }

    const char *out_inc = cJSON_GetStringValue(cJSON_GetObjectItem(root, "out_inc"));
    if (out_inc) {
        ensure_parent_dir(out_inc);
        FILE *fi = fopen(out_inc, "w");
        fprintf(fi, "; Auto-generated by p3pack\n");
        for (int i = 0; i < ctx.symbol_count; i++) {
            fprintf(fi, "%-28s EQU 0x%04X\n", ctx.symbols[i].name, ctx.symbols[i].value);
        }
        fclose(fi);
    }

    /* 7. Генерация .d файла зависимостей для инкрементальной сборки Make */
    char dep_path[512];
    snprintf(dep_path, sizeof(dep_path), "%s.d", out_bin);
    FILE *fd = fopen(dep_path, "w");
    if (fd) {
        fprintf(fd, "%s:", out_bin);
        for (int i = 0; i < ctx.dep_count; i++) {
            fprintf(fd, " %s", ctx.deps[i]);
        }
        fprintf(fd, "\n");
        fclose(fd);
    }

    printf("[p3pack] OK -> %s (%u bytes | Ctrl: %u/16384 B | Tables: %u)\n",
           out_bin, final_size, ctx.ctrl_ptr, ctx.dir_count);

    cJSON_Delete(root);
    return 0;
}
