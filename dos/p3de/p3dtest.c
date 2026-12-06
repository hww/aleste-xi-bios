/* p3dtest.c — Интеграционный тест LX-GPU P3D Engine (32-byte TableDesc) */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "p3d_hw.h"
#include "build/pk_p3de.h"

#define VEC_BASE      0x0020
#define TABLE_PAGE    0xCA    /* Свободная 64 КБ страница в слоте 3 (программа в 0xC9, видео в 0xC5) */
#define FB_PAGE       0xC5    /* Кадровый буфер 320x200 */

#define SH_CLEAR      1
#define SH_COPY       2
#define SH_SPRITES    5
#define SH_TEXT       6

#define TBL_VIEWPORTS 1
#define TBL_SPRITES   3
#define TBL_FRAMES    4
#define TBL_TEXT      8
#define TBL_FONT      9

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
    uint8_t  _r[7];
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

/* Пакет вызова шейдера с передачей аргументов в регистрах */
typedef struct {
    uint16_t word_count;    /* 16 слов (8 инструкций) */
    uint16_t rom_target;    /* 0x0F00 */
    uint16_t table;         uint16_t op_r20; /* 0x2280: LDI R20, #table */
    uint16_t viewport;      uint16_t op_r21; /* 0x22A0: LDI R21, #viewport */
    uint16_t first;         uint16_t op_r22; /* 0x22C0: LDI R22, #first */
    uint16_t count;         uint16_t op_r23; /* 0x22E0: LDI R23, #count */
    uint16_t param;         uint16_t op_r24; /* 0x2300: LDI R24, #param */
    uint16_t fb_page;       uint16_t op_r30; /* 0x23C0: LDI R30, #fb_page */
    uint16_t tbl_page;      uint16_t op_r31; /* 0x23E0: LDI R31, #tbl_page */
    uint16_t jmp_lo;        uint16_t jmp_hi; /* JMP vec_table[shader_id] */
} GpuCallPacket;

static uint8_t        pkt_pool[64];
static GpuCallPacket* call_pkt;
static uint32_t       call_pkt_phys;

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs* args) {
    uint8_t st;
    call_pkt->word_count = 16;
    call_pkt->rom_target = 0x0F00;
    call_pkt->table      = args->table;    call_pkt->op_r20 = 0x2280;
    call_pkt->viewport   = args->viewport; call_pkt->op_r21 = 0x22A0;
    call_pkt->first      = args->first;    call_pkt->op_r22 = 0x22C0;
    call_pkt->count      = args->count;    call_pkt->op_r23 = 0x22E0;
    call_pkt->param      = args->param;    call_pkt->op_r24 = 0x2300;
    call_pkt->fb_page    = FB_PAGE;        call_pkt->op_r30 = 0x23C0;
    call_pkt->tbl_page   = TABLE_PAGE;     call_pkt->op_r31 = 0x23E0;
    call_pkt->jmp_lo     = 0x1000 | (VEC_BASE + shader_id );
    call_pkt->jmp_hi     = 0x4000;

    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    if (st & 0x7F) {
        printf("GPU shader %u error: %u\n", shader_id, st & 0x7F);
    }
    return st;
}

static uint8_t p3d_dma_copy(uint32_t src_phys, uint8_t dst_bank, uint16_t dst_offset, uint16_t words) {
    uint8_t st;
    call_pkt->word_count = 16;
    call_pkt->rom_target = 0x0F00;
    call_pkt->table      = (uint8_t)(src_phys >> 16);     call_pkt->op_r20 = 0x2280;
    call_pkt->viewport   = (uint16_t)(src_phys & 0xFFFF); call_pkt->op_r21 = 0x22A0;
    call_pkt->first      = dst_bank;                      call_pkt->op_r22 = 0x22C0;
    call_pkt->count      = dst_offset;                    call_pkt->op_r23 = 0x22E0;
    call_pkt->param      = words;                         call_pkt->op_r24 = 0x2300;
    call_pkt->fb_page    = FB_PAGE;                       call_pkt->op_r30 = 0x23C0;
    call_pkt->tbl_page   = TABLE_PAGE;                    call_pkt->op_r31 = 0x23E0;
    call_pkt->jmp_lo     = 0x1000 | (VEC_BASE + (SH_COPY * 2));
    call_pkt->jmp_hi     = 0x4000;

    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    if (st & 0x7F) {
        printf("GPU SH_COPY error: %u\n", st & 0x7F);
    }
    return st;
}

