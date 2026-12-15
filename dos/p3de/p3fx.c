// === FILE: dos/p3de/p3fx.c (System BIOS ABI) ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_sys.h"

#define PARTICLE_CNT  64
#define SKY_H         100
#define FLOOR_Y0      100
#define FLOOR_H       100

#define DIR_VP        0
#define DIR_LAYERS    1
#define DIR_SKY_BMP   2
#define DIR_SHIFT_TBL 3
#define DIR_FLOOR_TEX 4
#define DIR_FLOOR_TBL 5
#define DIR_PARTICLES 6
#define DIR_COPY_LIST 7

#define OFF_DIR        0x0020U
#define OFF_VP         0x0180U
#define OFF_LAYERS     0x01C0U
#define OFF_SHIFT      0x0220U
#define OFF_PARTICLES  0x0300U
#define OFF_PART_FRAME 0x0480U
#define OFF_PART_PIX   0x0490U
#define OFF_COPY_LIST  0x04A0U
#define OFF_COPY_SRC   0x04B0U
#define OFF_COPY_DST   0x04C0U
#define OFF_FLOOR_TBL  0x0500U
#define OFF_SKY_TEX    0x0800U
#define OFF_FLOOR_TEX  0x1800U

static const int8_t sin128[128] = {
     0,  2,  3,  5,  6,  8,  9, 11, 12, 14, 15, 16, 18, 19, 20, 21,
    23, 24, 25, 26, 27, 27, 28, 29, 30, 30, 31, 31, 31, 32, 32, 32,
    32, 32, 32, 32, 31, 31, 31, 30, 30, 29, 28, 27, 27, 26, 25, 24,
    23, 21, 20, 19, 18, 16, 15, 14, 12, 11,  9,  8,  6,  5,  3,  2,
     0, -2, -3, -5, -6, -8, -9,-11,-12,-14,-15,-16,-18,-19,-20,-21,
   -23,-24,-25,-26,-27,-27,-28,-29,-30,-30,-31,-31,-31,-32,-32,-32,
   -32,-32,-32,-32,-31,-31,-31,-30,-30,-29,-28,-27,-27,-26,-25,-24,
   -23,-21,-20,-19,-18,-16,-15,-14,-12,-11, -9, -8, -6, -5, -3, -2
};

static const uint8_t star4x4[16] = {
    0, 1, 1, 0,
    1, 1, 1, 1,
    1, 1, 1, 1,
    0, 1, 1, 0
};

static uint16_t floor_step[FLOOR_H];
static uint16_t floor_v[FLOOR_H];

