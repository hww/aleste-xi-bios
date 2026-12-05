/* p3dtest.c — Integration test for LX-GPU P3D Engine (Revision 7 Standard)
 * Vector table at 0x0000..0x001F, Bootloader at 0x0FE0..0x0FFF.
 * Renders: SH_CLEAR -> SH_TEXT ("ALESTE LX") -> SH_SPRITES (8x8 icon).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../demo/hw.h"
#include "build/pk_p3de.h"

#define VEC_BASE     0x0020
#define TABLE_BANK   0xFD
#define FB_PAGE      0xC5

#define SH_CLEAR     1
#define SH_COPY      2
#define SH_BLEND_LUT 3
#define SH_LAYERS    4
#define SH_SPRITES   5
#define SH_TEXT      6
#define SH_PARTICLES 7

#define TBL_VIEWPORTS 1
#define TBL_LAYERS    2
#define TBL_SPRITES   3
#define TBL_FRAMES    4
#define TBL_TILEMAP   5
#define TBL_BITMAP    6
#define TBL_SHIFTS    7
#define TBL_TEXT      8
#define TBL_FONT      9

#pragma pack(push, 1)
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
#pragma pack(pop)

static uint8_t  bank_buf_raw[2050];
static uint8_t* bank_buf;

static uint16_t run_pkt_raw[4];
static uint16_t* run_pkt;
static uint32_t  run_pkt_phys;

static uint16_t boot_copy_pk[26];

static void gpu_copy_words(uint8_t src_page, uint16_t src_word,
                           uint8_t dst_page, uint16_t dst_word, uint16_t words) {
    uint16_t* p = (uint16_t*)(((uint16_t)boot_copy_pk + 1) & ~1);
    uint16_t n = 0;
    p[n++] = 0;
    p[n++] = 0x0F00;

    p[n++] = src_page; p[n++] = 0x2000;
    p[n++] = 0x0004;   p[n++] = 0x6540;
    p[n++] = 0x0000;   p[n++] = 0x0780;
    p[n++] = 0x0000;   p[n++] = 0x6680;

    p[n++] = dst_page; p[n++] = 0x2000;
    p[n++] = 0x0000;   p[n++] = 0x07C0;
    p[n++] = 0x0000;   p[n++] = 0x6700;

    p[n++] = 0x0001;   p[n++] = 0x6540;
    p[n++] = 0x0001;   p[n++] = 0x6600;
    p[n++] = 0x0001;   p[n++] = 0x6640;

    p[n++] = 0x0000;   p[n++] = 0x6540;
    p[n++] = src_word; p[n++] = 0x2000;
    p[n++] = 0x0000;   p[n++] = 0x0600;
    p[n++] = dst_word; p[n++] = 0x2000;
    p[n++] = 0x0000;   p[n++] = 0x0640;

    p[n++] = words;    p[n++] = 0x2020;
    p[n++] = 0x0F10;   p[n++] = 0x2040;
    p[n++] = 0x0080;   p[n++] = 0x04A0;
    p[n++] = 0x0040;   p[n++] = 0x0480;

    p[n++] = 0x0B00;   p[n++] = 0x0000;
    p[n++] = 0x0000;   p[n++] = 0x85C0;
    p[n++] = 0x0000;   p[n++] = 0x4006;
    p[n++] = 0x0002;   p[n++] = 0x4006;
    p[n++] = 0x0000;   p[n++] = 0x4004;

    p[0] = n - 2;
    gpu_start(phys(p));
    gpu_wait();
}

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs* args) {
    uint32_t ap = phys(args);
    gpu_copy_words((uint8_t)(ap >> 16), (uint16_t)(ap & 0xFFFF) >> 1, TABLE_BANK, 8, 8);

    run_pkt[0] = 0;
    run_pkt[1] = VEC_BASE + shader_id;
    gpu_start(run_pkt_phys);
    return gpu_wait();
}

int main(void) {
    uint8_t crtc_saved[22];
    uint8_t i, st;
    BankHeader* hdr;
    TableDesc*  dir;
    Viewport*   vp;
    uint8_t*    txt;
    uint8_t*    fnt;
    Sprite*     spr;
    FrameDesc*  frm;
    uint8_t*    pix;
    GpuArgs     args;
    uint32_t    bp;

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

    printf("P3DTEST: Uploading LX-GPU P3D Rev 7 firmware...\n");

    gpu_start(phys(pk_p3de));
    st = gpu_wait();
    if (st & 0x7F) {
        printf("ERROR: GPU loader failed with code %u\n", st & 0x7F);
        return 1;
    }

    bank_buf = (uint8_t*)(((uint16_t)bank_buf_raw + 1) & ~1);
    memset(bank_buf, 0, 2048);

    run_pkt = (uint16_t*)(((uint16_t)run_pkt_raw + 1) & ~1);
    run_pkt_phys = phys(run_pkt);

    hdr = (BankHeader*)(bank_buf + 0x0000);
    hdr->signature   = 0x5033;
    hdr->version     = 7;
    hdr->bank_id     = TABLE_BANK;
    hdr->dir_count   = 5;
    hdr->dir_offset  = 0x0020;
    hdr->remap_tbl   = 0xFF;
    hdr->blend_tbl   = 0xFF;
    hdr->shaders_tbl = 0xFF;

    dir = (TableDesc*)(bank_buf + 0x0020);
    dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1; dir[0].offset = 0x0100; dir[0].bank = TABLE_BANK; dir[0].aux = 0xFF;
    dir[1].kind = TBL_TEXT; dir[1].flags = 0x01; dir[1].count = 9; dir[1].offset = 0x0200; dir[1].bank = TABLE_BANK; dir[1].aux = 2; dir[1].w = 9; dir[1].h = 1;
    dir[2].kind = TBL_FONT; dir[2].count = 64; dir[2].offset = 0x0300; dir[2].bank = TABLE_BANK; dir[2].aux = 0xFF; dir[2].w = 8; dir[2].h = 8; dir[2].p = 0x20;
    dir[3].kind = TBL_SPRITES; dir[3].count = 1; dir[3].offset = 0x0400; dir[3].bank = TABLE_BANK; dir[3].data_bank = TABLE_BANK; dir[3].aux = 4;
    dir[4].kind = TBL_FRAMES; dir[4].count = 2; dir[4].offset = 0x0420; dir[4].bank = TABLE_BANK; dir[4].aux = 0xFF;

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

    spr = (Sprite*)(bank_buf + 0x0400);
    spr->x = 160; spr->y = 100; spr->frame = 1; spr->shader = SH_SPRITES;

    frm = (FrameDesc*)(bank_buf + 0x0420);
    frm[1].offset = 0x0500; frm[1].stride = 8; frm[1].w = 8; frm[1].h = 8; frm[1].ax = 4; frm[1].ay = 4;

    pix = bank_buf + 0x0500;
    memcpy(pix, spr_gfx, 64);

    bp = phys(bank_buf);
    gpu_copy_words((uint8_t)(bp >> 16), (uint16_t)(bp & 0xFFFF) >> 1, TABLE_BANK, 0, 1024);

    for (i = 0; i < 22; i++) crtc_saved[i] = crtc_get(i);
    vblank_wait();
    crtc_set(12, 0); crtc_set(13, 0); crtc_set(19, FB_PAGE); crtc_set(6, 25);
    crtc_set(20, 0x07); crtc_set(21, 0x02); crtc_set(18, 0x03);
    pal_set(0, 0x000); pal_set(1, 0x006); pal_set(12, 0xF00); pal_set(14, 0xFF0); pal_set(15, 0xFFF);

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
