/* p3dtest.c — Интеграционный тест LX-GPU P3D Engine (Clear + Line + Sprite + Text) */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "p3d_hw.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"

#define ARGS_ROM_ADDR 0x0FE0
#define TABLE_PAGE    0xC6
#define FB_PAGE       0xC5

#define TBL_VIEWPORTS 1
#define TBL_SPRITES   3
#define TBL_FRAMES    4
#define TBL_TEXT      8
#define TBL_FONT      9

#define DMA_UPLOAD(src, bank, off, bytes) do { \
    memcpy(dma_buf, (src), (bytes)); \
    p3d_dma_copy(p3d_phys(dma_buf), (bank), (off), ((bytes) + 1) / 2); \
} while (0)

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
    int16_t  min_x, max_x;
    int16_t  min_y, max_y;
    int16_t  cam_x, cam_y;
    uint8_t  cam_fx, cam_fy;
    uint8_t  flags;
    uint8_t  bg_color;
} Viewport;

typedef struct {
    int16_t  x, y;
    uint16_t frame;
    uint8_t  shader;
    uint8_t  arg;
} Sprite;

typedef struct {
    uint16_t offset;
    uint16_t stride;
    uint8_t  w, h;
    uint8_t  ax, ay;
} FrameDesc;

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
        printf("GPU shader %u error: %u\n", shader_id, st & 0x7F);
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

