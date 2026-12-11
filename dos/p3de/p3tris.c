/* p3tris.c -- Aleste LX Demo: Filled 3D Polygon Ship (SH_TRIANGLES) + Warp Tunnel (SH_LINES) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "drivers/kbd.h"
#include "p3d_hw.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"
#include "p3d_abi.h"   /* канонический ABI вместо локальных структур */

#define ARGS_ROM_ADDR 0x0FE0
#define TABLE_PAGE    0xC6
#define FB_PAGE_0     0xC4
#define FB_PAGE_1     0xC5
#define MAX_LINES     256
#define MAX_TRIS      32

#define MAP_WIN_ADDR  0x8000U
#define PORT_S3_WIN2  0xEE
#define TABLE_SEG     ((TABLE_PAGE & 0x3F) << 2)
#define inv_dist      ((uint16_t *)0x8E00)

static uint8_t back_page = FB_PAGE_0;
static uint8_t saved_win2;

static uint8_t app_stack[1024];
static uint16_t saved_sp;

static uint16_t get_sp(void) __naked {
    __asm
        ld hl, 0
        add hl, sp
        ret
    __endasm;
}

static void switch_sp(uint16_t new_sp) __z88dk_fastcall __naked {
    (void)new_sp;
    __asm
        pop de
        ld sp, hl
        push de
        ret
    __endasm;
}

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

/* 10 вершин 3D-истребителя Cobra Mk III */

static const int8_t ship_vx[10] = {  0, -20,  20, -64,  64, -32,  32, -32,  32,  0 };
static const int8_t ship_vy[10] = {  0,  -6,  -6,  -8,  -8,  10,  10, -12, -12, 14 };
static const int8_t ship_vz[10] = { 56,  24,  24, -24, -24, -28, -28, -28, -28,  4 };

/* 16 треугольных граней замкнутого корпуса (проверенный наружный обход против часовой стрелки) */

/* 16 треугольных граней замкнутого корпуса (строгий наружный обход CCW) */
static const uint8_t tri_v0[16]  = {
    0, 0, 0,   /* нос: верх-право, верх-лево, низ */
    9, 1, 1, 2, 2,   /* крыша и верхние плоскости крыльев */
    3, 4, 5, 5,   /* корма: левое крыло, правое крыло, центр (2 тр.) */
    1, 2, 1, 1    /* днище: левое крыло, правое крыло, центр (2 тр.) */
};

static const uint8_t tri_v1[16]  = {
    2, 9, 1,
    6, 9, 5, 6, 4,
    5, 8, 8, 6,
    3, 8, 7, 8
};

static const uint8_t tri_v2[16]  = {
    9, 1, 2,
    5, 5, 3, 9, 6,
    7, 6, 7, 8,
    7, 4, 8, 2
};

static const uint8_t tri_col[16] = {
    11, 11,  4,
     6,  5,  5,  5,  5,
     3,  3,  9, 10,
     3,  3,  2,  2
};
/* 15 вершин: 3 ряда по 5 точек (дают ровно 16 видимых треугольников) */
/*
static const int8_t ship_vx[15] = {
    -32, -16,   0,  16,  32,   // Верхний ряд (0..4)
    -32, -16,   0,  16,  32,   // Средний ряд (5..9) 
    -32, -16,   0,  16,  32    // Нижний ряд (10..14) 
};

static const int8_t ship_vy[15] = {
    -16, -16, -16, -16, -16,
      0,   0,   0,   0,   0,
     16,  16,  16,  16,  16
};

static const int8_t ship_vz[15] = {
      0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,
      0,   0,   0,   0,   0
};
*/
/* 16 видимых треугольников (8 квадратов: 4 сверху, 4 снизу) */
/*
static const uint8_t tri_v0[16]  = {  0, 0,  1, 1,  2, 2,  3, 3,    5, 5,  6, 6,  7, 7,  8, 8 };
static const uint8_t tri_v1[16]  = {  5, 6,  6, 7,  7, 8,  8, 9,   10,11, 11,12, 12,13, 13,14 };
static const uint8_t tri_v2[16]  = {  6, 1,  7, 2,  8, 3,  9, 4,   11, 6, 12, 7, 13, 8, 14, 9 };
static const uint8_t tri_col[16] = {  4,14, 11,15,  4,14, 11,15,   11,15,  4,14, 11,15,  4,14 };
*/

#define SHIP_VERTS (sizeof(ship_vx) / sizeof(ship_vx[0]))
#define SHIP_TRIS  (sizeof(tri_v0)  / sizeof(tri_v0[0]))

static uint8_t pkt_pool[64];
static GpuShaderPacket *call_pkt;
static uint32_t call_pkt_phys;

static uint8_t io_pool[512];
static uint8_t *io_buf;

static int16_t star_x[24], star_y[24], star_z[24];

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs *args) {
    call_pkt->load_words = sizeof(GpuArgs) / 2;
    call_pkt->load_addr  = ARGS_ROM_ADDR;
    call_pkt->entry_addr = shader_id;
    call_pkt->args       = *args;
    call_pkt->args.fb_page    = back_page;
    call_pkt->args.table_page = TABLE_PAGE;
    p3d_gpu_start(call_pkt_phys);
    return p3d_gpu_wait();
}

