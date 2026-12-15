/* p3lines.c -- Aleste LX Demo: 134+ 3D Wireframe Lines (System BIOS ABI) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_sys.h"

#define MAX_LINES 160
#define inv_dist  ((uint16_t *)0x8E00)

static const int8_t sin256[256] = {
    0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46,
    49, 51, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88,
    90, 92, 94, 96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
    117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
    127, 127, 127, 127, 126, 126, 126, 125, 125, 124, 123, 122, 122, 121, 120, 118,
    117, 116, 115, 113, 112, 111, 109, 107, 106, 104, 102, 100, 98, 96, 94, 92,
    90, 88, 85, 83, 81, 78, 76, 73, 71, 68, 65, 63, 60, 57, 54, 51,
    49, 46, 43, 40, 37, 34, 31, 28, 25, 22, 19, 16, 12, 9, 6, 3,
    0, -3, -6, -9, -12, -16, -19, -22, -25, -28, -31, -34, -37, -40, -43, -46,
    -49, -51, -54, -57, -60, -63, -65, -68, -71, -73, -76, -78, -81, -83, -85, -88,
    -90, -92, -94, -96, -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100, -98, -96, -94, -92,
    -90, -88, -85, -83, -81, -78, -76, -73, -71, -68, -65, -63, -60, -57, -54, -51,
    -49, -46, -43, -40, -37, -34, -31, -28, -25, -22, -19, -16, -12, -9, -6, -3
};

static const int8_t ship_verts[10][3] = {
    {0, 0, 56}, {-20, -6, 24}, {20, -6, 24}, {-64, -8, -24}, {64, -8, -24},
    {-32, 10, -28}, {32, 10, -28}, {-32, -12, -28}, {32, -12, -28}, {0, 14, 4}
};

static const uint8_t ship_edges[18][3] = {
    {0, 1, 14}, {0, 2, 14}, {1, 2, 15}, {1, 3, 14}, {2, 4, 14}, {3, 5, 11},
    {4, 6, 11}, {5, 6, 15}, {3, 7, 13}, {4, 8, 13}, {7, 8, 13}, {5, 7, 9},
    {6, 8, 9}, {0, 9, 15}, {1, 9, 14}, {2, 9, 14}, {5, 9, 11}, {6, 9, 11}
};

static int16_t star_x[32], star_y[32], star_z[32];

static uint8_t app_stack[512];
static uint16_t saved_sp;

static uint16_t swap_sp(uint16_t new_sp) __z88dk_fastcall __naked {
    (void)new_sp;
    __asm
        pop de
        ld iy, 0
        add iy, sp
        ld sp, hl
        push de
        push iy
        pop hl
        ret
    __endasm;
}

static void render_ship(Line2D *lines, uint16_t *n_lines,
                        int16_t cx_pos, int16_t cy_pos, int16_t cz_pos,
                        uint8_t ay, uint8_t ax, uint8_t az, uint8_t scale_shift) {
    int16_t px[10], py[10];
    int16_t sy = sin256[ay], cy = sin256[(uint8_t)(ay + 64)];
    int16_t sx = sin256[ax], cx = sin256[(uint8_t)(ax + 64)];
    int16_t sz = sin256[az], cz = sin256[(uint8_t)(az + 64)];
    uint8_t i;

    for (i = 0; i < 10; i++) {
        int16_t x = ship_verts[i][0] >> scale_shift;
        int16_t y = ship_verts[i][1] >> scale_shift;
        int16_t z = ship_verts[i][2] >> scale_shift;
        int16_t x1 = (int16_t)((x * cz - y * sz) >> 7);
        int16_t y1 = (int16_t)((x * sz + y * cz) >> 7);
        int16_t x2 = (int16_t)((x1 * cy - z * sy) >> 7);
        int16_t z2 = (int16_t)((x1 * sy + z * cy) >> 7);
        int16_t y3 = (int16_t)((y1 * cx - z2 * sx) >> 7);
        int16_t z3 = (int16_t)((y1 * sx + z2 * cx) >> 7);
        int16_t dist = 180 + cz_pos + z3;
        if (dist < 40) dist = 40;
        px[i] = 160 + (int16_t)(((int32_t)(x2 + cx_pos) * inv_dist[dist >> 1]) >> 8);
        py[i] = 100 - (int16_t)(((int32_t)(y3 + cy_pos) * inv_dist[dist >> 1]) >> 8);
    }

    for (i = 0; i < 18; i++) {
        uint8_t v0 = ship_edges[i][0], v1 = ship_edges[i][1];
        uint16_t idx = *n_lines;
        lines[idx].x0 = px[v0]; lines[idx].y0 = py[v0];
        lines[idx].x1 = px[v1]; lines[idx].y1 = py[v1];
        lines[idx].color = ship_edges[i][2];
        (*n_lines)++;
    }
}

static int real_main(void) {
    uint8_t tbl_seg = 0xFF, tbl_page = 0, i;
    GpuArgs args;

    if (p3d_sys_init(&tbl_seg, &tbl_page) != 0) return 1;

    for (i = 0; i < 32; i++) {
        star_x[i] = ((int16_t)((i * 73) & 255) - 128) * 2;
        star_y[i] = ((int16_t)((i * 41) & 127) - 64) * 2;
        star_z[i] = 20 + (i * 11);
    }

    display_pal_set(0, 0x000);
    display_pal_set(1, 0x001);
    display_pal_set(2, 0x014);
    display_pal_set(3, 0x137);
    display_pal_set(9, 0xE32);
    display_pal_set(11, 0xFE5);
    display_pal_set(13, 0x26C);
    display_pal_set(14, 0x3DF);
    display_pal_set(15, 0xFFF);

    p3d_sys_map_win2(tbl_seg);
    {
        BankHeader *hdr = (BankHeader *)MAP_WIN_ADDR;
        TableDesc  *dir = (TableDesc *)(MAP_WIN_ADDR + 0x20);
        Viewport   *vp  = (Viewport  *)(MAP_WIN_ADDR + 0x60);
        uint16_t d;
        memset((uint8_t *)MAP_WIN_ADDR, 0, 0x80);

        hdr->signature = 0x5033;
        hdr->version = 7;
        hdr->bank_id = tbl_page;
        hdr->dir_count = 2;
        hdr->dir_offset = 0x20;

        dir[0].kind = 1; dir[0].count = 1;
        dir[0].src_bank = tbl_page; dir[0].src_offset = 0x60;

        dir[1].kind = 10; dir[1].count = MAX_LINES;
        dir[1].src_bank = tbl_page; dir[1].src_offset = 0x80;

        vp->max_x = 319; vp->max_y = 199; vp->bg_color = 1;

        inv_dist[0] = 0x7FFF;
        for (d = 1; d < 256; d++) inv_dist[d] = (uint16_t)((120UL << 8) / (d << 1));
    }

    {
        uint16_t tick = 0;
        Line2D *lines = (Line2D *)(MAP_WIN_ADDR + 0x80);

        while (1) {
            if (kbd_hit()) {
                uint8_t ch = kbd_getc();
                if (ch == KBD_ESC || ch == 'q' || ch == 'Q') break;
            }

            uint16_t n_lines = 0;
            uint8_t r, k;

            for (r = 0; r < 6; r++) {
                int16_t z = 260 - (int16_t)((r * 44 + (tick * 3)) % 264);
                int16_t dist = 60 + z;
                uint8_t twist = (uint8_t)(tick + r * 14);
                uint8_t col = (z < 50) ? 15 : (z < 110) ? 14 : (z < 180) ? 3 : 2;
                int16_t rx[8], ry[8];
                for (k = 0; k < 8; k++) {
                    uint8_t ang = (uint8_t)(twist + k * 32);
                    int16_t vx = (int16_t)sin256[(uint8_t)(ang + 64)] * 2;
                    int16_t vy = ((int16_t)sin256[ang] * 3) >> 1;
                    rx[k] = 160 + (int16_t)(((int32_t)vx * inv_dist[dist >> 1]) >> 8);
                    ry[k] = 100 - (int16_t)(((int32_t)vy * inv_dist[dist >> 1]) >> 8);
                }
                for (k = 0; k < 8; k++) {
                    uint8_t kn = (k + 1) & 7;
                    lines[n_lines].x0 = rx[k];  lines[n_lines].y0 = ry[k];
                    lines[n_lines].x1 = rx[kn]; lines[n_lines].y1 = ry[kn];
                    lines[n_lines].color = col;
                    n_lines++;
                }
            }

            for (i = 0; i < 32; i++) {
                int16_t z_old = star_z[i];
                int16_t z_new = z_old - 10;
                int16_t d0, d1;
                if (z_new < 12) { star_z[i] = 340; z_old = 340; z_new = 330; }
                else star_z[i] = z_new;
                d0 = 40 + z_old; d1 = 40 + z_new;
                lines[n_lines].x0 = 160 + (int16_t)(((int32_t)star_x[i] * inv_dist[d0 >> 1]) >> 8);
                lines[n_lines].y0 = 100 - (int16_t)(((int32_t)star_y[i] * inv_dist[d0 >> 1]) >> 8);
                lines[n_lines].x1 = 160 + (int16_t)(((int32_t)star_x[i] * inv_dist[d1 >> 1]) >> 8);
                lines[n_lines].y1 = 100 - (int16_t)(((int32_t)star_y[i] * inv_dist[d1 >> 1]) >> 8);
                lines[n_lines].color = (z_new < 120) ? 15 : 13;
                n_lines++;
            }

            {
                uint8_t roll = (uint8_t)(sin256[tick & 255] >> 2);
                uint8_t pitch = (uint8_t)(16 + (sin256[(uint8_t)(tick * 2)] >> 3));
                int16_t sway = sin256[tick & 255] >> 2;
                render_ship(lines, &n_lines, sway, -6, 10, (uint8_t)(tick * 2), pitch, roll, 0);
                render_ship(lines, &n_lines, sway - 85, 22, 65, (uint8_t)(tick * 2 + 16), pitch, (uint8_t)(roll + 12), 1);
                render_ship(lines, &n_lines, sway + 85, 22, 65, (uint8_t)(tick * 2 - 16), pitch, (uint8_t)(roll - 12), 1);
            }

            for (i = 0; i < (uint8_t)n_lines; i++) {
                if (lines[i].x0 < 0) lines[i].x0 = 0; else if (lines[i].x0 > 319) lines[i].x0 = 319;
                if (lines[i].x1 < 0) lines[i].x1 = 0; else if (lines[i].x1 > 319) lines[i].x1 = 319;
                if (lines[i].y0 < 0) lines[i].y0 = 0; else if (lines[i].y0 > 199) lines[i].y0 = 199;
                if (lines[i].y1 < 0) lines[i].y1 = 0; else if (lines[i].y1 > 199) lines[i].y1 = 199;
            }

            memset(&args, 0, sizeof(args));
            args.viewport = 0;
            p3d_sys_call(SH_CLEAR, &args, tbl_page);

            memset(&args, 0, sizeof(args));
            args.table = 1; args.viewport = 0; args.first = 0; args.count = n_lines;
            p3d_sys_call(SH_LINES, &args, tbl_page);

            display_flip();
            display_wait_vblank(1);
            tick++;
        }
    }

    p3d_sys_unmap_win2();
    p3d_sys_done(tbl_seg);
    return 0;
}

int main(void) {
    int rc;
    saved_sp = swap_sp((uint16_t)(app_stack + sizeof(app_stack)));
    rc = real_main();
    swap_sp(saved_sp);
    return rc;
}