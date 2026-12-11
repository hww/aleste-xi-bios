// === FILE: dos/p3de/p3fxtest.c ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "drivers/kbd.h"
#include "p3d_hw.h"
#include "p3d_abi.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"

#define ARGS_ROM_ADDR 0x0FE0
#define TABLE_PAGE    0xC6
#define FB_PAGE_0     0xC4
#define FB_PAGE_1     0xC5
#define MAP_WIN_ADDR  0x8000U
#define PORT_S3_WIN2  0xEE
#define TABLE_SEG     ((TABLE_PAGE & 0x3F) << 2)

#define PARTICLE_CNT  64
#define SKY_H         100
#define FLOOR_Y0      100
#define FLOOR_H       100

/* Индексы таблиц в каталоге */
#define DIR_VP        0
#define DIR_LAYERS    1
#define DIR_SKY_BMP   2
#define DIR_SHIFT_TBL 3
#define DIR_FLOOR_TEX 4
#define DIR_FLOOR_TBL 5
#define DIR_PARTICLES 6
#define DIR_COPY_LIST 7

/* Смещения данных в TABLE_PAGE (16 КБ, без перекрытий) */
#define OFF_DIR        0x0020U
#define OFF_VP         0x0180U
#define OFF_LAYERS     0x01C0U
#define OFF_SHIFT      0x0220U   /* 100 слов = 200 байт (0x0220..0x02E7) */
#define OFF_PARTICLES  0x0300U   /* 64 * 6 = 384 байта (0x0300..0x047F) */
#define OFF_PART_FRAME 0x0480U   /* общий FrameDesc для частиц: 12 байт (0x0480..0x048B) */
#define OFF_PART_PIX   0x0490U   /* пиксели звёздочки 4x4: 16 байт (0x0490..0x049F) */
#define OFF_COPY_LIST  0x04A0U
#define OFF_COPY_SRC   0x04B0U
#define OFF_COPY_DST   0x04C0U
#define OFF_FLOOR_TBL  0x0500U   /* 100 * 6 = 600 байт (0x0500..0x0757) */
#define OFF_SKY_TEX    0x0800U   /* 64x64 = 4096 байт (0x0800..0x17FF) */
#define OFF_FLOOR_TEX  0x1800U   /* 128x64 = 8192 байта (0x1800..0x37FF) */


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

/* Спрайт звёздочки 4x4 для общего ассета частиц */
static const uint8_t star4x4[16] = {
    0, 1, 1, 0,
    1, 1, 1, 1,
    1, 1, 1, 1,
    0, 1, 1, 0
};

static uint16_t floor_step[FLOOR_H];
static uint16_t floor_v[FLOOR_H];

static uint8_t back_page = FB_PAGE_0;
static uint8_t saved_win2;
static uint8_t pkt_pool[64] = {1};
static GpuShaderPacket *call_pkt;
static uint32_t call_pkt_phys;
static uint8_t io_pool[512] = {1};
static uint8_t *io_buf;

static uint8_t app_stack[1024] = {1};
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

