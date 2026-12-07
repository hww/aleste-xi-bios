/* p3dscene.c — Загрузка и рендеринг скомпилированного Table Bank (P3DSCENE.BNK) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_hw.h"
#include "demo_scene.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"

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

static const int8_t sin32[32] = {
      0,   6,  12,  18,  23,  27,  30,  31,
     32,  31,  30,  27,  23,  18,  12,   6,
      0,  -6, -12, -18, -23, -27, -30, -31,
    -32, -31, -30, -27, -23, -18, -12,  -6
};

static uint8_t          pkt_pool[64];
static GpuShaderPacket* call_pkt;
static uint32_t         call_pkt_phys;

static uint8_t  io_pool[1024];
static uint8_t* io_buf;

static uint16_t lyr_off;
static uint16_t spr_off;
static uint16_t txt_off;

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
    uint16_t offset = 0;
    uint16_t dir_off = 0;
    uint8_t  dir_cnt = 0;
    uint8_t  old_bank = 0;
    size_t   nread;
    uint8_t  i;

    if (!f) {
        printf("Error: Cannot open bank file '%s'\n", filename);
        return 0;
    }

    nread = fread(io_buf, 1, 512, f);
    if (nread < sizeof(BankHeader)) {
        fclose(f);
        return 0;
    }

    hdr = (BankHeader*)io_buf;
    if (hdr->signature != 0x5033) {
        printf("Error: Invalid P3 signature (0x%04X)\n", hdr->signature);
        fclose(f);
        return 0;
    }

    old_bank = hdr->bank_id;
    dir_cnt  = hdr->dir_count;
    dir_off  = hdr->dir_offset;
    hdr->bank_id = target_page;

    dir     = (TableDesc*)(io_buf + dir_off);
    lyr_off = dir[DIR_LAYERS].src_offset;
    spr_off = dir[DIR_PLAYER_SHIP].src_offset;
    txt_off = dir[DIR_HUD_BAR].src_offset;

    for (i = 0; i < dir_cnt; i++) {
        if (dir[i].src_bank == old_bank) dir[i].src_bank = target_page;
        if (dir[i].dst_bank == old_bank) dir[i].dst_bank = target_page;
    }

    p3d_dma_copy(p3d_phys(io_buf), target_page, offset, (uint16_t)((nread + 1) / 2));
    offset += (uint16_t)nread;

    while ((nread = fread(io_buf, 1, 512, f)) > 0) {
        p3d_dma_copy(p3d_phys(io_buf), target_page, offset, (uint16_t)((nread + 1) / 2));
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

    io_buf = (uint8_t*)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 512 > 0x4000) {
        io_buf += 512;
    }

    printf("1. Loading GPU firmware...\n");
    p3d_gpu_start(p3d_phys((const void*)pk_p3de));
    st = p3d_gpu_wait();
    if (st & 0x7F) return 1;

    call_pkt = (GpuShaderPacket*)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);

    printf("2. Loading compiled Table Bank (P3DSCENE.BNK)...\n");
    if (!load_table_bank_file("P3DSCENE.BNK", TABLE_PAGE)) {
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

    {
        uint16_t tick = 0;
        uint32_t score = 1200;
        Sprite   ship;
        char     hud_str[28];

        ship.shader = SH_SPRITES;
        ship.arg    = 0;

        while (1) {
            p3d_port_out(PORT_MMIO_PAGE, 0);
            if (bdos(6, 0xFF) != 0) break;

            p3d_vblank_wait();

            /* 1. Дальний слой BG (медленный: скорость 1) */
            {
                int16_t sc[2];
                sc[0] = (64 + sin32[(tick >> 3) & 31]) & 0x1FF;
                sc[1] = (tick) & 0xFF;
                memcpy(io_buf, sc, sizeof(sc));
                p3d_dma_copy(p3d_phys(io_buf), TABLE_PAGE, lyr_off + 12, 2);
            }

            /* 2. Ближний слой FG (быстрый: скорость 3 — параллакс) */
            {
                int16_t sc[2];
                sc[0] = (64 + sin32[(tick >> 2) & 31] * 2) & 0x1FF;
                sc[1] = (tick * 3) & 0xFF;
                memcpy(io_buf, sc, sizeof(sc));
                p3d_dma_copy(p3d_phys(io_buf), TABLE_PAGE, lyr_off + 32 + 12, 2);
            }

            /* 3. Движение корабля + анимация пламени сопла */
            ship.x     = 160 + sin32[(tick >> 1) & 31] * 2;
            ship.y     = 110 + sin32[((tick >> 1) + 8) & 31];
            ship.frame = 1 + ((tick >> 1) & 3);
            memcpy(io_buf, &ship, sizeof(ship));
            p3d_dma_copy(p3d_phys(io_buf), TABLE_PAGE, spr_off, sizeof(ship) / 2);

            /* 4. Счётчик очков в HUD */
            if ((tick & 3) == 0) {
                score += 10;
                sprintf(hud_str, "ALESTE LX  SCORE %06lu ", score);
                for (i = 0; i < 24; i++) {
                    io_buf[i * 2 + 0] = (uint8_t)hud_str[i];
                    io_buf[i * 2 + 1] = 0xF0;
                }
                p3d_dma_copy(p3d_phys(io_buf), TABLE_PAGE, txt_off, 24);
            }

            /* 5. Рендер кадра (2 слоя параллакса + спрайт + HUD) */
            memset(&args, 0, sizeof(args));
            args.viewport = VP_MAIN;
            p3d_call(SH_CLEAR, &args);

            memset(&args, 0, sizeof(args));
            args.table    = DIR_LAYERS;
            args.viewport = VP_MAIN;
            args.first    = 0;
            args.count    = 2;
            p3d_call(SH_LAYERS, &args);

            memset(&args, 0, sizeof(args));
            args.table    = DIR_PLAYER_SHIP;
            args.viewport = VP_MAIN;
            args.first    = 0;
            args.count    = 1;
            p3d_call(SH_SPRITES, &args);

            memset(&args, 0, sizeof(args));
            args.table    = DIR_HUD_BAR;
            args.viewport = VP_MAIN;
            args.count    = 24;
            args.param    = ((uint16_t)180 << 8) | 64;
            p3d_call(SH_TEXT, &args);

            tick++;
        }
    }

    p3d_port_out(PORT_MMIO_PAGE, 0);
    p3d_vblank_wait();
    for (i = 0; i < 22; i++) p3d_crtc_set(i, crtc_saved[i]);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0xFFF);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    return 0;
}