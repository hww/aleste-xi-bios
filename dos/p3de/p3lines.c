/* p3lines.c -- Aleste LX Demo: 134+ 3D Wireframe Lines (Squadron + Warp Tunnel + Starfield) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "drivers/kbd.h"
#include "p3d_hw.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"
#include "p3d_time.h"

#define ARGS_ROM_ADDR 0x0FE0
#define TABLE_PAGE 0xC6
#define FB_PAGE_0 0xC4
#define FB_PAGE_1 0xC5
#define MAX_LINES 160

#define MAP_WIN_ADDR 0x8000U
#define PORT_S3_WIN2 0xEE
#define TABLE_SEG ((TABLE_PAGE & 0x3F) << 2)

static uint8_t back_page = FB_PAGE_0;
static uint8_t saved_win2;

static uint8_t app_stack[1024];
static uint16_t saved_sp;

static uint16_t get_sp(void) __naked
{
    __asm 
    ld hl, 0 
    add hl, sp 
    ret 
    __endasm;
}

static void switch_sp(uint16_t new_sp) __z88dk_fastcall __naked
{
    (void)new_sp;
    __asm 
    pop de
    ld sp, hl
    push de
    ret
    __endasm;
}

typedef struct
{
    uint16_t signature;
    uint8_t version;
    uint8_t bank_id;
    uint8_t dir_count;
    uint8_t flags;
    uint16_t dir_offset;
    uint8_t remap_tbl;
    uint8_t blend_tbl;
    uint8_t shaders_tbl;
    uint8_t _r[5];
} BankHeader;

typedef struct
{
    uint8_t table;
    uint8_t viewport;
    uint16_t first;
    uint16_t count;
    uint16_t param;
    uint8_t flags;
    uint8_t fb_page;
    uint16_t table_page;
    uint16_t _r[2];
} GpuArgs;

typedef struct
{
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

typedef struct
{
    int16_t min_x, max_x, min_y, max_y;
    int16_t cam_x, cam_y;
    uint16_t cam_f;
    uint8_t flags;
    uint8_t bg_color;
} Viewport;

typedef struct
{
    int16_t x0, y0;
    int16_t x1, y1;
    uint16_t color;
    uint16_t _pad;
} Line2D;

typedef struct
{
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    GpuArgs args;
} GpuShaderPacket;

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
    -49, -46, -43, -40, -37, -34, -31, -28, -25, -22, -19, -16, -12, -9, -6, -3};

static const int8_t ship_verts[10][3] = {
    {0, 0, 56},
    {-20, -6, 24},
    {20, -6, 24},
    {-64, -8, -24},
    {64, -8, -24},
    {-32, 10, -28},
    {32, 10, -28},
    {-32, -12, -28},
    {32, -12, -28},
    {0, 14, 4}};

static const uint8_t ship_edges[18][3] = {
    {0, 1, 14}, {0, 2, 14}, {1, 2, 15}, {1, 3, 14}, {2, 4, 14}, {3, 5, 11}, {4, 6, 11}, {5, 6, 15}, {3, 7, 13}, {4, 8, 13}, {7, 8, 13}, {5, 7, 9}, {6, 8, 9}, {0, 9, 15}, {1, 9, 14}, {2, 9, 14}, {5, 9, 11}, {6, 9, 11}};

static uint8_t pkt_pool[64];
static GpuShaderPacket *call_pkt;
static uint32_t call_pkt_phys;

static uint8_t io_pool[512];
static uint8_t *io_buf;

static int16_t star_x[32], star_y[32], star_z[32];
#define inv_dist ((uint16_t *)0x8E00)

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs *args)
{
    uint8_t st;
    call_pkt->load_words = sizeof(GpuArgs) / 2;
    call_pkt->load_addr = ARGS_ROM_ADDR;
    call_pkt->entry_addr = shader_id;
    call_pkt->args = *args;
    call_pkt->args.fb_page = back_page;
    call_pkt->args.table_page = TABLE_PAGE;

    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    return st;
}

static void render_ship(Line2D *lines, uint16_t *n_lines,
                        int16_t cx_pos, int16_t cy_pos, int16_t cz_pos,
                        uint8_t ay, uint8_t ax, uint8_t az, uint8_t scale_shift)
{
    int16_t px[10], py[10];
    int16_t sy = sin256[ay], cy = sin256[(uint8_t)(ay + 64)];
    int16_t sx = sin256[ax], cx = sin256[(uint8_t)(ax + 64)];
    int16_t sz = sin256[az], cz = sin256[(uint8_t)(az + 64)];
    uint8_t i;

    for (i = 0; i < 10; i++)
    {
        int16_t x = ship_verts[i][0] >> scale_shift;
        int16_t y = ship_verts[i][1] >> scale_shift;
        int16_t z = ship_verts[i][2] >> scale_shift;

        /* Roll (Z) */
        int16_t x1 = (int16_t)((x * cz - y * sz) >> 7);
        int16_t y1 = (int16_t)((x * sz + y * cz) >> 7);
        /* Yaw (Y) */
        int16_t x2 = (int16_t)((x1 * cy - z * sy) >> 7);
        int16_t z2 = (int16_t)((x1 * sy + z * cy) >> 7);
        /* Pitch (X) */
        int16_t y3 = (int16_t)((y1 * cx - z2 * sx) >> 7);
        int16_t z3 = (int16_t)((y1 * sx + z2 * cx) >> 7);

        int16_t dist = 180 + cz_pos + z3;
        if (dist < 40)
            dist = 40;
        px[i] = 160 + (int16_t)(((int32_t)(x2 + cx_pos) * inv_dist[dist >> 1]) >> 8);
        py[i] = 100 - (int16_t)(((int32_t)(y3 + cy_pos) * inv_dist[dist >> 1]) >> 8);
    }

    for (i = 0; i < 18; i++)
    {
        uint8_t v0 = ship_edges[i][0];
        uint8_t v1 = ship_edges[i][1];
        uint16_t idx = *n_lines;
        lines[idx].x0 = px[v0];
        lines[idx].y0 = py[v0];
        lines[idx].x1 = px[v1];
        lines[idx].y1 = py[v1];
        lines[idx].color = ship_edges[i][2];
        (*n_lines)++;
    }
}