static int real_main(void) {
    uint8_t tbl_seg = 0xFF, tbl_page = 0, i;
    GpuArgs args;

    if (p3d_sys_init(&tbl_seg, &tbl_page) != 0) return 1;

    {
        uint16_t y;
        for (y = 0; y < FLOOR_H; y++) {
            uint16_t z = y + 8u;
            floor_step[y] = (uint16_t)(4096u / z);
            floor_v[y]    = (uint16_t)(512u / z);
        }
    }

    p3d_sys_map_win2(tbl_seg);
    {
        BankHeader    *hdr     = (BankHeader    *)(MAP_WIN_ADDR + 0x0000);
        TableDesc     *dir     = (TableDesc     *)(MAP_WIN_ADDR + OFF_DIR);
        Viewport      *vp      = (Viewport      *)(MAP_WIN_ADDR + OFF_VP);
        Layer         *lyr     = (Layer         *)(MAP_WIN_ADDR + OFF_LAYERS);
        FrameDesc     *pfd     = (FrameDesc     *)(MAP_WIN_ADDR + OFF_PART_FRAME);
        uint8_t       *ppx     = (uint8_t       *)(MAP_WIN_ADDR + OFF_PART_PIX);
        CopyBlockDesc *cp      = (CopyBlockDesc *)(MAP_WIN_ADDR + OFF_COPY_LIST);
        uint16_t      *csrc    = (uint16_t      *)(MAP_WIN_ADDR + OFF_COPY_SRC);
        uint16_t      *cdst    = (uint16_t      *)(MAP_WIN_ADDR + OFF_COPY_DST);
        uint8_t       *sky_tex = (uint8_t       *)(MAP_WIN_ADDR + OFF_SKY_TEX);
        uint8_t       *flr_tex = (uint8_t       *)(MAP_WIN_ADDR + OFF_FLOOR_TEX);
        uint16_t x, y;

        memset((uint8_t *)MAP_WIN_ADDR, 0, 0x0800);

        hdr->signature   = 0x5033;
        hdr->version     = 7;
        hdr->bank_id     = tbl_page;
        hdr->dir_count   = 8;
        hdr->dir_offset  = OFF_DIR;
        hdr->remap_tbl   = 0xFF;
        hdr->blend_tbl   = 0xFF;
        hdr->shaders_tbl = 0xFF;

        dir[DIR_VP].kind = 1; dir[DIR_VP].count = 3;
        dir[DIR_VP].src_bank = tbl_page; dir[DIR_VP].src_offset = OFF_VP;

        dir[DIR_LAYERS].kind = 2; dir[DIR_LAYERS].count = 2;
        dir[DIR_LAYERS].src_bank = tbl_page; dir[DIR_LAYERS].src_offset = OFF_LAYERS;

        dir[DIR_SKY_BMP].kind = 6; dir[DIR_SKY_BMP].count = 1;
        dir[DIR_SKY_BMP].src_bank = tbl_page; dir[DIR_SKY_BMP].src_offset = OFF_SKY_TEX;
        dir[DIR_SKY_BMP].w = 64; dir[DIR_SKY_BMP].h = 64;

        dir[DIR_SHIFT_TBL].kind = 7; dir[DIR_SHIFT_TBL].count = SKY_H;
        dir[DIR_SHIFT_TBL].src_bank = tbl_page; dir[DIR_SHIFT_TBL].src_offset = OFF_SHIFT;

        dir[DIR_FLOOR_TEX].kind = 6; dir[DIR_FLOOR_TEX].count = 1;
        dir[DIR_FLOOR_TEX].src_bank = tbl_page; dir[DIR_FLOOR_TEX].src_offset = OFF_FLOOR_TEX;
        dir[DIR_FLOOR_TEX].w = 128; dir[DIR_FLOOR_TEX].h = 64;

        dir[DIR_FLOOR_TBL].kind = 7; dir[DIR_FLOOR_TBL].count = FLOOR_H;
        dir[DIR_FLOOR_TBL].src_bank = tbl_page; dir[DIR_FLOOR_TBL].src_offset = OFF_FLOOR_TBL;

        memcpy(ppx, star4x4, 16);
        pfd->offset = OFF_PART_PIX;
        pfd->stride = 4;
        pfd->w = 4; pfd->h = 4;
        pfd->ax = 2; pfd->ay = 2;

        dir[DIR_PARTICLES].kind = 8; dir[DIR_PARTICLES].count = PARTICLE_CNT;
        dir[DIR_PARTICLES].src_bank   = tbl_page;
        dir[DIR_PARTICLES].src_offset = OFF_PARTICLES;
        dir[DIR_PARTICLES].dst_bank   = tbl_page;
        dir[DIR_PARTICLES].aux        = OFF_PART_FRAME >> 1;

        dir[DIR_COPY_LIST].kind = 9; dir[DIR_COPY_LIST].count = 1;
        dir[DIR_COPY_LIST].src_bank = tbl_page; dir[DIR_COPY_LIST].src_offset = OFF_COPY_LIST;

        vp[0].max_x = 319; vp[0].max_y = SKY_H - 1; vp[0].bg_color = 1;
        vp[1].min_y = FLOOR_Y0; vp[1].max_x = 319; vp[1].max_y = 199; vp[1].bg_color = 2;
        vp[2].max_x = 319; vp[2].max_y = 199; vp[2].bg_color = 0;

        lyr[0].flags     = 0x01 | 0x02 | 0x04 | 0x08;
        lyr[0].shader    = SH_BITMAP;
        lyr[0].vp        = 0;
        lyr[0].map       = DIR_SKY_BMP;
        lyr[0].shift_tbl = DIR_SHIFT_TBL;
        lyr[0].remap     = 0xFF;
        lyr[0].blend     = 0xFF;

        lyr[1].flags     = 0x01 | 0x02;
        lyr[1].shader    = SH_FLOOR;
        lyr[1].vp        = 1;
        lyr[1].map       = DIR_FLOOR_TEX;
        lyr[1].shift_tbl = DIR_FLOOR_TBL;
        lyr[1].remap     = 0xFF;
        lyr[1].blend     = 0xFF;

        for (y = 0; y < 67; y++) { // make bigger
            for (x = 0; x < 64; x++) {
                uint8_t c = ((x >> 3) ^ (y >> 3)) & 1 ? 3 : 4;
                if ((y & 15) == 0 || (x & 15) == 0) c = 14;
                sky_tex[y * 64 + x] = c;
            }
        }
        for (y = 0; y < 67; y++) { // make bigger
            for (x = 0; x < 128; x++) {
                uint8_t chk = ((x >> 3) ^ (y >> 2)) & 1;
                flr_tex[y * 128 + x] = chk ? 11 : 2;
            }
        }


        for (i = 0; i < 8; i++) { csrc[i] = 0xA500u + i; cdst[i] = 0; }
        cp[0].src_bank = tbl_page; cp[0].dst_bank = tbl_page;
        cp[0].src_offset = OFF_COPY_SRC; cp[0].dst_offset = OFF_COPY_DST;
        cp[0].word_count = 8;

        memset(&args, 0, sizeof(args));
        args.table = DIR_COPY_LIST; args.count = 1;
        p3d_sys_call(SH_COPY_LIST, &args, tbl_page);
    }

    display_pal_set(0,  0x000);
    display_pal_set(1,  0x014);
    display_pal_set(2,  0x132);
    display_pal_set(3,  0x25A);
    display_pal_set(4,  0x38D);
    display_pal_set(5,  0xF35);
    display_pal_set(6,  0xF82);
    display_pal_set(7,  0x4F6);
    display_pal_set(11, 0xFD4);
    display_pal_set(14, 0x4EF);
    display_pal_set(15, 0xFFF);

    memset(&args, 0, sizeof(args));
    args.viewport = 2;
    p3d_sys_call(SH_CLEAR, &args, tbl_page);
    display_flip();
    display_wait_vblank(1);
    p3d_sys_call(SH_CLEAR, &args, tbl_page);

    {
        uint16_t tick = 0;
        Layer        *lyr      = (Layer        *)(MAP_WIN_ADDR + OFF_LAYERS);
        int16_t      *shift    = (int16_t      *)(MAP_WIN_ADDR + OFF_SHIFT);
        FloorRowDesc *flr_rows = (FloorRowDesc *)(MAP_WIN_ADDR + OFF_FLOOR_TBL);
        Particle     *parts    = (Particle     *)(MAP_WIN_ADDR + OFF_PARTICLES);
        uint8_t y;

        while (1) {
            if (kbd_hit()) {
                uint8_t ch = kbd_getc();
                if (ch == KBD_ESC || ch == 'q' || ch == 'Q') break;
            }

            lyr[0].scroll_x = (int16_t)(tick >> 1);
            lyr[0].scroll_y = (int16_t)(tick >> 2);
            for (y = 0; y < SKY_H; y++) {
                shift[y] = sin128[((y * 2) + tick) & 127] >> 1;
            }
            {
                uint16_t cam_u = (uint16_t)((64 + sin128[(tick >> 2) & 127]) << 8);
                uint16_t cam_v = (uint16_t)(tick >> 1);
                for (y = 0; y < FLOOR_H; y++) {
                    uint16_t step = floor_step[y];
                    flr_rows[y].u_left = (cam_u - (160u * step)) & 0x7FFFu;
                    flr_rows[y].v_row  = (cam_v + floor_v[y]) & 63u;
                    flr_rows[y].du_dx  = step;
                }
            }
            {
                static const uint8_t pcols[4] = { 5, 6, 7, 15 };
                uint8_t base_ang = (uint8_t)(tick >> 2);
                for (i = 0; i < PARTICLE_CNT; i++) {
                    uint8_t ang = (uint8_t)((i * 2 + base_ang) & 127);
                    parts[i].x   = 160 + (sin128[(ang + 32) & 127] * 3);
                    parts[i].y   = 100 + (sin128[ang] * 2);
                    parts[i].arg = pcols[i & 3];
                }
            }

            memset(&args, 0, sizeof(args));
            args.viewport = 0;
            p3d_sys_call(SH_CLEAR, &args, tbl_page);
            args.viewport = 1;
            p3d_sys_call(SH_CLEAR, &args, tbl_page);

            args.table = DIR_LAYERS; args.viewport = 0; args.first = 0; args.count = 2;
            p3d_sys_call(SH_LAYERS, &args, tbl_page);

            memset(&args, 0, sizeof(args));
            args.table = DIR_PARTICLES; args.viewport = 2; args.first = 0;
            args.count = PARTICLE_CNT; args.param = SH_SPRITES_FLASH;
            p3d_sys_call(SH_PARTICLES, &args, tbl_page);

            display_flip();
            display_wait_vblank(1);
            tick++;
        }
        p3d_sys_unmap_win2();
    }

    p3d_sys_done(tbl_seg);
    return 0;
}

P3D_RUN_MAIN(real_main)
