/* p3dtest.c — Integration Test for LX-GPU P3D Engine (Revision 7)
 * Passes R29 = base_off (offset inside 64 KB page), R30 = FB_PAGE, R31 = table_page.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../demo/hw.h"
#include "build/pk_p3de.h"

#define VEC_BASE     0x0020
#define FB_PAGE      0xC5

#define SH_CLEAR     1
#define SH_COPY      2
#define SH_BLEND_LUT 3
#define SH_LAYERS    4
#define SH_SPRITES   5
#define SH_TEXT      6
#define SH_PARTICLES 7
#define SH_DBG_LINE  8

#define TBL_VIEWPORTS 1
#define TBL_LAYERS    2
#define TBL_SPRITES   3
#define TBL_FRAMES    4
#define TBL_TILEMAP   5
#define TBL_BITMAP    6
#define TBL_SHIFTS    7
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
    uint8_t  kind;
    uint8_t  flags;
    uint16_t count;
    uint16_t offset;
    uint8_t  bank;
    uint8_t  data_bank;
    uint8_t  aux;
    uint8_t  k0;
    uint16_t w, h;
    uint16_t p;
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

/* 2 KB buffer aligned to 2 bytes (any 16 KB Z80 window is supported via base_off!) */
static uint8_t  bank_pool[2050];
static uint8_t* bank_buf;
static uint8_t  table_page;
static uint16_t base_off;

/* 4-instruction launch packet at ROM[0x0F00]:
 *   LDI R29, #base_off
 *   LDI R30, #FB_PAGE
 *   LDI R31, #table_page
 *   JMP (VEC_BASE + shader_id)
 */
static uint16_t  run_pkt_raw[14];
static uint16_t* run_pkt;
static uint32_t  run_pkt_phys;

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs* args) {
    uint8_t st;
    memcpy(bank_buf + 0x0010, args, sizeof(GpuArgs));

    run_pkt[0] = 8;                                 /* 4 instructions = 8 words */
    run_pkt[1] = 0x0F00;                            /* transient entry at 0x0F00 */
    run_pkt[2] = base_off;                          /* imm16 = base_off in 64 KB page */
    run_pkt[3] = 0x23A0;                            /* LDI R29, #imm16 (J=0,I=1,DST=29) */
    run_pkt[4] = FB_PAGE;                           /* imm16 = back-buffer page */
    run_pkt[5] = 0x23C0;                            /* LDI R30, #imm16 (J=0,I=1,DST=30) */
    run_pkt[6] = table_page;                        /* imm16 = Table Bank page */
    run_pkt[7] = 0x23E0;                            /* LDI R31, #imm16 (J=0,I=1,DST=31) */
    run_pkt[8] = 0x1000 | (VEC_BASE + shader_id);   /* low 16 bits of JMP */
    run_pkt[9] = 0x4000;                            /* high 16 bits of JMP */

    gpu_start(run_pkt_phys);
    st = gpu_wait();
    if (st & 0x7F) {
        printf("GPU shader %u error: %u\n", shader_id, st & 0x7F);
    }
    return st;
}

