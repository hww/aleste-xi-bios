/* p3tris.c -- Aleste LX Demo: Filled 3D Polygon Ship (SH_TRIANGLES) + Warp Tunnel (SH_LINES) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_sys.h"

#define MAX_LINES 256
#define MAX_TRIS  32
#define inv_dist  ((uint16_t *)0x8E00)

static const int8_t sin256[256] = {
       0,    3,    6,    9,   12,   16,   19,   22,   25,   28,   31,   34,   37,   40,   43,   46,
      49,   51,   54,   57,   60,   63,   65,   68,   71,   73,   76,   78,   81,   83,   85,   88,
      90,   92,   94,   96,   98,  100,  102,  104,  106,  107,  109,  111,  112,  113,  115,  116,
     117,  118,  120,  121,  122,  122,  123,  124,  125,  125,  126,  126,  126,  127,  127,  127,
     127,  127,  127,  127,  126,  126,  126,  125,  125,  124,  123,  122,  122,  121,  120,  118,
     117,  116,  115,  113,  112,  111,  109,  107,  106,  104,  102,  100,   98,   96,   94,   92,
      90,   88,   85,   83,   81,   78,   76,   73,   71,   68,   65,   63,   60,   57,   54,   51,
      49,   46,   43,   40,   37,   34,   31,   28,   25,   22,   19,   16,   12,    9,    6,    3,
       0,   -3,   -6,   -9,  -12,  -16,  -19,  -22,  -25,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
     -49,  -51,  -54,  -57,  -60,  -63,  -65,  -68,  -71,  -73,  -76,  -78,  -81,  -83,  -85,  -88,
     -90,  -92,  -94,  -96,  -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100,  -98,  -96,  -94,  -92,
     -90,  -88,  -85,  -83,  -81,  -78,  -76,  -73,  -71,  -68,  -65,  -63,  -60,  -57,  -54,  -51,
     -49,  -46,  -43,  -40,  -37,  -34,  -31,  -28,  -25,  -22,  -19,  -16,  -12,   -9,   -6,   -3
};

static const int8_t ship_vx[10] = {  0, -20,  20, -64,  64, -32,  32, -32,  32,  0 };
static const int8_t ship_vy[10] = {  0,  -6,  -6,  -8,  -8,  10,  10, -12, -12, 14 };
static const int8_t ship_vz[10] = { 56,  24,  24, -24, -24, -28, -28, -28, -28,  4 };

static const uint8_t tri_v0[16]  = { 0, 0, 0, 9, 1, 1, 2, 2, 3, 4, 5, 5, 1, 2, 1, 1 };
static const uint8_t tri_v1[16]  = { 2, 9, 1, 6, 9, 5, 6, 4, 5, 8, 8, 6, 3, 8, 7, 8 };
static const uint8_t tri_v2[16]  = { 9, 1, 2, 5, 5, 3, 9, 6, 7, 6, 7, 8, 7, 4, 8, 2 };
static const uint8_t tri_col[16] = { 11, 11, 4, 6, 5, 5, 5, 5, 3, 3, 9, 10, 3, 3, 2, 2 };

#define SHIP_VERTS (sizeof(ship_vx) / sizeof(ship_vx[0]))
#define SHIP_TRIS  (sizeof(tri_v0)  / sizeof(tri_v0[0]))

static int16_t star_x[24], star_y[24], star_z[24];


static int real_main(void) {
    uint8_t tbl_seg = 0xFF, tbl_page = 0, i;
    GpuArgs args;

    if (p3d_sys_init(&tbl_seg, &tbl_page) != 0) return 1;

    for (i = 0; i < 24; i++) {
        star_x[i] = ((int16_t)((i * 73) & 255) - 128) * 2;
        star_y[i] = ((int16_t)((i * 41) & 127) - 64) * 2;
        star_z[i] = 20 + (i * 14);
    }

    display_pal_set(0,  0x000);
    display_pal_set(1,  0x001);
    display_pal_set(2,  0x136);
    display_pal_set(3,  0x259);
    display_pal_set(4,  0x38C);
    display_pal_set(5,  0x5BF);
    display_pal_set(6,  0x9EF);
    display_pal_set(9,  0xE32);
    display_pal_set(10, 0xF82);
    display_pal_set(11, 0xFE5);
    display_pal_set(13, 0x26C);
    display_pal_set(14, 0x3DF);
    display_pal_set(15, 0xFFF);

    p3d_sys_map_win2(tbl_seg);
    {
        BankHeader *hdr = (BankHeader *)MAP_WIN_ADDR;
        TableDesc  *dir = (TableDesc *)(MAP_WIN_ADDR + 0x20);
        Viewport   *vp  = (Viewport  *)(MAP_WIN_ADDR + 0x80);
        uint16_t d;
        memset((uint8_t *)MAP_WIN_ADDR, 0, 0xA0);

        hdr->signature  = 0x5033;
        hdr->version    = 7;
        hdr->bank_id    = tbl_page;
        hdr->dir_count  = 3;
        hdr->dir_offset = 0x20;

        dir[0].kind = 1; dir[0].count = 1;
        dir[0].src_bank = tbl_page; dir[0].src_offset = 0x80;

        dir[1].kind = 10; dir[1].count = MAX_LINES;
        dir[1].src_bank = tbl_page; dir[1].src_offset = 0x0100;

        dir[2].kind = 11; dir[2].count = MAX_TRIS;
        dir[2].src_bank = tbl_page; dir[2].src_offset = 0x0600;

        vp->max_x = 319; vp->max_y = 199; vp->bg_color = 1;

        inv_dist[0] = 0x7FFF;
        for (d = 1; d < 256; d++) inv_dist[d] = (uint16_t)((100UL << 8) / (d << 1));
    }

    {
        uint16_t tick = 0;
        Line2D *lines = (Line2D *)(MAP_WIN_ADDR + 0x0100);
        Tri2D  *tris  = (Tri2D  *)(MAP_WIN_ADDR + 0x0600);
        int16_t px[SHIP_VERTS], py[SHIP_VERTS];

        while (1) {
            uint16_t n_lines = 0, n_tris = 0;
            uint8_t r, k;

            if (kbd_hit()) {
                uint8_t ch = kbd_getc();
                if (ch == KBD_ESC || ch == 'q' || ch == 'Q') break;
            }

            for (r = 0; r < 6; r++) {
                int16_t z = 260 - (int16_t)((r * 44 + (tick * 3)) % 264);
                uint16_t inv = inv_dist[(60 + z) >> 1];
                uint8_t twist = (uint8_t)(tick + r * 14);
                uint8_t col = (z < 50) ? 14 : (z < 110) ? 4 : (z < 180) ? 3 : 2;
                int16_t rx[8], ry[8];
                for (k = 0; k < 8; k++) {
                    uint8_t ang = (uint8_t)(twist + (k << 5));
                    int16_t vx = (int16_t)sin256[(uint8_t)(ang + 64)] * 2;
                    int16_t vy = ((int16_t)sin256[ang] * 3) >> 1;
                    rx[k] = 160 + (int16_t)(((int32_t)vx * inv) >> 8);
                    ry[k] = 100 - (int16_t)(((int32_t)vy * inv) >> 8);
                }
                for (k = 0; k < 8; k++) {
                    uint8_t kn = (k + 1) & 7;
                    lines[n_lines].x0 = rx[k];  lines[n_lines].y0 = ry[k];
                    lines[n_lines].x1 = rx[kn]; lines[n_lines].y1 = ry[kn];
                    lines[n_lines].color = col;
                    n_lines++;
                }
            }

            for (i = 0; i < 24; i++) {
                int16_t z_old = star_z[i];
                int16_t z_new = z_old - 10;
                uint16_t inv0, inv1;
                if (z_new < 12) { star_z[i] = 340; z_old = 340; z_new = 330; }
                else star_z[i] = z_new;
                inv0 = inv_dist[(40 + z_old) >> 1];
                inv1 = inv_dist[(40 + z_new) >> 1];
                lines[n_lines].x0 = 160 + (int16_t)(((int32_t)star_x[i] * inv0) >> 8);
                lines[n_lines].y0 = 100 - (int16_t)(((int32_t)star_y[i] * inv0) >> 8);
                lines[n_lines].x1 = 160 + (int16_t)(((int32_t)star_x[i] * inv1) >> 8);
                lines[n_lines].y1 = 100 - (int16_t)(((int32_t)star_y[i] * inv1) >> 8);
                lines[n_lines].color = (z_new < 120) ? 15 : 13;
                n_lines++;
            }

            {
                uint8_t ay = (uint8_t)(tick * 2);
                uint8_t ax = (uint8_t)(20 + (sin256[(uint8_t)(tick * 2)] >> 3));
                uint8_t az = (uint8_t)(sin256[tick & 255] >> 2);
                int16_t sy = sin256[ay], cy = sin256[(uint8_t)(ay + 64)];
                int16_t sx = sin256[ax], cx = sin256[(uint8_t)(ax + 64)];
                int16_t sz = sin256[az], cz = sin256[(uint8_t)(az + 64)];
                int16_t sway = sin256[tick & 255] >> 2;

                for (i = 0; i < SHIP_VERTS; i++) {
                    int16_t x = ship_vx[i], y = ship_vy[i], z = ship_vz[i];
                    int16_t x1 = (int16_t)((x * cz - y * sz) >> 7);
                    int16_t y1 = (int16_t)((x * sz + y * cz) >> 7);
                    int16_t x2 = (int16_t)((x1 * cy - z * sy) >> 7);
                    int16_t z2 = (int16_t)((x1 * sy + z * cy) >> 7);
                    int16_t y3 = (int16_t)((y1 * cx - z2 * sx) >> 7);
                    int16_t z3 = (int16_t)((y1 * sx + z2 * cx) >> 7);
                    int16_t d_ship = 180 + z3;
                    uint16_t inv = (d_ship > 40) ? inv_dist[d_ship >> 1] : inv_dist[20];
                    px[i] = 160 + (int16_t)(((int32_t)(x2 + sway) * inv) >> 8);
                    py[i] = 100 - (int16_t)(((int32_t)y3 * inv) >> 8);
                }

                for (i = 0; i < SHIP_TRIS; i++) {
                    uint8_t v0 = tri_v0[i], v1 = tri_v1[i], v2 = tri_v2[i];
                    tris[n_tris].x0 = px[v0]; tris[n_tris].y0 = py[v0];
                    tris[n_tris].x1 = px[v1]; tris[n_tris].y1 = py[v1];
                    tris[n_tris].x2 = px[v2]; tris[n_tris].y2 = py[v2];
                    tris[n_tris].color = tri_col[i];
                    n_tris++;
                }

                memset(&args, 0, sizeof(args));
                args.viewport = 0;
                p3d_sys_call(SH_CLEAR, &args, tbl_page);

                memset(&args, 0, sizeof(args));
                args.table = 1; args.viewport = 0; args.first = 0; args.count = n_lines;
                p3d_sys_call(SH_LINES, &args, tbl_page);

                if (n_tris > 0) {
                    memset(&args, 0, sizeof(args));
                    args.table = 2; args.viewport = 0; args.first = 0; args.count = n_tris;
                    p3d_sys_call(SH_TRIANGLES, &args, tbl_page);
                }
            }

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