static void p3d_dump_mmu(void) {
    uint8_t ss = p3d_port_in(0xFA);
    uint8_t w;
    printf("MMU super_slot=0x%02X: ", ss);
    for (w = 0; w < 4; w++) {
        uint8_t slot = (ss >> (w * 2)) & 3;
        uint8_t bank = p3d_port_in((uint8_t)(0xE0 + slot * 4 + w));
        printf("W%u=[S%u:B%02X] ", w, slot, bank);
    }
    printf("\n");
}

int main(void) {
    uint8_t crtc_saved[22];
    uint8_t i, st;
    GpuArgs args;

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

    p3d_dump_mmu();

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
    if (st & 0x7F) {
        printf("ERROR: GPU loader failed with code %u\n", st & 0x7F);
        return 1;
    }

    call_pkt = (GpuCallPacket*)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);

    printf("2. Uploading tables to 0x%02X via SH_COPY...\n", TABLE_PAGE);
    {
        static BankHeader hdr;
        static TableDesc  dir[5];
        static Viewport   vp;
        static Sprite     spr;
        static FrameDesc  frm[2];

        memset(&hdr, 0, sizeof(hdr));
        hdr.signature   = 0x5033;
        hdr.version     = 7;
        hdr.bank_id     = TABLE_PAGE;
        hdr.dir_count   = 5;
        hdr.dir_offset  = 0x0020;
        hdr.remap_tbl   = 0xFF;
        hdr.blend_tbl   = 0xFF;
        hdr.shaders_tbl = 0xFF;
        p3d_dma_copy(p3d_phys(&hdr), TABLE_PAGE, 0x0000, sizeof(hdr) / 2);

        memset(dir, 0, sizeof(dir));
        /* 0: VIEWPORTS */
        dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1;
        dir[0].src_bank = TABLE_PAGE; dir[0].src_offset = 0x0200;
        /* 3: SPRITES */
        dir[3].kind = TBL_SPRITES; dir[3].count = 1;
        dir[3].src_bank = TABLE_PAGE; dir[3].src_offset = 0x0600;
        dir[3].dst_bank = TABLE_PAGE; dir[3].aux = 4;
        /* 4: FRAMES */
        dir[4].kind = TBL_FRAMES; dir[4].count = 2;
        dir[4].src_bank = TABLE_PAGE; dir[4].src_offset = 0x0620;
        p3d_dma_copy(p3d_phys(dir), TABLE_PAGE, 0x0020, sizeof(dir) / 2);

        memset(&vp, 0, sizeof(vp));
        vp.min_x = 0; vp.max_x = 319;
        vp.min_y = 0; vp.max_y = 199;
        vp.flags = 0x01;
        vp.bg_color = 0x01;
        p3d_dma_copy(p3d_phys(&vp), TABLE_PAGE, 0x0200, sizeof(vp) / 2);

        memset(&spr, 0, sizeof(spr));
        spr.x = 160; spr.y = 100; spr.frame = 1; spr.shader = SH_SPRITES;
        p3d_dma_copy(p3d_phys(&spr), TABLE_PAGE, 0x0600, sizeof(spr) / 2);

        memset(frm, 0, sizeof(frm));
        frm[1].offset = 0x0700; frm[1].stride = 8;
        frm[1].w = 8; frm[1].h = 8; frm[1].ax = 4; frm[1].ay = 4;
        p3d_dma_copy(p3d_phys(frm), TABLE_PAGE, 0x0620, sizeof(frm) / 2);

        p3d_dma_copy(p3d_phys(spr_gfx), TABLE_PAGE, 0x0700, sizeof(spr_gfx) / 2);
    }

    printf("4. Switching video mode...\n");
    for (i = 0; i < 22; i++) crtc_saved[i] = p3d_crtc_get(i);
    p3d_vblank_wait();
    p3d_crtc_set(12, 0); p3d_crtc_set(13, 0); p3d_crtc_set(19, FB_PAGE); p3d_crtc_set(6, 25);
    p3d_crtc_set(20, 0x07); p3d_crtc_set(21, 0x02); p3d_crtc_set(18, 0x03);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0x00F); p3d_pal_set(12, 0xF00); p3d_pal_set(14, 0xFF0); p3d_pal_set(15, 0xFFF);

    /* 5. Отрисовка кадра: CLEAR -> LINE(19) -> SPRITES */
    memset(&args, 0, sizeof(args));
    args.viewport = 0;
    p3d_call(SH_CLEAR, &args);

    p3d_call(19, &args);

    args.table = 3;
    args.count = 1;
    p3d_call(SH_SPRITES, &args);

    getchar();
    p3d_vblank_wait();
    for (i = 0; i < 22; i++) p3d_crtc_set(i, crtc_saved[i]);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0xFFF);
    return 0;
}