int main(void) {
    uint8_t crtc_saved[22];
    uint8_t i, st;
    GpuArgs args;

    static uint8_t dma_pool[2048];
    uint8_t* dma_buf = (uint8_t*)(((uint16_t)dma_pool + 1) & ~1);

    static const uint8_t spr_gfx[64] = {
        0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,
        0x00,0x0F,0x0C,0x0C,0x0C,0x0C,0x0F,0x00,
        0x0F,0x0C,0x0E,0x0E,0x0E,0x0E,0x0C,0x0F,
        0x0F,0x0C,0x0E,0x00,0x00,0x0E,0x0C,0x0F,
        0x0F,0x0C,0x0E,0x00,0x00,0x0E,0x0C,0x0F,
        0x0F,0x0C,0x0E,0x0E,0x0E,0x0E,0x0C,0x0F,
        0x00,0x0F,0x0C,0x0C,0x0C,0x0C,0x0F,0x00,
        0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00
    };

    if (((uint16_t)dma_buf & 0x3FFF) + 1024 > 0x4000) {
        dma_buf += 1024;
    }

    printf("1. Loading firmware...\n");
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

    printf("2. Uploading tables to 0x%02X via SH_COPY...\n", TABLE_PAGE);
    {
        static BankHeader hdr;
        static TableDesc  dir[5];
        static Viewport   vp;
        static Sprite     spr;
        static FrameDesc  frm[2];
        static uint8_t    txt[18];
        static uint8_t    fnt[512];

        memset(&hdr, 0, sizeof(hdr));
        hdr.signature   = 0x5033;
        hdr.version     = 7;
        hdr.bank_id     = TABLE_PAGE;
        hdr.dir_count   = 5;
        hdr.dir_offset  = 0x0020;
        hdr.remap_tbl   = 0xFF;
        hdr.blend_tbl   = 0xFF;
        hdr.shaders_tbl = 0xFF;
        DMA_UPLOAD(&hdr, TABLE_PAGE, 0x0000, sizeof(hdr));

        memset(dir, 0, sizeof(dir));
        /* 0: VIEWPORTS */
        dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1;
        dir[0].src_bank = TABLE_PAGE; dir[0].src_offset = 0x0200;

        /* 1: TEXT ("ALESTE LX") */
        dir[1].kind = TBL_TEXT; dir[1].flags = 0x01; dir[1].count = 9;
        dir[1].src_bank = TABLE_PAGE; dir[1].src_offset = 0x0300;
        dir[1].w = 9; dir[1].h = 1; dir[1].aux = 2;

        /* 2: FONT (64 glyphs 8x8) */
        dir[2].kind = TBL_FONT; dir[2].count = 64;
        dir[2].src_bank = TABLE_PAGE; dir[2].src_offset = 0x0400;
        dir[2].w = 8; dir[2].h = 8; dir[2].param0 = 0x20;

        /* 3: SPRITES */
        dir[3].kind = TBL_SPRITES; dir[3].count = 1;
        dir[3].src_bank = TABLE_PAGE; dir[3].src_offset = 0x0600;
        dir[3].dst_bank = TABLE_PAGE; dir[3].aux = 4;

        /* 4: FRAMES */
        dir[4].kind = TBL_FRAMES; dir[4].count = 2;
        dir[4].src_bank = TABLE_PAGE; dir[4].src_offset = 0x0620;
        DMA_UPLOAD(dir, TABLE_PAGE, 0x0020, sizeof(dir));

        memset(&vp, 0, sizeof(vp));
        vp.min_x = 0; vp.max_x = 319;
        vp.min_y = 0; vp.max_y = 199;
        vp.flags = 0x01;
        vp.bg_color = 0x01;
        DMA_UPLOAD(&vp, TABLE_PAGE, 0x0200, sizeof(vp));

        /* TEXT Buffer: char + attr [fg:4 | bg:4] */
        txt[0]='A'; txt[1]=0xF0; txt[2]='L'; txt[3]=0xF0; txt[4]='E'; txt[5]=0xF0;
        txt[6]='S'; txt[7]=0xF0; txt[8]='T'; txt[9]=0xF0; txt[10]='E'; txt[11]=0xF0;
        txt[12]=' '; txt[13]=0x00; txt[14]='L'; txt[15]=0xE0; txt[16]='X'; txt[17]=0xE0;
        DMA_UPLOAD(txt, TABLE_PAGE, 0x0300, sizeof(txt));

        /* FONT 1bpp Glyphs (ASCII 0x20..0x5F) */
        memset(fnt, 0, sizeof(fnt));
        memcpy(fnt + ('A' - 0x20)*8, "\x18\x3C\x66\x66\x7E\x66\x66\x00", 8);
        memcpy(fnt + ('E' - 0x20)*8, "\x7E\x60\x60\x7C\x60\x60\x7E\x00", 8);
        memcpy(fnt + ('L' - 0x20)*8, "\x60\x60\x60\x60\x60\x60\x7E\x00", 8);
        memcpy(fnt + ('S' - 0x20)*8, "\x3C\x66\x60\x3C\x06\x66\x3C\x00", 8);
        memcpy(fnt + ('T' - 0x20)*8, "\x7E\x18\x18\x18\x18\x18\x18\x00", 8);
        memcpy(fnt + ('X' - 0x20)*8, "\x66\x66\x3C\x18\x3C\x66\x66\x00", 8);
        DMA_UPLOAD(fnt, TABLE_PAGE, 0x0400, sizeof(fnt));

        memset(&spr, 0, sizeof(spr));
        spr.x = 160; spr.y = 100; spr.frame = 1; spr.shader = SH_SPRITES;
        DMA_UPLOAD(&spr, TABLE_PAGE, 0x0600, sizeof(spr));

        memset(frm, 0, sizeof(frm));
        frm[1].offset = 0x0700; frm[1].stride = 8;
        frm[1].w = 8; frm[1].h = 8; frm[1].ax = 4; frm[1].ay = 4;
        DMA_UPLOAD(frm, TABLE_PAGE, 0x0620, sizeof(frm));

        DMA_UPLOAD(spr_gfx, TABLE_PAGE, 0x0700, sizeof(spr_gfx));
    }

    printf("3. Switching video mode and rendering...\n");
    for (i = 0; i < 22; i++) crtc_saved[i] = p3d_crtc_get(i);
    p3d_vblank_wait();
    p3d_crtc_set(12, 0); p3d_crtc_set(13, 0); p3d_crtc_set(19, FB_PAGE); p3d_crtc_set(6, 25);
    p3d_crtc_set(20, 0x07); p3d_crtc_set(21, 0x02); p3d_crtc_set(18, 0x03);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0x00F); p3d_pal_set(12, 0xF00); p3d_pal_set(14, 0xFF0); p3d_pal_set(15, 0xFFF);

    memset(&args, 0, sizeof(args));
    args.viewport = 0;
    p3d_call(SH_CLEAR, &args);
    p3d_call(SH_DBG_LINE, &args);

    args.table = 3;
    args.count = 1;
    p3d_call(SH_SPRITES, &args);

    /* Вывод текста "ALESTE LX" на X=124, Y=40 */
    memset(&args, 0, sizeof(args));
    args.table    = 1;
    args.viewport = 0;
    args.count    = 9;
    args.param    = ((uint16_t)40 << 8) | 124;
    p3d_call(SH_TEXT, &args);

    p3d_port_out(PORT_MMIO_PAGE, 0); /* возвращаем MMIO страницу на PIC/систему перед опросом клавиатуры */
    getchar();
    p3d_vblank_wait();
    for (i = 0; i < 22; i++) p3d_crtc_set(i, crtc_saved[i]);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0xFFF);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    return 0;
}