int main(void) {
    uint8_t crtc_saved[22];
    uint8_t i, st;
    uint32_t p_bank;
    BankHeader* hdr;
    TableDesc*  dir;
    Viewport*   vp;
    uint8_t*    txt;
    uint8_t*    fnt;
    Sprite*     spr;
    FrameDesc*  frm;
    uint8_t*    pix;
    GpuArgs     args;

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

    bank_buf   = (uint8_t*)(((uint16_t)bank_pool + 1) & ~1);
    p_bank     = phys(bank_buf);
    table_page = (uint8_t)(p_bank >> 16);
    base_off   = (uint16_t)(p_bank & 0xFFFF);

    printf("P3DTEST: page=0x%02X base_off=0x%04X\n", table_page, base_off);

    /* 1. Upload compiled p3de firmware packet into GPU ROM */
    gpu_start(phys(pk_p3de));
    st = gpu_wait();
    if (st & 0x7F) {
        printf("ERROR: GPU loader failed with code %u\n", st & 0x7F);
        return 1;
    }
    
    /* Тест 1: рисуем белую полосу без таблиц */
    p3d_call(19, &args);


    run_pkt = (uint16_t*)(((uint16_t)run_pkt_raw + 1) & ~1);
    run_pkt_phys = phys(run_pkt);

    /* 2. Build Table Bank (non-overlapping offsets + base_off!) */
    memset(bank_buf, 0, 2048);

    hdr = (BankHeader*)(bank_buf + 0x0000);
    hdr->signature   = 0x5033;
    hdr->version     = 7;
    hdr->bank_id     = table_page;
    hdr->dir_count   = 5;
    hdr->dir_offset  = base_off + 0x0020;
    hdr->remap_tbl   = 0xFF;
    hdr->blend_tbl   = 0xFF;
    hdr->shaders_tbl = 0xFF;

    dir = (TableDesc*)(bank_buf + 0x0020);
    /* 0: VIEWPORTS at +0x0100 */
    dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1; dir[0].offset = base_off + 0x0100; dir[0].bank = table_page; dir[0].aux = 0xFF;
    /* 1: TEXT ("ALESTE LX" = 9x1) at +0x0200 */
    dir[1].kind = TBL_TEXT; dir[1].flags = 0x01; dir[1].count = 9; dir[1].offset = base_off + 0x0200; dir[1].bank = table_page; dir[1].aux = 2; dir[1].w = 9; dir[1].h = 1;
    /* 2: FONT (64 glyphs * 8B = 512B: +0x0300..+0x04FF) */
    dir[2].kind = TBL_FONT; dir[2].count = 64; dir[2].offset = base_off + 0x0300; dir[2].bank = table_page; dir[2].aux = 0xFF; dir[2].w = 8; dir[2].h = 8; dir[2].p = 0x20;
    /* 3: SPRITES at +0x0500 (no overlap with FONT!) */
    dir[3].kind = TBL_SPRITES; dir[3].count = 1; dir[3].offset = base_off + 0x0500; dir[3].bank = table_page; dir[3].data_bank = table_page; dir[3].aux = 4;
    /* 4: FRAMES at +0x0520 */
    dir[4].kind = TBL_FRAMES; dir[4].count = 2; dir[4].offset = base_off + 0x0520; dir[4].bank = table_page; dir[4].aux = 0xFF;

    vp = (Viewport*)(bank_buf + 0x0100);
    vp->min_x = 0; vp->max_x = 319;
    vp->min_y = 0; vp->max_y = 199;
    vp->flags = 0x01;
    vp->bg_color = 0x01;

    txt = bank_buf + 0x0200;
    txt[0]='A'; txt[1]=0xF0; txt[2]='L'; txt[3]=0xF0; txt[4]='E'; txt[5]=0xF0;
    txt[6]='S'; txt[7]=0xF0; txt[8]='T'; txt[9]=0xF0; txt[10]='E'; txt[11]=0xF0;
    txt[12]=' '; txt[13]=0x00; txt[14]='L'; txt[15]=0xE0; txt[16]='X'; txt[17]=0xE0;

    fnt = bank_buf + 0x0300;
    memcpy(fnt + ('A' - 0x20)*8, "\x18\x3C\x66\x66\x7E\x66\x66\x00", 8);
    memcpy(fnt + ('E' - 0x20)*8, "\x7E\x60\x60\x7C\x60\x60\x7E\x00", 8);
    memcpy(fnt + ('L' - 0x20)*8, "\x60\x60\x60\x60\x60\x60\x7E\x00", 8);
    memcpy(fnt + ('S' - 0x20)*8, "\x3C\x66\x60\x3C\x06\x66\x3C\x00", 8);
    memcpy(fnt + ('T' - 0x20)*8, "\x7E\x18\x18\x18\x18\x18\x18\x00", 8);
    memcpy(fnt + ('X' - 0x20)*8, "\x66\x66\x3C\x18\x3C\x66\x66\x00", 8);

    spr = (Sprite*)(bank_buf + 0x0500);
    spr->x = 160; spr->y = 100; spr->frame = 1; spr->shader = SH_SPRITES;

    frm = (FrameDesc*)(bank_buf + 0x0520);
    frm[1].offset = base_off + 0x0600; frm[1].stride = 8; frm[1].w = 8; frm[1].h = 8; frm[1].ax = 4; frm[1].ay = 4;

    pix = bank_buf + 0x0600;
    memcpy(pix, spr_gfx, 64);

    /* 3. Switch display to 320x200 8bpp at FB_PAGE (0xC5) */
    for (i = 0; i < 22; i++) crtc_saved[i] = crtc_get(i);
    vblank_wait();
    crtc_set(12, 0); crtc_set(13, 0); crtc_set(19, FB_PAGE); crtc_set(6, 25);
    crtc_set(20, 0x07); crtc_set(21, 0x02); crtc_set(18, 0x03);
    pal_set(0, 0x000); pal_set(1, 0x006); pal_set(12, 0xF00); pal_set(14, 0xFF0); pal_set(15, 0xFFF);

    /* 4. Render frame: CLEAR -> TEXT -> SPRITES */
    memset(&args, 0, sizeof(args));
    args.viewport = 0;
    p3d_call(SH_CLEAR, &args);

    args.table = 1;
    p3d_call(SH_TEXT, &args);

    args.table = 3;
    args.count = 1;
    p3d_call(SH_SPRITES, &args);

    getchar();
    vblank_wait();
    for (i = 0; i < 22; i++) crtc_set(i, crtc_saved[i]);
    pal_set(0, 0x000); pal_set(1, 0xFFF);
    return 0;
}
