// === FILE: dos/p3de/p3tmtest.c ===
// Демо-тест скроллинга тайлмапов (SH_TILEMAP):
//   - Верхний вьюпорт (0..95): попиксельный построчный H-Scroll (волны по X)
//   - Нижний вьюпорт (104..199): поколоночный V-Scroll (флаг 0x20, волны по колонкам Y)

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

#define MAP_W         64
#define MAP_H         16
#define TOP_H         96
#define BOT_Y0        104
#define BOT_H         96
#define VIS_COLS      46

/* Индексы таблиц в каталоге */
#define DIR_VP        0
#define DIR_LAYERS    1
#define DIR_TM_TOP    2
#define DIR_TM_BOT    3
#define DIR_HSHIFT    4
#define DIR_VSHIFT    5

/* Смещения данных в TABLE_PAGE (16 КБ, без перекрытий) */
#define OFF_DIR       0x0020U
#define OFF_VP        0x0180U
#define OFF_LAYERS    0x01C0U
#define OFF_HSHIFT    0x0220U   /* 96 слов = 192 байта (0x0220..0x02DF) */
#define OFF_VSHIFT    0x0300U   /* 42 слова = 84 байта (0x0300..0x0353) */
#define OFF_TILESET   0x0400U   /* 4 тайла 8x8 по 64 байта = 256 байт (0x0400..0x04FF) */
#define OFF_MAP_TOP   0x0800U   /* 64x16 слов = 2048 байт (0x0800..0x0FFF) */
#define OFF_MAP_BOT   0x1000U   /* 64x16 слов = 2048 байт (0x1000..0x17FF) */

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

    __asm di __endasm;
    saved_win2 = p3d_port_in(PORT_S3_WIN2);
    p3d_port_out(PORT_S3_WIN2, TABLE_SEG);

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
        hdr->bank_id     = TABLE_PAGE;
        hdr->dir_count   = 6;
        hdr->dir_offset  = OFF_DIR;
        hdr->remap_tbl   = 0xFF;
        hdr->blend_tbl   = 0xFF;
        hdr->shaders_tbl = 0xFF;

        dir[DIR_VP].kind = 1; dir[DIR_VP].count = 2;
        dir[DIR_VP].src_bank = TABLE_PAGE; dir[DIR_VP].src_offset = OFF_VP;

        dir[DIR_LAYERS].kind = 2; dir[DIR_LAYERS].count = 2;
        dir[DIR_LAYERS].src_bank = TABLE_PAGE; dir[DIR_LAYERS].src_offset = OFF_LAYERS;

        /* Верхний тайлмап (8x8, l2w=3, l2h=3 -> param0=0x33, mask=0xFFC0) */
        dir[DIR_TM_TOP].kind = 3; dir[DIR_TM_TOP].count = MAP_W * MAP_H;
        dir[DIR_TM_TOP].src_bank   = TABLE_PAGE;
        dir[DIR_TM_TOP].src_offset = OFF_MAP_TOP;
        dir[DIR_TM_TOP].dst_bank   = TABLE_PAGE;
        dir[DIR_TM_TOP].w          = MAP_W;
        dir[DIR_TM_TOP].h          = MAP_H;
        dir[DIR_TM_TOP].param0     = 0x33;
        dir[DIR_TM_TOP].param1     = 0xFFC0;

        /* Нижний тайлмап (8x8, l2w=3, l2h=3 -> param0=0x33, mask=0xFFC0) */
        dir[DIR_TM_BOT].kind = 3; dir[DIR_TM_BOT].count = MAP_W * MAP_H;
        dir[DIR_TM_BOT].src_bank   = TABLE_PAGE;
        dir[DIR_TM_BOT].src_offset = OFF_MAP_BOT;
        dir[DIR_TM_BOT].dst_bank   = TABLE_PAGE;
        dir[DIR_TM_BOT].w          = MAP_W;
        dir[DIR_TM_BOT].h          = MAP_H;
        dir[DIR_TM_BOT].param0     = 0x33;
        dir[DIR_TM_BOT].param1     = 0xFFC0;

        /* Таблица построчного H-Scroll (96 слов) */
        dir[DIR_HSHIFT].kind = 7; dir[DIR_HSHIFT].count = TOP_H;
        dir[DIR_HSHIFT].src_bank = TABLE_PAGE; dir[DIR_HSHIFT].src_offset = OFF_HSHIFT;

        /* Таблица поколоночного V-Scroll (42 слова) */
        dir[DIR_VSHIFT].kind = 7; dir[DIR_VSHIFT].count = VIS_COLS;
        dir[DIR_VSHIFT].src_bank = TABLE_PAGE; dir[DIR_VSHIFT].src_offset = OFF_VSHIFT;

        vp[0].min_x = 0; vp[0].max_x = 319;
        vp[0].min_y = 0; vp[0].max_y = TOP_H - 1;
        vp[0].bg_color = 1;

        vp[1].min_x = 0; vp[1].max_x = 319;
        vp[1].min_y = BOT_Y0; vp[1].max_y = 199;
        vp[1].bg_color = 2;

        /* Layer 0: SH_TILEMAP с попиксельным построчным H-Scroll (флаг 0x40) */
        lyr[0].flags     = 0x01 | 0x02 | 0x04 | 0x08 | 0x40;
        lyr[0].shader    = SH_TILEMAP_SCROLL;
        lyr[0].vp        = 0;
        lyr[0].map       = DIR_TM_TOP;
        lyr[0].shift_tbl = DIR_HSHIFT;
        lyr[0].remap     = 0xFF;
        lyr[0].blend     = 0xFF;

        /* Layer 1: SH_TILEMAP с поколоночным V-Scroll (включён бит 0x20!) */
        lyr[1].flags     = 0x01 | 0x02 | 0x04 | 0x08 | 0x20;
        lyr[1].shader    = SH_TILEMAP_SCROLL;
        lyr[1].vp        = 1;
        lyr[1].map       = DIR_TM_BOT;
        lyr[1].shift_tbl = DIR_VSHIFT;
        lyr[1].remap     = 0xFF;
        lyr[1].blend     = 0xFF;

        /* Генерируем 3 тайла 8x8 по смещениям 0x0400, 0x0440, 0x0480 */
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                uint8_t border = (x == 0 || y == 0 || x == 7 || y == 7);
                /* Тайл 1 (0x0400): сине-голубой блок */
                tset[0x00 + y * 8 + x] = border ? 14 : 3;
                /* Тайл 2 (0x0440): тёмно-синий с сеткой */
                tset[0x40 + y * 8 + x] = border ? 15 : 4;
                /* Тайл 3 (0x0480): жёлто-зелёный блок для нижнего слоя */
                tset[0x80 + y * 8 + x] = border ? 11 : 7;
            }
        }

        /* Заполняем верхнюю и нижнюю карты 64x16 (оставляем 2 пустых строки сверху/снизу для V-Scroll) */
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

    p3d_port_out(PORT_S3_WIN2, saved_win2);
    __asm ei __endasm;

    printf("2. Running Tilemap H-Scroll & Column V-Scroll demo. ESC/Q to quit...\n");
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
    p3d_pal_set(0,  0x000);
    p3d_pal_set(1,  0x013);
    p3d_pal_set(2,  0x121);
    p3d_pal_set(3,  0x25B);
    p3d_pal_set(4,  0x137);
    p3d_pal_set(7,  0x3A4);
    p3d_pal_set(11, 0xFD4);
    p3d_pal_set(14, 0x5EF);
    p3d_pal_set(15, 0xFFF);

    {
        uint16_t tick = 0;
        Layer *lyr = (Layer *)(MAP_WIN_ADDR + OFF_LAYERS);
        int16_t *hshift = (int16_t *)(MAP_WIN_ADDR + OFF_HSHIFT);
        int16_t *vshift = (int16_t *)(MAP_WIN_ADDR + OFF_VSHIFT);
        uint8_t idx;
        while (1)
        {
            if (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q))
                break;
            __asm di __endasm;
            p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
            /* 1. Попиксельный построчный H-Scroll (верхний тайлмап) */
            lyr[0].scroll_x = (int16_t)(tick >> 1);
            lyr[0].scroll_y = (int16_t)(tick >> 2);
            for (idx = 0; idx < TOP_H; idx++)
            {
                hshift[idx] = sin128[((idx * 3) + tick) & 127] >> 1;
            }
            /* 2. Поколоночный V-Scroll (синхронизируем индекс колонки с scroll_x >> 3) */
            {
                int16_t sx = (int16_t)(tick >> 1);
                uint8_t base_col = (uint8_t)(sx >> 3);
                lyr[1].scroll_x = sx;
                lyr[1].scroll_y = 0;
                for (idx = 0; idx < VIS_COLS; idx++) {
                    vshift[idx] = sin128[(((idx + base_col) * 4) + tick) & 127] >> 1;
                }
            }
            p3d_port_out(PORT_S3_WIN2, saved_win2);
            __asm ei __endasm;
            /* 3. Очистка и рендер обоих слоёв через SH_LAYERS */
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