int real_main(void)
{
    uint8_t crtc_saved[22];
    uint8_t i, st;
    GpuArgs args;

    p3d_port_out(PORT_MMIO_PAGE, 0);
    io_buf = (uint8_t *)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 512 > 0x4000)
        io_buf += 256;

    call_pkt = (GpuShaderPacket *)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);

    printf("1. Loading GPU firmware...\n");
    {
        uint16_t total_words = pk_p3de[0];
        uint16_t rom_addr = pk_p3de[1];
        uint16_t entry = pk_p3de[2];
        const uint16_t *code = &pk_p3de[3];
        uint16_t sent = 0;

        while (sent < total_words)
        {
            uint16_t chunk = total_words - sent;
            uint16_t *pkt = (uint16_t *)io_buf;
            if (chunk > 240)
                chunk = 240;
            pkt[0] = chunk;
            pkt[1] = rom_addr + (sent >> 1);
            pkt[2] = (sent + chunk >= total_words) ? entry : 0xFFFF;
            memcpy(&pkt[3], code + sent, chunk * 2);
            p3d_gpu_start(p3d_phys(io_buf));
            st = p3d_gpu_wait();
            if (st & 0x7F)
                goto exit_prog;
            sent += chunk;
        }
    }

    for (i = 0; i < 32; i++)
    {
        star_x[i] = ((int16_t)((i * 73) & 255) - 128) * 2;
        star_y[i] = ((int16_t)((i * 41) & 127) - 64) * 2;
        star_z[i] = 20 + (i * 11);
    }

    printf("2. Rendering 134-line 3D Warp Squadron (ESC/Q to quit)...\n");
    for (i = 0; i < 22; i++)
        crtc_saved[i] = p3d_crtc_get(i);
    p3d_vblank_wait();
    p3d_crtc_set(12, 0);
    p3d_crtc_set(13, 0);
    p3d_crtc_set(19, back_page);
    back_page ^= 0x01;
    p3d_crtc_set(6, 25);
    p3d_crtc_set(20, 0x07);
    p3d_crtc_set(21, 0x02);
    p3d_crtc_set(18, 0x03);

    p3d_pal_set(0, 0x000);
    p3d_pal_set(1, 0x001);  /* глубокий космос */
    p3d_pal_set(2, 0x014);  /* дальнее кольцо */
    p3d_pal_set(3, 0x137);  /* среднее кольцо */
    p3d_pal_set(9, 0xE32);  /* красный */
    p3d_pal_set(11, 0xFE5); /* жёлтый */
    p3d_pal_set(13, 0x26C); /* синий */
    p3d_pal_set(14, 0x3DF); /* бирюзовый неон */
    p3d_pal_set(15, 0xFFF); /* ярко-белый */

    __asm di __endasm;
    saved_win2 = p3d_port_in(PORT_S3_WIN2);
    p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
    __asm ei __endasm;

    /* Инициализация BankHeader + Directory + Viewport напрямую в 0x8000 */
    {
        BankHeader *hdr = (BankHeader *)MAP_WIN_ADDR;
        TableDesc *dir = (TableDesc *)(MAP_WIN_ADDR + 0x20);
        Viewport *vp = (Viewport *)(MAP_WIN_ADDR + 0x60);
        memset((uint8_t *)MAP_WIN_ADDR, 0, 0x80);

        hdr->signature = 0x5033;
        hdr->version = 1;
        hdr->bank_id = TABLE_PAGE;
        hdr->dir_count = 2;
        hdr->dir_offset = 0x20;

        dir[0].kind = 1;
        dir[0].count = 1;
        dir[0].src_bank = TABLE_PAGE;
        dir[0].src_offset = 0x60;

        dir[1].kind = 10;
        dir[1].count = MAX_LINES;
        dir[1].src_bank = TABLE_PAGE;
        dir[1].src_offset = 0x80;

        vp->min_x = 0;
        vp->max_x = 319;
        vp->min_y = 0;
        vp->max_y = 199;
        vp->bg_color = 1;
        {
            uint16_t d;
            inv_dist[0] = 0x7FFF;
            for (d = 1; d < 256; d++)
                inv_dist[d] = (uint16_t)((120UL << 8) / (d << 1));
        }
    }

    {
        uint16_t tick = 0;
        Line2D *lines = (Line2D *)(MAP_WIN_ADDR + 0x80);

        while (1) {
            uint16_t n_lines = 0;
            uint8_t r, k, quit;

            __asm di __endasm;
            p3d_port_out(PORT_S3_WIN2, saved_win2);
            quit = (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q));
            p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
            __asm ei __endasm;

            if (quit) break;

            /* 1. Вращающийся 3D гипертуннель (6 восьмиугольных колец = 48 линий) */
            for (r = 0; r < 6; r++)
            {
                int16_t z = 260 - (int16_t)((r * 44 + (tick * 3)) % 264);
                int16_t dist = 60 + z;
                uint8_t twist = (uint8_t)(tick + r * 14);
                uint8_t col = (z < 50) ? 15 : (z < 110) ? 14
                                          : (z < 180)   ? 3
                                                        : 2;
                int16_t rx[8], ry[8];
                for (k = 0; k < 8; k++)
                {
                    uint8_t ang = (uint8_t)(twist + k * 32);
                    int16_t vx = (int16_t)sin256[(uint8_t)(ang + 64)] * 2;
                    int16_t vy = ((int16_t)sin256[ang] * 3) >> 1;
                    rx[k] = 160 + (int16_t)(((int32_t)vx * inv_dist[dist >> 1]) >> 8);
                    ry[k] = 100 - (int16_t)(((int32_t)vy * inv_dist[dist >> 1]) >> 8);
                }
                for (k = 0; k < 8; k++)
                {
                    uint8_t kn = (k + 1) & 7;
                    lines[n_lines].x0 = rx[k];
                    lines[n_lines].y0 = ry[k];
                    lines[n_lines].x1 = rx[kn];
                    lines[n_lines].y1 = ry[kn];
                    lines[n_lines].color = col;
                    n_lines++;
                }
            }
            /* 2. 3D-звёздное поле / трассеры скорости (32 линии) */
            for (i = 0; i < 32; i++)
            {
                int16_t z_old = star_z[i];
                int16_t z_new = z_old - 10;
                int16_t d0, d1;
                if (z_new < 12)
                {
                    star_z[i] = 340;
                    z_old = 340;
                    z_new = 330;
                }
                else
                {
                    star_z[i] = z_new;
                }
                d0 = 40 + z_old;
                d1 = 40 + z_new;
                lines[n_lines].x0 = 160 + (int16_t)(((int32_t)star_x[i] * inv_dist[d0 >> 1]) >> 8);
                lines[n_lines].y0 = 100 - (int16_t)(((int32_t)star_y[i] * inv_dist[d0 >> 1]) >> 8);
                lines[n_lines].x1 = 160 + (int16_t)(((int32_t)star_x[i] * inv_dist[d1 >> 1]) >> 8);
                lines[n_lines].y1 = 100 - (int16_t)(((int32_t)star_y[i] * inv_dist[d1 >> 1]) >> 8);
                lines[n_lines].color = (z_new < 120) ? 15 : 13;
                n_lines++;
            }
            /* 3. Эскадрилья из 3-х 3D-истребителей в строю (3 * 18 = 54 линии) */
            {
                uint8_t roll = (uint8_t)(sin256[tick & 255] >> 2);
                uint8_t pitch = (uint8_t)(16 + (sin256[(uint8_t)(tick * 2)] >> 3));
                int16_t sway = sin256[tick & 255] >> 2;
                /* Лидер (в центре, крупнее) */
                render_ship(lines, &n_lines, sway, -6, 10, (uint8_t)(tick * 2), pitch, roll, 0);
                /* Левый ведомый */
                render_ship(lines, &n_lines, sway - 85, 22, 65, (uint8_t)(tick * 2 + 16), pitch, (uint8_t)(roll + 12), 1);
                /* Правый ведомый */
                render_ship(lines, &n_lines, sway + 85, 22, 65, (uint8_t)(tick * 2 - 16), pitch, (uint8_t)(roll - 12), 1);
            }
            /* Клиппинг в границы экрана 0..319 x 0..199 */
            for (i = 0; i < (uint8_t)n_lines; i++)
            {
                if (lines[i].x0 < 0)
                    lines[i].x0 = 0;
                else if (lines[i].x0 > 319)
                    lines[i].x0 = 319;
                if (lines[i].x1 < 0)
                    lines[i].x1 = 0;
                else if (lines[i].x1 > 319)
                    lines[i].x1 = 319;
                if (lines[i].y0 < 0)
                    lines[i].y0 = 0;
                else if (lines[i].y0 > 199)
                    lines[i].y0 = 199;
                if (lines[i].y1 < 0)
                    lines[i].y1 = 0;
                else if (lines[i].y1 > 199)
                    lines[i].y1 = 199;
            }
            /* Очистка и пакетная отрисовка 134 отрезков одним вызовом SH_LINES */
            memset(&args, 0, sizeof(args));
            args.viewport = 0;
            p3d_call(SH_CLEAR, &args);
            memset(&args, 0, sizeof(args));
            args.table = 1;
            args.viewport = 0;
            args.first = 0;
            args.count = n_lines;
            p3d_call(SH_LINES, &args);
            p3d_vblank_wait();
            p3d_crtc_set(19, back_page);
            back_page ^= 0x01;
            tick++;
        }
    }
    __asm di __endasm;
    p3d_port_out(PORT_S3_WIN2, saved_win2);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    __asm ei __endasm;

    p3d_vblank_wait();
    for (i = 0; i < 22; i++) p3d_crtc_set(i, crtc_saved[i]);
    // УДАЛЕНА строка: p3d_crtc_set(19, 0xFD); — она ломала возврат видеостраницы консоли!
    p3d_pal_set(0, 0x000);
    p3d_pal_set(1, 0xFFF);
    p3d_port_out(PORT_MMIO_PAGE, 0);

exit_prog:
    bdos(0, 0);
    return 0;
}
int main(void)
{
    saved_sp = get_sp();
    switch_sp((uint16_t)(app_stack + sizeof(app_stack) - 4));
    real_main();
    switch_sp(saved_sp);
    return 0;
}