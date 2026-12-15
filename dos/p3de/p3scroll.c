// === FILE: dos/p3de/p3scroll.c (System BIOS ABI) ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_sys.h"

#define MAP_W         64
#define MAP_H         16
#define TOP_H         96
#define BOT_Y0        104
#define BOT_H         96
#define VIS_COLS      46

#define DIR_VP        0
#define DIR_LAYERS    1
#define DIR_TM_TOP    2
#define DIR_TM_BOT    3
#define DIR_HSHIFT    4
#define DIR_VSHIFT    5

#define OFF_DIR       0x0020U
#define OFF_VP        0x0180U
#define OFF_LAYERS    0x01C0U
#define OFF_HSHIFT    0x0220U
#define OFF_VSHIFT    0x0300U
#define OFF_TILESET   0x0400U
#define OFF_MAP_TOP   0x0800U
#define OFF_MAP_BOT   0x1000U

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


static int real_main(void) {
    uint8_t tbl_seg = 0xFF, tbl_page = 0;
    GpuArgs args;

    if (p3d_sys_init(&tbl_seg, &tbl_page) != 0) return 1;

    p3d_sys_map_win2(tbl_seg);
    {
        BankHeader *hdr  = (BankHeader *)(MAP_WIN_ADDR + 0x0000);
        TableDesc  *dir  = (TableDesc  *)(MAP_WIN_ADDR + OFF_DIR);
        Viewport   *vp   = (Viewport   *)(MAP_WIN_ADDR + OFF_VP);
        Layer      *lyr  = (Layer      *)(MAP_WIN_ADDR + OFF_LAYERS);
        uint8_t    *tset = (uint8_t    *)(MAP_WIN_ADDR + OFF_TILESET);
        uint16_t   *mtop = (uint16_t   *)(MAP_WIN_ADDR + OFF_MAP_TOP);
        uint16_t   *mbot = (uint16_t   *)(MAP_WIN_ADDR + OFF_MAP_BOT);
        uint16_t x, y;

        memset((uint8_t *)MAP_WIN_ADDR, 0, 0x0800);

        hdr->signature   = 0x5033;
        hdr->version     = 7;
        hdr->bank_id     = tbl_page;
        hdr->dir_count   = 6;
        hdr->dir_offset  = OFF_DIR;
        hdr->remap_tbl   = 0xFF;
        hdr->blend_tbl   = 0xFF;
        hdr->shaders_tbl = 0xFF;

        dir[DIR_VP].kind = 1; dir[DIR_VP].count = 3;
        dir[DIR_VP].src_bank = tbl_page; dir[DIR_VP].src_offset = OFF_VP;

        dir[DIR_LAYERS].kind = 2; dir[DIR_LAYERS].count = 2;
        dir[DIR_LAYERS].src_bank = tbl_page; dir[DIR_LAYERS].src_offset = OFF_LAYERS;

        dir[DIR_TM_TOP].kind = 3; dir[DIR_TM_TOP].count = MAP_W * MAP_H;
        dir[DIR_TM_TOP].src_bank = tbl_page; dir[DIR_TM_TOP].src_offset = OFF_MAP_TOP;
        dir[DIR_TM_TOP].dst_bank = tbl_page; dir[DIR_TM_TOP].w = MAP_W; dir[DIR_TM_TOP].h = MAP_H;
        dir[DIR_TM_TOP].param0 = 0x33; dir[DIR_TM_TOP].param1 = 0xFFC0;

        dir[DIR_TM_BOT].kind = 3; dir[DIR_TM_BOT].count = MAP_W * MAP_H;
        dir[DIR_TM_BOT].src_bank = tbl_page; dir[DIR_TM_BOT].src_offset = OFF_MAP_BOT;
        dir[DIR_TM_BOT].dst_bank = tbl_page; dir[DIR_TM_BOT].w = MAP_W; dir[DIR_TM_BOT].h = MAP_H;
        dir[DIR_TM_BOT].param0 = 0x33; dir[DIR_TM_BOT].param1 = 0xFFC0;

        dir[DIR_HSHIFT].kind = 7; dir[DIR_HSHIFT].count = TOP_H;
        dir[DIR_HSHIFT].src_bank = tbl_page; dir[DIR_HSHIFT].src_offset = OFF_HSHIFT;

        dir[DIR_VSHIFT].kind = 7; dir[DIR_VSHIFT].count = VIS_COLS;
        dir[DIR_VSHIFT].src_bank = tbl_page; dir[DIR_VSHIFT].src_offset = OFF_VSHIFT;

        vp[0].max_x = 319; vp[0].max_y = TOP_H - 1; vp[0].bg_color = 1;
        vp[1].min_y = BOT_Y0; vp[1].max_x = 319; vp[1].max_y = 199; vp[1].bg_color = 2;
        vp[2].max_x = 319; vp[2].max_y = 199; vp[2].bg_color = 0;

        lyr[0].flags     = 0x01 | 0x02 | 0x04 | 0x08 | 0x40;
        lyr[0].shader    = SH_TILEMAP_SCROLL;
        lyr[0].vp        = 0;
        lyr[0].map       = DIR_TM_TOP;
        lyr[0].shift_tbl = DIR_HSHIFT;
        lyr[0].remap     = 0xFF;
        lyr[0].blend     = 0xFF;

        lyr[1].flags     = 0x01 | 0x02 | 0x04 | 0x08 | 0x20;
        lyr[1].shader    = SH_TILEMAP_SCROLL;
        lyr[1].vp        = 1;
        lyr[1].map       = DIR_TM_BOT;
        lyr[1].shift_tbl = DIR_VSHIFT;
        lyr[1].remap     = 0xFF;
        lyr[1].blend     = 0xFF;

        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                uint8_t border = (x == 0 || y == 0 || x == 7 || y == 7);
                tset[0x00 + y * 8 + x] = border ? 14 : 3;
                tset[0x40 + y * 8 + x] = border ? 15 : 4;
                tset[0x80 + y * 8 + x] = border ? 11 : 7;
            }
        }
        for (y = 0; y < MAP_H; y++) {
            for (x = 0; x < MAP_W; x++) {
                uint16_t t_top = ((x ^ y) & 1) ? (OFF_TILESET + 0x00) : (OFF_TILESET + 0x40);
                uint16_t t_bot = (y >= 2 && y <= 13)
                               ? (((x ^ y) & 1) ? (OFF_TILESET + 0x80) : (OFF_TILESET + 0x40))
                               : 0;
                mtop[y * MAP_W + x] = t_top;
                mbot[y * MAP_W + x] = t_bot;
            }
        }
    }

    display_pal_set(0,  0x000);
    display_pal_set(1,  0x013);
    display_pal_set(2,  0x121);
    display_pal_set(3,  0x25B);
    display_pal_set(4,  0x137);
    display_pal_set(7,  0x3A4);
    display_pal_set(11, 0xFD4);
    display_pal_set(14, 0x5EF);
    display_pal_set(15, 0xFFF);

    {
        uint16_t tick = 0;
        Layer   *lyr    = (Layer   *)(MAP_WIN_ADDR + OFF_LAYERS);
        int16_t *hshift = (int16_t *)(MAP_WIN_ADDR + OFF_HSHIFT);
        int16_t *vshift = (int16_t *)(MAP_WIN_ADDR + OFF_VSHIFT);
        uint8_t idx;

        memset(&args, 0, sizeof(args));
        args.viewport = 2;
        p3d_sys_call(SH_CLEAR, &args, tbl_page);
        display_wait_vblank(1);
        display_flip();
        display_wait_vblank(1);
        p3d_sys_call(SH_CLEAR, &args, tbl_page);

        while (1) {
            if (kbd_hit()) {
                uint8_t ch = kbd_getc();
                if (ch == KBD_ESC || ch == 'q' || ch == 'Q') break;
            }

            lyr[0].scroll_x = (int16_t)(tick >> 1);
            lyr[0].scroll_y = (int16_t)(tick >> 2);
            for (idx = 0; idx < TOP_H; idx++) {
                hshift[idx] = sin128[((idx * 3) + tick) & 127] >> 1;
            }
            {
                int16_t sx = (int16_t)(tick >> 1);
                uint8_t base_col = (uint8_t)(sx >> 3);
                lyr[1].scroll_x = sx;
                lyr[1].scroll_y = 0;
                for (idx = 0; idx < VIS_COLS; idx++) {
                    vshift[idx] = sin128[(((idx + base_col) * 4) + tick) & 127] >> 1;
                }
            }

            memset(&args, 0, sizeof(args));
            args.viewport = 0;
            p3d_sys_call(SH_CLEAR, &args, tbl_page);
            args.viewport = 1;
            p3d_sys_call(SH_CLEAR, &args, tbl_page);

            args.table = DIR_LAYERS; args.viewport = 0; args.first = 0; args.count = 2;
            p3d_sys_call(SH_LAYERS, &args, tbl_page);

            display_flip();
            display_wait_vblank(1);
            tick++;
        }
    }

    p3d_sys_unmap_win2();
    p3d_sys_done(tbl_seg);
    return 0;
}

P3D_RUN_MAIN(real_main)