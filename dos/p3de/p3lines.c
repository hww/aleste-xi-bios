/* p3lines.c -- Aleste LX Demo: Batch 3D Wireframe Renderer (SH_LINES) */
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
#define MAX_LINES 64

static uint8_t back_page = FB_PAGE_0;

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

typedef struct
{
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

/* Таблица синуса 256 значений (-127..127) */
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

/* 3D модель космического корабля (Cobra Mk III стиль: 10 вершин, 18 рёбер) */
static const int8_t ship_verts[10][3] = {
    {0, 0, 56},      /* 0: нос */
    {-20, -6, 24},   /* 1: левый передний угол */
    {20, -6, 24},    /* 2: правый передний угол */
    {-64, -8, -24},  /* 3: левое крыло */
    {64, -8, -24},   /* 4: правое крыло */
    {-32, 10, -28},  /* 5: верхний левый гребень */
    {32, 10, -28},   /* 6: верхний правый гребень */
    {-32, -12, -28}, /* 7: нижний левый корпус */
    {32, -12, -28},  /* 8: нижний правый корпус */
    {0, 14, 4}       /* 9: вершина кабины */
};

static const uint8_t ship_edges[18][3] = {
    {0, 1, 14}, {0, 2, 14}, {1, 2, 15}, /* носовая часть */
    {1, 3, 14},
    {2, 4, 14}, /* передние кромки крыльев */
    {3, 5, 11},
    {4, 6, 11},
    {5, 6, 15}, /* верхняя корма */
    {3, 7, 13},
    {4, 8, 13},
    {7, 8, 13}, /* нижняя корма */
    {5, 7, 9},
    {6, 8, 9}, /* боковые стойки кормы */
    {0, 9, 15},
    {1, 9, 14},
    {2, 9, 14}, /* фонарь кабины */
    {5, 9, 11},
    {6, 9, 11} /* гаргрот */
};

static uint8_t pkt_pool[64];
static GpuShaderPacket *call_pkt;
static uint32_t call_pkt_phys;

static uint8_t io_pool[2048];
static uint8_t *io_buf;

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
    if (st & 0x7F)
    {
        printf("GPU shader 0x%02X error: %u\n", shader_id, st & 0x7F);
    }
    return st;
}

static uint8_t p3d_dma_copy(uint32_t src_phys, uint8_t dst_bank, uint16_t dst_offset, uint16_t words)
{
    uint8_t st;
    GpuCopyPacket *cp = (GpuCopyPacket *)call_pkt;
    cp->load_words = 6;
    cp->load_addr = ARGS_ROM_ADDR;
    cp->entry_addr = SH_COPY;
    cp->src_bank = (uint8_t)(src_phys >> 16);
    cp->src_offset = (uint16_t)(src_phys & 0xFFFF);
    cp->dst_bank = dst_bank;
    cp->dst_offset = dst_offset;
    cp->word_count = words;
    cp->_pad = 0;

    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    return st;
}