int real_main(void) {
    uint8_t crtc_saved[22];
    uint8_t i, st;
    GpuArgs args;
    args.fb_fmt = 0;
    args.fb_pitch = 320;
    
    p3d_port_out(PORT_MMIO_PAGE, 0);
    io_buf = (uint8_t *)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 512 > 0x4000) io_buf += 256;

    call_pkt = (GpuShaderPacket *)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);

    printf("1. Loading GPU firmware...\n");
    {
        uint16_t total_words = pk_p3de[0];
        uint16_t rom_addr    = pk_p3de[1];
        uint16_t entry       = pk_p3de[2];
        const uint16_t *code = &pk_p3de[3];
        uint16_t sent = 0;

        while (sent < total_words) {
            uint16_t chunk = total_words - sent;
            uint16_t *pkt = (uint16_t *)io_buf;
            if (chunk > 240) chunk = 240;
            pkt[0] = chunk;
            pkt[1] = rom_addr + (sent >> 1);
            pkt[2] = (sent + chunk >= total_words) ? entry : 0xFFFF;
            memcpy(&pkt[3], code + sent, chunk * 2);
            p3d_gpu_start(p3d_phys(io_buf));
            st = p3d_gpu_wait();
            if (st & 0x7F) goto exit_prog;
            sent += chunk;
        }
    }

    for (i = 0; i < 24; i++) {
        star_x[i] = ((int16_t)((i * 73) & 255) - 128) * 2;
        star_y[i] = ((int16_t)((i * 41) & 127) - 64) * 2;
        star_z[i] = 20 + (i * 14);
    }

    printf("2. Rendering Solid 3D Polygon Ship + Tunnel (ESC/Q to quit)...\n");
    for (i = 0; i < 22; i++) crtc_saved[i] = p3d_crtc_get(i);
    p3d_vblank_wait();
    p3d_crtc_set(12, 0); p3d_crtc_set(13, 0);
    p3d_crtc_set(19, back_page); back_page ^= 0x01;
    p3d_crtc_set(6, 25); p3d_crtc_set(20, 0x07); p3d_crtc_set(21, 0x02); p3d_crtc_set(18, 0x03);

    /* Палитра оттенков для flat-shading корпуса, фонаря и сопел */
    p3d_pal_set(0,  0x000);
    p3d_pal_set(1,  0x001); /* глубокий космос */
    p3d_pal_set(2,  0x136); /* тень (чётко светлее фона) */
    p3d_pal_set(3,  0x259); /* полутень */
    p3d_pal_set(4,  0x38C); /* основной тон корпуса */
    p3d_pal_set(5,  0x5BF); /* освещённая грань */
    p3d_pal_set(6,  0x9EF); /* яркий блик */
    p3d_pal_set(9,  0xE32); /* красный (сопло 1) */
    p3d_pal_set(10, 0xF82); /* оранжевый (сопло 2) */
    p3d_pal_set(11, 0xFE5); /* золотой фонарь кабины */
    p3d_pal_set(13, 0x26C); /* звёзды */
    p3d_pal_set(14, 0x3DF); /* неон */
    p3d_pal_set(15, 0xFFF); /* ярко-белый */

    __asm di __endasm;
    saved_win2 = p3d_port_in(PORT_S3_WIN2);
    p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
    __asm ei __endasm;

    /* Инициализация BankHeader + Directory[3] (VP, LINES, TRIS) в 0x8000 */
    {
        BankHeader *hdr = (BankHeader *)MAP_WIN_ADDR;
        TableDesc  *dir = (TableDesc *)(MAP_WIN_ADDR + 0x20);
        Viewport   *vp  = (Viewport  *)(MAP_WIN_ADDR + 0x80);
        memset((uint8_t *)MAP_WIN_ADDR, 0, 0xA0);

        hdr->signature  = 0x5033;
        hdr->version    = 1;
        hdr->bank_id    = TABLE_PAGE;
        hdr->dir_count  = 3;
        hdr->dir_offset = 0x20;

        dir[0].kind = 1; dir[0].count = 1;
        dir[0].src_bank = TABLE_PAGE; dir[0].src_offset = 0x80;

        dir[1].kind = 10; dir[1].count = MAX_LINES;
        dir[1].src_bank = TABLE_PAGE; dir[1].src_offset = 0x0100;

        dir[2].kind = 11; dir[2].count = MAX_TRIS;
        dir[2].src_bank = TABLE_PAGE; dir[2].src_offset = 0x0600;

        vp->min_x = 0; vp->max_x = 319;
        vp->min_y = 0; vp->max_y = 199;
        vp->cam_x = 0; vp->cam_y = 0;
        vp->cam_fx = 0; vp->cam_fy = 0;
        vp->flags = 0;
        vp->bg_color = 1;

        {
            uint16_t d;
            inv_dist[0] = 0x7FFF;
            for (d = 1; d < 256; d++) inv_dist[d] = (uint16_t)((100UL << 8) / (d << 1));
        }
    }

    
    {
        uint16_t tick = 0;
        Line2D *lines = (Line2D *)(MAP_WIN_ADDR + 0x0100);
        Tri2D  *tris  = (Tri2D  *)(MAP_WIN_ADDR + 0x0600);
        int16_t px[SHIP_VERTS], py[SHIP_VERTS];

        while (1) {
            uint16_t n_lines = 0;
            uint16_t n_tris = 0;
            uint8_t r, k;

            {
                uint8_t quit;
                p3d_port_out(PORT_S3_WIN2, saved_win2);
                quit = (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q));
                p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
                if (quit) break;
            }

            /* 1. Задний план: вращающийся 3D-туннель (6 колец) + звёздные трассеры */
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
                if (z_new < 12) {
                    star_z[i] = 340; z_old = 340; z_new = 330;
                } else {
                    star_z[i] = z_new;
                }
                inv0 = inv_dist[(40 + z_old) >> 1];
                inv1 = inv_dist[(40 + z_new) >> 1];
                lines[n_lines].x0 = 160 + (int16_t)(((int32_t)star_x[i] * inv0) >> 8);
                lines[n_lines].y0 = 100 - (int16_t)(((int32_t)star_y[i] * inv0) >> 8);
                lines[n_lines].x1 = 160 + (int16_t)(((int32_t)star_x[i] * inv1) >> 8);
                lines[n_lines].y1 = 100 - (int16_t)(((int32_t)star_y[i] * inv1) >> 8);
                lines[n_lines].color = (z_new < 120) ? 15 : 13;
                n_lines++;
            }

            /* 2. Проекция 10 вершин объёмного 3D-корабля */
            {
                uint16_t bg_lines = n_lines;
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
                    uint8_t c = tri_col[i];

                    tris[n_tris].x0 = px[v0]; tris[n_tris].y0 = py[v0];
                    tris[n_tris].x1 = px[v1]; tris[n_tris].y1 = py[v1];
                    tris[n_tris].x2 = px[v2]; tris[n_tris].y2 = py[v2];
                    tris[n_tris].color = c;
                    //tris[n_tris].color = (uint8_t)(i + 1);
                    
                    n_tris++;
                    /*
                    if (n_lines + 3 <= MAX_LINES) {
                        lines[n_lines].x0 = px[v0]; lines[n_lines].y0 = py[v0];
                        lines[n_lines].x1 = px[v1]; lines[n_lines].y1 = py[v1];
                        lines[n_lines].color = 14; 
                        lines[n_lines].color = (uint8_t)(i + 1);
                        n_lines++;

                        lines[n_lines].x0 = px[v1]; lines[n_lines].y0 = py[v1];
                        lines[n_lines].x1 = px[v2]; lines[n_lines].y1 = py[v2];
                        lines[n_lines].color = 14; 
                        lines[n_lines].color = (uint8_t)(i + 1);
                        n_lines++;

                        lines[n_lines].x0 = px[v2]; lines[n_lines].y0 = py[v2];
                        lines[n_lines].x1 = px[v0]; lines[n_lines].y1 = py[v0];
                        lines[n_lines].color = 14;
                        lines[n_lines].color = (uint8_t)(i + 1);
                        n_lines++;
                    }
                    */
                }

                /* 3. Очистка -> фон (SH_LINES) -> корпус (SH_TRIANGLES) -> контуры корпуса (SH_LINES) */
                memset(&args, 0, sizeof(args));
                args.viewport = 0;
                p3d_call(SH_CLEAR, &args);

                memset(&args, 0, sizeof(args));
                args.table = 1; args.viewport = 0; args.first = 0; args.count = bg_lines;
                p3d_call(SH_LINES, &args);

                if (n_tris > 0) {
                    memset(&args, 0, sizeof(args));
                    args.table = 2; args.viewport = 0; args.first = 0; args.count = n_tris;
                    p3d_call(SH_TRIANGLES, &args);
                }

                if (n_lines > bg_lines) {
                    memset(&args, 0, sizeof(args));
                    args.table = 1; args.viewport = 0; args.first = bg_lines; args.count = n_lines - bg_lines;
                    p3d_call(SH_LINES, &args);
                }
            }

            p3d_vblank_wait();
            p3d_crtc_set(19, back_page);
            back_page ^= 0x01;
            tick++;
        }
    }

    p3d_port_out(PORT_S3_WIN2, saved_win2);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    p3d_vblank_wait();
    for (i = 0; i < 22; i++) p3d_crtc_set(i, crtc_saved[i]);
    p3d_pal_set(0, 0x000); p3d_pal_set(1, 0xFFF);
    p3d_port_out(PORT_MMIO_PAGE, 0);

exit_prog:
    bdos(0, 0);
    return 0;
}

int main(void) {
    saved_sp = get_sp();
    switch_sp((uint16_t)(app_stack + sizeof(app_stack) - 4));
    real_main();
    switch_sp(saved_sp);
    return 0;
}