static uint8_t p3d_call(uint8_t shader_id, const GpuArgs *args) {
    uint8_t st;
    call_pkt->load_words      = sizeof(GpuArgs) / 2;
    call_pkt->load_addr       = ARGS_ROM_ADDR;
    call_pkt->entry_addr      = shader_id;
    call_pkt->args            = *args;
    call_pkt->args.fb_page    = back_page;
    call_pkt->args.table_page = TABLE_PAGE;
    p3d_gpu_start(call_pkt_phys);
    st = p3d_gpu_wait();
    if (st & 0x7F) {
        printf("GPU shader 0x%02X error: %u\n", shader_id, st & 0x7F);
    }
    return st;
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

    /* Предрасчёт перспективы пола 1 раз при запуске */
    {
        uint16_t y;
        for (y = 0; y < FLOOR_H; y++) {
            uint16_t z = y + 8u;
            floor_step[y] = (uint16_t)(4096u / z); /* Q8.8 масштаб по X */
            floor_v[y]    = (uint16_t)(512u / z);  /* перспективная глубина V */
        }
    }

    __asm di __endasm;
    saved_win2 = p3d_port_in(PORT_S3_WIN2);
    p3d_port_out(PORT_S3_WIN2, TABLE_SEG);

    /* Инициализация таблиц и процедурных текстур в TABLE_PAGE */
    {
        BankHeader    *hdr = (BankHeader    *)(MAP_WIN_ADDR + 0x0000);
        TableDesc     *dir = (TableDesc     *)(MAP_WIN_ADDR + OFF_DIR);
        Viewport      *vp  = (Viewport      *)(MAP_WIN_ADDR + OFF_VP);
        Layer         *lyr = (Layer         *)(MAP_WIN_ADDR + OFF_LAYERS);
        FrameDesc     *pfd = (FrameDesc     *)(MAP_WIN_ADDR + OFF_PART_FRAME);
        uint8_t       *ppx = (uint8_t       *)(MAP_WIN_ADDR + OFF_PART_PIX);
        CopyBlockDesc *cp  = (CopyBlockDesc *)(MAP_WIN_ADDR + OFF_COPY_LIST);
        uint16_t      *csrc = (uint16_t     *)(MAP_WIN_ADDR + OFF_COPY_SRC);
        uint16_t      *cdst = (uint16_t     *)(MAP_WIN_ADDR + OFF_COPY_DST);
        uint8_t       *sky_tex = (uint8_t   *)(MAP_WIN_ADDR + OFF_SKY_TEX);
        uint8_t       *flr_tex = (uint8_t   *)(MAP_WIN_ADDR + OFF_FLOOR_TEX);
        uint16_t x, y;

        memset((uint8_t *)MAP_WIN_ADDR, 0, 0x0800);

        hdr->signature   = 0x5033;
        hdr->version     = 7;
        hdr->bank_id     = TABLE_PAGE;
        hdr->dir_count   = 8;
        hdr->dir_offset  = OFF_DIR;
        hdr->remap_tbl   = 0xFF;
        hdr->blend_tbl   = 0xFF;
        hdr->shaders_tbl = 0xFF;

        dir[DIR_VP].kind = 1; dir[DIR_VP].count = 3;
        dir[DIR_VP].src_bank = TABLE_PAGE; dir[DIR_VP].src_offset = OFF_VP;

        dir[DIR_LAYERS].kind = 2; dir[DIR_LAYERS].count = 2;
        dir[DIR_LAYERS].src_bank = TABLE_PAGE; dir[DIR_LAYERS].src_offset = OFF_LAYERS;

        dir[DIR_SKY_BMP].kind = 6; dir[DIR_SKY_BMP].count = 1;
        dir[DIR_SKY_BMP].src_bank = TABLE_PAGE; dir[DIR_SKY_BMP].src_offset = OFF_SKY_TEX;
        dir[DIR_SKY_BMP].w = 64; dir[DIR_SKY_BMP].h = 64;

        dir[DIR_SHIFT_TBL].kind = 7; dir[DIR_SHIFT_TBL].count = SKY_H;
        dir[DIR_SHIFT_TBL].src_bank = TABLE_PAGE; dir[DIR_SHIFT_TBL].src_offset = OFF_SHIFT;

        /* Текстура пола 128x64 */
        dir[DIR_FLOOR_TEX].kind = 6; dir[DIR_FLOOR_TEX].count = 1;
        dir[DIR_FLOOR_TEX].src_bank = TABLE_PAGE; dir[DIR_FLOOR_TEX].src_offset = OFF_FLOOR_TEX;
        dir[DIR_FLOOR_TEX].w = 128; dir[DIR_FLOOR_TEX].h = 64;

        /* Таблица строк пола (100 записей по 3 слова) */
        dir[DIR_FLOOR_TBL].kind = 7; dir[DIR_FLOOR_TBL].count = FLOOR_H;
        dir[DIR_FLOOR_TBL].src_bank = TABLE_PAGE; dir[DIR_FLOOR_TBL].src_offset = OFF_FLOOR_TBL;

        /* Общий ассет для роя частиц (звёздочка 4x4) */
        memcpy(ppx, star4x4, 16);
        pfd->offset = OFF_PART_PIX;
        pfd->stride = 4;
        pfd->w = 4; pfd->h = 4;
        pfd->ax = 2; pfd->ay = 2;

        dir[DIR_PARTICLES].kind = 8; dir[DIR_PARTICLES].count = PARTICLE_CNT;
        dir[DIR_PARTICLES].src_bank   = TABLE_PAGE;
        dir[DIR_PARTICLES].src_offset = OFF_PARTICLES;
        dir[DIR_PARTICLES].dst_bank   = TABLE_PAGE;
        dir[DIR_PARTICLES].aux        = OFF_PART_FRAME >> 1; /* прямой word-адрес FrameDesc */

        dir[DIR_COPY_LIST].kind = 9; dir[DIR_COPY_LIST].count = 1;
        dir[DIR_COPY_LIST].src_bank = TABLE_PAGE; dir[DIR_COPY_LIST].src_offset = OFF_COPY_LIST;

        vp[0].min_x = 0; vp[0].max_x = 319;
        vp[0].min_y = 0; vp[0].max_y = SKY_H - 1;
        vp[0].bg_color = 1;

        vp[1].min_x = 0; vp[1].max_x = 319;
        vp[1].min_y = FLOOR_Y0; vp[1].max_y = 199;
        vp[1].bg_color = 2;

        /* Viewport 2: весь экран (0..319, 0..199) для частиц */
        vp[2].min_x = 0; vp[2].max_x = 319;
        vp[2].min_y = 0; vp[2].max_y = 199;
        vp[2].bg_color = 0;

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

        /* Процедурная текстура неба 64x64 */
        for (y = 0; y < 64; y++) {
            for (x = 0; x < 64; x++) {
                uint8_t c = ((x >> 3) ^ (y >> 3)) & 1 ? 3 : 4;
                if ((y & 15) == 0 || (x & 15) == 0) c = 14;
                sky_tex[y * 64 + x] = c;
            }
        }

        /* Процедурная шахматная текстура пола 128x64 (клетки 8x4) */
        for (y = 0; y < 64; y++) {
            for (x = 0; x < 128; x++) {
                uint8_t chk = ((x >> 3) ^ (y >> 2)) & 1;
                flr_tex[y * 128 + x] = chk ? 11 : 2;
            }
        }

        /* Проверка SH_COPY_LIST */
        for (i = 0; i < 8; i++)
        {
            csrc[i] = 0xA500u + i;
            cdst[i] = 0;
        }
        cp[0].src_bank = TABLE_PAGE;
        cp[0].dst_bank = TABLE_PAGE;
        cp[0].src_offset = OFF_COPY_SRC;
        cp[0].dst_offset = OFF_COPY_DST;
        cp[0].word_count = 8;
        p3d_port_out(PORT_S3_WIN2, saved_win2);
        __asm ei __endasm;
        memset(&args, 0, sizeof(args));
        args.table = DIR_COPY_LIST;
        args.first = 0;
        args.count = 1;
        p3d_call(SH_COPY_LIST, &args);
        __asm di __endasm;
        p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
        {
            uint8_t copy_ok = (memcmp(csrc, cdst, 16) == 0);
            p3d_port_out(PORT_S3_WIN2, saved_win2);
            __asm ei __endasm;
            if (copy_ok)
            {
                printf("SH_COPY_LIST check: OK\n");
            }
            else
            {
                printf("SH_COPY_LIST check: FAIL\n");
            }
        }
    }
    printf("2. Running FX test (SH_BITMAP+shift_tbl, SH_FLOOR, SH_PARTICLES). ESC/Q to quit...\n");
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
    p3d_pal_set(1, 0x014);
    p3d_pal_set(2, 0x132);
    p3d_pal_set(3, 0x25A);
    p3d_pal_set(5,  0xF35); /* ярко-малиновый / красный */
    p3d_pal_set(6,  0xF82); /* ярко-оранжевый */
    p3d_pal_set(7,  0x4F6); /* ярко-салатовый */
    p3d_pal_set(4, 0x38D);
    p3d_pal_set(11, 0xFD4);
    p3d_pal_set(14, 0x4EF);
    p3d_pal_set(15, 0xFFF);
    {
        uint16_t tick = 0;
        Layer *lyr = (Layer *)(MAP_WIN_ADDR + OFF_LAYERS);
        int16_t *shift = (int16_t *)(MAP_WIN_ADDR + OFF_SHIFT);
        FloorRowDesc *flr_rows = (FloorRowDesc *)(MAP_WIN_ADDR + OFF_FLOOR_TBL);
        Particle *parts = (Particle *)(MAP_WIN_ADDR + OFF_PARTICLES);
        uint8_t y;
        while (1)
        {
            if (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q))
                break;
            __asm di __endasm;
            p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
            /* 1. Волновой построчный скроллинг для SH_BITMAP */
            lyr[0].scroll_x = (int16_t)(tick >> 1);
            lyr[0].scroll_y = (int16_t)(tick >> 2);
            for (y = 0; y < SKY_H; y++)
            {
                shift[y] = sin128[((y * 2) + tick) & 127] >> 1;
            }
            /* 2. Заполняем таблицу строк для SH_FLOOR (как HDMA на SNES) */
            {
                uint16_t cam_u = (uint16_t)((64 + sin128[(tick >> 2) & 127]) << 8);
                uint16_t cam_v = (uint16_t)(tick >> 1);
                for (y = 0; y < FLOOR_H; y++)
                {
                    uint16_t step = floor_step[y];
                    uint16_t u_q8 = (cam_u - (160u * step)) & 0x7FFFu;
                    flr_rows[y].u_left = u_q8;
                    flr_rows[y].v_row = (cam_v + floor_v[y]) & 63u;
                    flr_rows[y].du_dx = step;
                }
            }
            /* 3. Обновляем 64 частицы (звёздочки 4x4 с индивидуальным цветом) */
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
            p3d_port_out(PORT_S3_WIN2, saved_win2);
            __asm ei __endasm;
            /* 4. Рендер кадра на GPU */
            memset(&args, 0, sizeof(args));
            args.viewport = 0;
            p3d_call(SH_CLEAR, &args);
            args.viewport = 1;
            p3d_call(SH_CLEAR, &args);
            args.table = DIR_LAYERS;
            args.viewport = 0;
            args.first = 0;
            args.count = 2;
            p3d_call(SH_LAYERS, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_PARTICLES;
            args.viewport = 2;
            args.first = 0;
            args.count = PARTICLE_CNT;
            args.param = SH_SPRITES_FLASH;
            p3d_call(SH_PARTICLES, &args);
            p3d_vblank_wait();
            p3d_crtc_set(19, back_page);
            back_page ^= 0x01;
            tick++;
        }
    }
    p3d_port_out(PORT_S3_WIN2, saved_win2);
    p3d_port_out(PORT_MMIO_PAGE, 0);
    p3d_vblank_wait();
    for (i = 0; i < 22; i++)
        p3d_crtc_set(i, crtc_saved[i]);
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
