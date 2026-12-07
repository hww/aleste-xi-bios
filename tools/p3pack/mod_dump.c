#include <stdio.h>
#include <stdlib.h>
#include "p3pack.h"

static const char* kind_name(uint16_t k) {
    switch (k) {
        case TBL_VIEWPORTS: return "VIEWPORTS";
        case TBL_LAYERS:    return "LAYERS";
        case TBL_SPRITES:   return "SPRITES";
        case TBL_FRAMES:    return "FRAMES";
        case TBL_TILEMAP:   return "TILEMAP";
        case TBL_BITMAP:    return "BITMAP";
        case TBL_SHIFTS:    return "SHIFTS";
        case TBL_TEXT:      return "TEXT";
        case TBL_FONT:      return "FONT";
        default:            return "OTHER";
    }
}

int mod_dump_bank(const char *bnk_path) {
    FILE *f = fopen(bnk_path, "rb");
    if (!f) { perror(bnk_path); return 1; }

    uint8_t mem[BANK_SIZE] = {0};
    size_t sz = fread(mem, 1, BANK_SIZE, f);
    fclose(f);

    const BankHeader *hdr = (const BankHeader *)mem;
    printf("=== DUMP: %s (%zu bytes) ===\n", bnk_path, sz);
    printf("Signature: 0x%04X ('%c%c') | Rev: %u | BankID: 0x%02X | DirCount: %u\n\n",
           hdr->signature, hdr->signature & 0xFF, hdr->signature >> 8,
           hdr->version, hdr->bank_id, hdr->dir_count);

    const TableDesc *dir = (const TableDesc *)(mem + hdr->dir_offset);
    printf("Idx | Kind      | Count | SrcBank:Off | DstBank:Off | WxH     | Aux | Param0 / Param1\n");
    printf("----+-----------+-------+-------------+-------------+---------+-----+----------------\n");

    for (int i = 0; i < hdr->dir_count; i++) {
        const TableDesc *t = &dir[i];
        printf("%3d | %-9s | %5u |   0x%02X:%04X |   0x%02X:%04X | %3ux%-3u | %3u | 0x%04X / 0x%04X\n",
               i, kind_name(t->kind), t->count,
               t->src_bank, t->src_offset, t->dst_bank, t->dst_offset,
               t->w, t->h, t->aux, t->param0, t->param1);
    }

    /* Детальный осмотр FRAMES и TILEMAP */
    for (int i = 0; i < hdr->dir_count; i++) {
        const TableDesc *t = &dir[i];
        if (t->kind == TBL_FRAMES) {
            printf("\n[Frames in Dir %d]\n", i);
            const FrameDesc *fr = (const FrameDesc *)(mem + t->src_offset);
            for (int j = 1; j < t->count; j++) {
                printf("  Frame %d: off=0x%04X, size=%ux%u, pivot=(%u,%u)\n",
                       j, fr[j].offset, fr[j].w, fr[j].h, fr[j].ax, fr[j].ay);
            }
        } else if (t->kind == TBL_TILEMAP) {
            const uint16_t *mw = (const uint16_t *)(mem + t->src_offset);
            int empty = 0, opaque = 0, fx = 0, fy = 0;
            for (int c = 0; c < t->count; c++) {
                if (mw[c] == 0) empty++;
                else {
                    if (mw[c] & 0x0008) opaque++;
                    if (mw[c] & 0x0001) fx++;
                    if (mw[c] & 0x0002) fy++;
                }
            }
            printf("\n[Tilemap in Dir %d]: total=%u | empty=%d | opaque=%d | flip_x=%d | flip_y=%d\n",
                   i, t->count, empty, opaque, fx, fy);
        }
    }
    return 0;
}
