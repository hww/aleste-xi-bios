/* p3dscene.c — Загрузка и рендеринг скомпилированного Table Bank (p3dscene.bnk) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "p3d_hw.h"
#include "demo_scene.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"

#ifndef ASSETS_PATH
#define ASSETS_PATH ""
#endif

#define ARGS_ROM_ADDR 0x0FE0
#define TABLE_PAGE    0xC6
#define FB_PAGE       0xC5

typedef struct {
    uint16_t signature;
    uint8_t  version;
    uint8_t  bank_id;
    uint8_t  dir_count;
    uint8_t  flags;
    uint16_t dir_offset;
    uint8_t  remap_tbl;
    uint8_t  blend_tbl;
    uint8_t  shaders_tbl;
    uint8_t  _r[5];
} BankHeader;

typedef struct {
    uint8_t  table;
    uint8_t  viewport;
    uint16_t first;
    uint16_t count;
    uint16_t param;
    uint8_t  flags;
    uint8_t  fb_page;
    uint16_t table_page;
    uint16_t _r[2];
} GpuArgs;

typedef struct {
    uint16_t kind;
    uint16_t flags;
    uint16_t count;
    uint16_t src_bank;
    uint16_t src_offset;
    uint16_t dst_bank;
    uint16_t dst_offset;
    uint16_t w;
    uint16_t h;
    uint16_t aux;
    uint16_t param0;
    uint16_t param1;
    uint16_t _reserved[4];
} TableDesc;

typedef struct {
    int16_t  x, y;
    uint16_t frame;
    uint8_t  shader;
    uint8_t  arg;
} Sprite;

typedef struct {
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    GpuArgs  args;
} GpuShaderPacket;

typedef struct {
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    uint16_t src_bank;
    uint16_t src_offset;
    uint16_t dst_bank;
    uint16_t dst_offset;
    uint16_t word_count;
    uint16_t _pad;
} GpuCopyPacket;

static uint8_t          pkt_pool[64];
static GpuShaderPacket* call_pkt;
static uint32_t         call_pkt_phys;

/* Выровненный 4 КБ staging-буфер, гарантированно не пересекающий 16 КБ окно Z80 */
static uint8_t  bnk_pool[8192];
static uint8_t* bnk_stage;

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs* args) {
    uint8_t st;
    call_pkt->load_words      = sizeof(GpuArgs) / 2;
    call_pkt->load_addr       = ARGS_ROM_ADDR;
    call_pkt->entry_addr      = shader_id;
    call_pkt->args            = *args;
    call_pkt->args.fb_page    = FB_PAGE;
    call_pkt->args.table_page = TABLE_PAGE;

    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    if (st & 0x7F) {
        printf("GPU shader 0x%02X error: %u\n", shader_id, st & 0x7F);
    }
    return st;
}

static uint8_t p3d_dma_copy(uint32_t src_phys, uint8_t dst_bank, uint16_t dst_offset, uint16_t words) {
    uint8_t st;
    GpuCopyPacket* cp = (GpuCopyPacket*)call_pkt;
    cp->load_words = 6;
    cp->load_addr  = ARGS_ROM_ADDR;
    cp->entry_addr = SH_COPY;
    cp->src_bank   = (uint8_t)(src_phys >> 16);
    cp->src_offset = (uint16_t)(src_phys & 0xFFFF);
    cp->dst_bank   = dst_bank;
    cp->dst_offset = dst_offset;
    cp->word_count = words;
    cp->_pad       = 0;

    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    if (st & 0x7F) {
        printf("GPU SH_COPY error: %u\n", st & 0x7F);
    }
    return st;
}

static int load_table_bank_file(const char* filename, uint8_t target_page) {
    FILE* f = fopen(filename, "rb");
    BankHeader* hdr;
    TableDesc* dir;
    Sprite* spr;
    uint16_t offset = 0;
    size_t nread;
    uint8_t old_bank;
    uint8_t i;

    if (!f) {
        printf("Error: Cannot open bank file '%s'\n", filename);
        return 0;
    }

    nread = fread(bnk_stage, 1, 4096, f);
    if (nread < sizeof(BankHeader)) {
        fclose(f);
        return 0;
    }

    hdr = (BankHeader*)bnk_stage;
    if (hdr->signature != 0x5033) {
        printf("Error: Invalid P3 signature (0x%04X)\n", hdr->signature);
        fclose(f);
        return 0;
    }

    old_bank = hdr->bank_id;
    hdr->bank_id = target_page;
    dir = (TableDesc*)(bnk_stage + hdr->dir_offset);
    for (i = 0; i < hdr->dir_count; i++) {
        if (dir[i].src_bank == old_bank) dir[i].src_bank = target_page;
        if (dir[i].dst_bank == old_bank) dir[i].dst_bank = target_page;
    }

    /* Оживляем 1-й спрайт в пуле DIR_PLAYER_SHIP в Control Page */
    spr = (Sprite*)(bnk_stage + dir[DIR_PLAYER_SHIP].src_offset);
    spr[0].x      = 160;
    spr[0].y      = 110;
    spr[0].frame  = 1;
    spr[0].shader = SH_SPRITES;
    spr[0].arg    = 0;

    p3d_dma_copy(p3d_phys(bnk_stage), target_page, offset, (uint16_t)((nread + 1) / 2));
    offset += (uint16_t)nread;

    while ((nread = fread(bnk_stage, 1, 4096, f)) > 0) {
        p3d_dma_copy(p3d_phys(bnk_stage), target_page, offset, (uint16_t)((nread + 1) / 2));
        offset += (uint16_t)nread;
    }

    fclose(f);
    printf("Loaded '%s' (%u bytes) into page 0x%02X\n", filename, offset, target_page);
    return 1;
}