int main(void)
{
    uint8_t crtc_saved[22];
    uint8_t i, st;
    GpuArgs args;

    p3d_port_out(PORT_MMIO_PAGE, 0);
    io_buf = (uint8_t *)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 1024 > 0x4000)
        io_buf += 1024;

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
                return 1;
            sent += chunk;
        }
    }

    /* 2. Инициализируем минимальный банк в TABLE_PAGE (0xC6):
       0x0000: BankHeader (16 B)
       0x0010: Directory[2] (64 B): [0]=VIEWPORTS (0x0050), [1]=LINES (0x0080)
       0x0050: Viewport[0] (16 B)
       0x0080: Line2D[64] (768 B) */
    {
        BankHeader *hdr = (BankHeader *)io_buf;
        TableDesc *dir = (TableDesc *)(io_buf + 0x20);
        Viewport *vp = (Viewport *)(io_buf + 0x60);
        memset(io_buf, 0, 0x80);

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
        vp->cam_x = 0;
        vp->cam_y = 0;
        vp->bg_color = 1;

        p3d_dma_copy(p3d_phys(io_buf), TABLE_PAGE, 0x0000, 0x80 / 2);
    }

    printf("2. Rendering 3D Wireframe scene (ESC/Q to quit)...\n");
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
    p3d_pal_set(1, 0x126);  /* тёмно-синий космос */
    p3d_pal_set(3, 0x136);  /* сетка горизонта */
    p3d_pal_set(9, 0xE32);  /* красный */
    p3d_pal_set(11, 0xFE5); /* жёлтый */
    p3d_pal_set(12, 0x2C5); /* зелёный */
    p3d_pal_set(13, 0x26C); /* синий */
    p3d_pal_set(14, 0x3DF); /* бирюзовый неон */
    p3d_pal_set(15, 0xFFF); /* ярко-белый */

    {
        uint8_t ay = 0, ax = 24;
        uint16_t tick = 0;
        int16_t proj_x[10], proj_y[10];
        Line2D *lines = (Line2D *)io_buf;

        while (1)
        {
            uint16_t n_lines = 0;
            int16_t sy = sin256[ay];
            int16_t cy = sin256[(uint8_t)(ay + 64)];
            int16_t sx = sin256[ax];
            int16_t cx = sin256[(uint8_t)(ax + 64)];

            if (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q) || bdos(6, 0xFF))
                break;

            /* 1. Перспективная сетка пола (13 линий) */
            {
                int16_t z_scroll = (int16_t)(tick & 15);
                uint8_t g;
                /* Горизонтальные линии сетки (убегают вниз) */
                for (g = 0; g < 6; g++)
                {
                    int16_t y = 132 + (int16_t)(g * 12) + ((z_scroll * (g + 1)) >> 4);
                    if (y < 199)
                    {
                        lines[n_lines].x0 = 0;
                        lines[n_lines].y0 = y;
                        lines[n_lines].x1 = 319;
                        lines[n_lines].y1 = y;
                        lines[n_lines].color = (g < 2) ? 3 : 13;
                        n_lines++;
                    }
                }
                /* Перспективные лучи от линии горизонта (Y=130) */
                for (g = 0; g < 7; g++)
                {
                    int16_t dx_top = ((int16_t)g - 3) * 28;
                    int16_t dx_bot = ((int16_t)g - 3) * 85;
                    lines[n_lines].x0 = 160 + dx_top;
                    lines[n_lines].y0 = 130;
                    lines[n_lines].x1 = 160 + dx_bot;
                    lines[n_lines].y1 = 199;
                    lines[n_lines].color = 13;
                    n_lines++;
                }
            }
            /* 2. Проекция 10 вершин 3D-корабля */
            for (i = 0; i < 10; i++)
            {
                int16_t x = ship_verts[i][0];
                int16_t y = ship_verts[i][1];
                int16_t z = ship_verts[i][2];
                /* Вращение вокруг Y */
                int16_t rx = (int16_t)((x * cy - z * sy) >> 7);
                int16_t rz = (int16_t)((x * sy + z * cy) >> 7);
                /* Вращение вокруг X */
                int16_t ry = (int16_t)((y * cx - rz * sx) >> 7);
                int16_t rz2 = (int16_t)((y * sx + rz * cx) >> 7);
                /* Перспектива (фокус 160, дистанция 180) */
                int16_t dist = 180 + rz2;
                proj_x[i] = 160 + (int16_t)(((int32_t)rx * 160) / dist);
                proj_y[i] = 82 - (int16_t)((ry * 160) / dist);
            }
            /* 3. Формируем 18 рёбер корабля */
            for (i = 0; i < 18; i++)
            {
                uint8_t v0 = ship_edges[i][0];
                uint8_t v1 = ship_edges[i][1];
                lines[n_lines].x0 = proj_x[v0];
                lines[n_lines].y0 = proj_y[v0];
                lines[n_lines].x1 = proj_x[v1];
                lines[n_lines].y1 = proj_y[v1];
                lines[n_lines].color = ship_edges[i][2];
                n_lines++;
            }
            /* Защитный клиппинг координат в экран 0..319 x 0..199 перед отправкой в GPU */
            for (i = 0; i < (uint8_t)n_lines; i++) {
                if (lines[i].x0 < 0) lines[i].x0 = 0; else if (lines[i].x0 > 319) lines[i].x0 = 319;
                if (lines[i].x1 < 0) lines[i].x1 = 0; else if (lines[i].x1 > 319) lines[i].x1 = 319;
                if (lines[i].y0 < 0) lines[i].y0 = 0; else if (lines[i].y0 > 199) lines[i].y0 = 199;
                if (lines[i].y1 < 0) lines[i].y1 = 0; else if (lines[i].y1 > 199) lines[i].y1 = 199;
            }
            p3d_dma_copy(p3d_phys(io_buf), TABLE_PAGE, 0x0080, n_lines * 6);
            /* 4. Очистка и пакетная отрисовка всех отрезков одним вызовом SH_LINES */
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
            ay += 2;
            ax = (uint8_t)(24 + (sin256[tick & 255] >> 3));
            tick++;
        }
    }
    p3d_port_out(PORT_MMIO_PAGE, 0);
    p3d_vblank_wait();
    for (i = 0; i < 22; i++)
        p3d_crtc_set(i, crtc_saved[i]);
    p3d_pal_set(0, 0x000);
    p3d_pal_set(1, 0xFFF);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    return 0;
}