int main(void) {
    uint8_t crtc_saved[22];
    uint8_t i, st;
    GpuArgs args;

    bnk_stage = (uint8_t*)(((uint16_t)bnk_pool + 1) & ~1);
    if (((uint16_t)bnk_stage & 0x3FFF) + 4096 > 0x4000) {
        bnk_stage += 4096;
    }

    printf("1. Loading GPU firmware...\n");
    {
        static uint16_t fw_pool[4400];
        uint16_t* fw_aligned = (uint16_t*)(((uint16_t)fw_pool + 1) & ~1);
        if (((uint16_t)fw_aligned & 0x3FFF) + sizeof(pk_p3de) > 0x4000) {
            fw_aligned += 2200;
        }
        memcpy(fw_aligned, pk_p3de, sizeof(pk_p3de));
        p3d_gpu_start(p3d_phys(fw_aligned));
    }
    st = p3d_gpu_wait();
    if (st & 0x7F) return 1;

    call_pkt = (GpuShaderPacket*)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);

    printf("2. Loading compiled Table Bank (P3DSCENE.BNK)...\n");
    if (!load_table_bank_file(ASSETS_PATH "P3DSCENE.BNK", TABLE_PAGE)) {
        return 1;
    }

    printf("3. Switching video mode and rendering scene...\n");
    for (i = 0; i < 22; i++) crtc_saved[i] = p3d_crtc_get(i);
    p3d_vblank_wait();
    p3d_crtc_set(12, 0); p3d_crtc_set(13, 0); p3d_crtc_set(19, FB_PAGE); p3d_crtc_set(6, 25);
    p3d_crtc_set(20, 0x07); p3d_crtc_set(21, 0x02); p3d_crtc_set(18, 0x03);

    p3d_pal_set(0,  0x000);
    p3d_pal_set(1,  0x126);
    p3d_pal_set(3,  0x36B);
    p3d_pal_set(6,  0xEFF);
    p3d_pal_set(7,  0xEFF);
    p3d_pal_set(9,  0xE32);
    p3d_pal_set(10, 0xF92);
    p3d_pal_set(11, 0xFE5);
    p3d_pal_set(14, 0x2CE);
    p3d_pal_set(15, 0xFFF);

    /* Проход 1: Очистка вьюпорта VP_MAIN */
    memset(&args, 0, sizeof(args));
    args.viewport = VP_MAIN;
    p3d_call(SH_CLEAR, &args);

    /* Проход 2: Отрисовка тайлового слоя LYR_BG (из DIR_LAYERS) */
    memset(&args, 0, sizeof(args));
    args.table    = DIR_LAYERS;
    args.viewport = VP_MAIN;
    args.first    = LYR_BG;
    args.count    = 1;
    p3d_call(SH_LAYERS, &args);

    /* Проход 3: Отрисовка спрайта истребителя (DIR_PLAYER_SHIP) */
    memset(&args, 0, sizeof(args));
    args.table    = DIR_PLAYER_SHIP;
    args.viewport = VP_MAIN;
    args.first    = 0;
    args.count    = 1;
    p3d_call(SH_SPRITES, &args);

    /* Проход 4: Вывод HUD-строки ("ALESTE LX  SCORE 001200") в X=64, Y=180 */
    memset(&args, 0, sizeof(args));
    args.table    = DIR_HUD_BAR;
    args.viewport = VP_MAIN;
    args.count    = 24;
    args.param    = ((uint16_t)180 << 8) | 64;
    p3d_call(SH_TEXT, &args);

    p3d_port_out(PORT_MMIO_PAGE, 0);
    getchar();
    p3d_vblank_wait();
    for (i = 0; i < 22; i++) p3d_crtc_set(i, crtc_saved[i]);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0xFFF);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    return 0;
}
