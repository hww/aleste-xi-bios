/* p3dual.c -- Aleste LX Demo: Direct memory mapping (zero DMA) + Keyboard control */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "drivers/kbd.h"
#include "p3d_hw.h"
#include "p3dual.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"
#include "p3d_time.h"

#define ARGS_ROM_ADDR 0x0FE0
#define TABLE_PAGE 0xC6
#define FB_PAGE_0 0xC4
#define FB_PAGE_1 0xC5
#define ENEMY_COUNT 64
#define BULLET_COUNT 16
#define EXP_COUNT    16

#define MAP_WIN_ADDR 0x8000U
#define PORT_S3_WIN2 0xEE
#define TABLE_SEG ((TABLE_PAGE & 0x3F) << 2) /* 0x18 = 0xC60000 */

#define SHIP_MIN_X 24
#define SHIP_MAX_X 296
#define SHIP_MIN_Y 24
#define SHIP_MAX_Y 184
#define SHIP_STEP 6

static uint8_t back_page = FB_PAGE_0;
static uint8_t saved_win2;

/* Стек в нижней памяти (окно 1), освобождаем окно 2 (0x8000..0xBFFF) */
static uint8_t app_stack[1024] = {1};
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
    int16_t x, y;
    uint16_t frame;
    uint8_t shader;
    uint8_t arg;
} Sprite;

typedef struct
{
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    GpuArgs args;
} GpuShaderPacket;

static const int8_t sin128[128] = {
    0, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 16, 18, 19, 20, 21,
    23, 24, 25, 26, 27, 27, 28, 29, 30, 30, 31, 31, 31, 32, 32, 32,
    32, 32, 32, 32, 31, 31, 31, 30, 30, 29, 28, 27, 27, 26, 25, 24,
    23, 21, 20, 19, 18, 16, 15, 14, 12, 11, 9, 8, 6, 5, 3, 2,
    0, -2, -3, -5, -6, -8, -9, -11, -12, -14, -15, -16, -18, -19, -20, -21,
    -23, -24, -25, -26, -27, -27, -28, -29, -30, -30, -31, -31, -31, -32, -32, -32,
    -32, -32, -32, -32, -31, -31, -31, -30, -30, -29, -28, -27, -27, -26, -25, -24,
    -23, -21, -20, -19, -18, -16, -15, -14, -12, -11, -9, -8, -6, -5, -3, -2};

static uint8_t pkt_pool[64];
static GpuShaderPacket *call_pkt;
static uint32_t call_pkt_phys;

static uint8_t io_pool[1024] = {1};
static uint8_t *io_buf;

static uint16_t vp_off, spr_off, bul_off, enm_off, exp_off, txt_off;

static int16_t enm_base_x[ENEMY_COUNT];
static int16_t enm_y[ENEMY_COUNT];
static uint8_t enm_phase[ENEMY_COUNT];
static uint8_t enm_speed[ENEMY_COUNT];

static int16_t bul_x[BULLET_COUNT];
static int16_t bul_y[BULLET_COUNT];
static uint8_t bul_active[BULLET_COUNT];
static int16_t exp_x[EXP_COUNT];
static int16_t exp_y[EXP_COUNT];
static uint8_t exp_timer[EXP_COUNT];

/* Безопасный опрос клавиатуры CP/M с временным восстановлением окна 2 */
static uint8_t poll_key(void)
{
    uint8_t ch;
    p3d_port_out(PORT_S3_WIN2, saved_win2);
    ch = (uint8_t)bdos(6, 0xFF);
    p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
    return ch;
}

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
        printf("GPU shader 0x%02X error: %u\n", shader_id, st & 0x7F);
    return st;
}

static uint8_t p3d_dma_copy(uint32_t src_phys, uint8_t dst_bank, uint16_t dst_offset, uint16_t words)
{
    uint16_t *cp = (uint16_t *)call_pkt;
    cp[0] = 6; cp[1] = ARGS_ROM_ADDR; cp[2] = SH_COPY;
    cp[3] = (uint8_t)(src_phys >> 16); cp[4] = (uint16_t)(src_phys & 0xFFFF);
    cp[5] = dst_bank; cp[6] = dst_offset; cp[7] = words; cp[8] = 0;
    p3d_gpu_start(call_pkt_phys);
    return p3d_gpu_wait();
}
static int load_table_bank_file(const char *filename, uint8_t target_page)
{
    struct fcb fc;
    uint16_t offset = 0, dir_off = 0, hdr_loaded = 0;
    uint8_t dir_cnt = 0, old_bank = 0, i;
    uint8_t base_seg = (target_page & 0x3F) << 2;

    (void)filename;
    memset(&fc, 0, sizeof(fc));
    fc.drive = 0;
    memcpy(fc.name, "P3DUAL  ", 8);
    memcpy(fc.ext, "BNK", 3);

    p3d_port_out(PORT_MMIO_PAGE, 0);
    if (bdos(15, (uint16_t)&fc) == 0xFF)
    {
        printf("Error: Cannot open P3DUAL.BNK\n");
        return 0;
    }

    while (hdr_loaded < 512)
    {
        bdos(26, (uint16_t)(io_buf + hdr_loaded));
        if (bdos(20, (uint16_t)&fc) != 0)
            break;
        hdr_loaded += 128;
    }

    if (hdr_loaded < sizeof(BankHeader))
        return 0;

    {
        BankHeader *hdr = (BankHeader *)io_buf;
        TableDesc *dir;
        if (hdr->signature != 0x5033)
            return 0;
        old_bank = hdr->bank_id;
        dir_cnt = hdr->dir_count;
        dir_off = hdr->dir_offset;
        hdr->bank_id = target_page;

        dir = (TableDesc *)(io_buf + dir_off);
        vp_off = dir[0].src_offset;
        spr_off = dir[DIR_PLAYER_SHIP].src_offset;
        bul_off = dir[DIR_PLAYER_BULLETS].src_offset;
        enm_off = dir[DIR_ENEMY_SWARM].src_offset;
        exp_off = dir[DIR_EXPLOSIONS].src_offset;
        txt_off = dir[DIR_HUD_BAR].src_offset;

        for (i = 0; i < dir_cnt; i++)
        {
            if (dir[i].src_bank == old_bank)
                dir[i].src_bank = target_page;
            if (dir[i].dst_bank == old_bank)
                dir[i].dst_bank = target_page;
        }
    }

    (void)base_seg;
    p3d_dma_copy(p3d_phys(io_buf), target_page, 0, hdr_loaded / 2);
    offset = hdr_loaded;
    while (1) {
        bdos(26, (uint16_t)io_buf);
        if (bdos(20, (uint16_t)&fc) != 0) break;
        p3d_dma_copy(p3d_phys(io_buf), target_page, offset, 64);
        offset += 128;
    }
    bdos(16, (uint16_t)&fc);
    printf("Loaded P3DUAL.BNK (%u bytes) into page 0x%02X\n", offset, target_page);
    return 1;
}

int real_main(void)
{
    uint8_t crtc_saved[22];
    uint8_t i, b, st;
    GpuArgs args;

    io_buf = (uint8_t *)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 512 > 0x4000)
        io_buf += 512;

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


    call_pkt = (GpuShaderPacket *)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);
    printf("2. Loading compiled Table Bank (P3DUAL.BNK)...\n");
    if (!load_table_bank_file("P3DUAL.BNK", TABLE_PAGE))
        goto exit_prog;

    for (i = 0; i < ENEMY_COUNT; i++)
    {
        enm_base_x[i] = 36 + ((i * 43) % 248);
        enm_y[i] = -16 - (int16_t)((i * 19) % 220);
        enm_phase[i] = (uint8_t)(i * 11);
        enm_speed[i] = (uint8_t)(1 + (i % 3));
    }
    memset(bul_active, 0, sizeof(bul_active));
    memset(exp_timer, 0, sizeof(exp_timer));

    printf("3. Controls: WASD = move, Q / ESC = quit\n");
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
    p3d_pal_set(1, 0x126);
    p3d_pal_set(3, 0x36B);
    p3d_pal_set(6, 0xEFF);
    p3d_pal_set(7, 0xEFF);
    p3d_pal_set(8, 0x912);
    p3d_pal_set(9, 0xE32);
    p3d_pal_set(10, 0xF92);
    p3d_pal_set(11, 0xFE5);
    p3d_pal_set(14, 0x2CE);
    p3d_pal_set(15, 0xFFF);

    {
        uint16_t tick = 0, ftime = 0;
        uint32_t score = 1200;
        int16_t cam_y = 0;
        int16_t player_x = 160;
        int16_t player_y = 155;
        char hud_str[40];

        int16_t *cam_ptr = (int16_t *)(MAP_WIN_ADDR + vp_off + 8);
        Sprite *ship_ptr = (Sprite *)(MAP_WIN_ADDR + spr_off);
        Sprite *b_spr = (Sprite *)(MAP_WIN_ADDR + bul_off);
        Sprite *swarm = (Sprite *)(MAP_WIN_ADDR + enm_off);
        Sprite *e_spr = (Sprite *)(MAP_WIN_ADDR + exp_off);
        uint8_t *hud_ptr = (uint8_t *)(MAP_WIN_ADDR + txt_off);

        __asm di __endasm;
        saved_win2 = p3d_port_in(PORT_S3_WIN2);
        p3d_port_out(PORT_S3_WIN2, TABLE_SEG);
        __asm ei __endasm;

        ship_ptr->shader = SH_SPRITES;
        ship_ptr->arg = 0;

        while (1)
        {
            if (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q)) break;
            if (kbd_key_state(KEY_LEFT) || kbd_key_state(KEY_A))  player_x -= 3;
            if (kbd_key_state(KEY_RIGHT) || kbd_key_state(KEY_D)) player_x += 3;
            if (kbd_key_state(KEY_UP) || kbd_key_state(KEY_W))    player_y -= 3;
            if (kbd_key_state(KEY_DOWN) || kbd_key_state(KEY_S))  player_y += 3;

            time_start();
            /* 1. Камера напрямую в 0x8000 */
            cam_y -= 2;
            cam_ptr[0] = 64 + ((player_x - 160) >> 1);
            cam_ptr[1] = cam_y;
            /* 2. Корабль игрока напрямую в 0x8000 */
            ship_ptr->x = player_x;
            ship_ptr->y = player_y;
            ship_ptr->frame = 1 + ((tick >> 2) & 3);
            /* 3. Пули игрока напрямую в 0x8000 */
            if ((tick % 6) == 0)
            {
                for (b = 0; b < BULLET_COUNT; b++)
                {
                    if (!bul_active[b])
                    {
                        bul_active[b] = 1;
                        bul_x[b] = ship_ptr->x;
                        bul_y[b] = ship_ptr->y - 12;
                        break;
                    }
                }
            }
            for (b = 0; b < BULLET_COUNT; b++)
            {
                if (bul_active[b])
                {
                    bul_y[b] -= 6;
                    if (bul_y[b] < -16)
                    {
                        bul_active[b] = 0;
                        b_spr[b].frame = 0;
                    }
                    else
                    {
                        b_spr[b].x = bul_x[b];
                        b_spr[b].y = bul_y[b];
                        b_spr[b].frame = 1 + (tick & 1);
                        b_spr[b].shader = SH_SPRITES;
                        b_spr[b].arg = 0;
                    }
                }
                else
                {
                    b_spr[b].frame = 0;
                }
            }
            /* 4. 64 врага напрямую в 0x8000 */
            for (i = 0; i < ENEMY_COUNT; i++)
            {
                uint8_t ph = (uint8_t)(enm_phase[i] + (tick << (i & 1)));
                int16_t ex = enm_base_x[i] + sin128[ph & 127];
                enm_y[i] += enm_speed[i];
                if (enm_y[i] > 0 && enm_y[i] < 190)
                {
                    for (b = 0; b < BULLET_COUNT; b++)
                    {
                        if (bul_active[b])
                        {
                            int16_t dx = ex - bul_x[b];
                            int16_t dy = enm_y[i] - bul_y[b];
                            if (dx > -10 && dx < 10 && dy > -12 && dy < 12)
                            {
                                {
                                    uint8_t k;
                                    for (k = 0; k < EXP_COUNT; k++) {
                                        if (exp_timer[k] == 0) {
                                            exp_timer[k] = 12;
                                            exp_x[k] = ex;
                                            exp_y[k] = enm_y[i];
                                            break;
                                        }
                                    }
                                }
                                bul_active[b] = 0;
                                enm_y[i] = 220;
                                score += 100;
                                break;
                            }
                        }
                    }
                }
                if (enm_y[i] > 210)
                {
                    enm_y[i] = -16 - (int16_t)((i * 7) & 31);
                    enm_base_x[i] = 36 + (((uint16_t)tick * 13 + i * 37) % 248);
                    ex = enm_base_x[i];
                }
                swarm[i].x = ex;
                swarm[i].y = enm_y[i];
                swarm[i].frame = 1 + (((tick >> 2) + i) & 3);
                swarm[i].shader = SH_SPRITES;
                swarm[i].arg = 0;
            }
            /* 4b. Анимация взрывов напрямую в 0x8000 */
            for (b = 0; b < EXP_COUNT; b++)
            {
                if (exp_timer[b] > 0)
                {
                    uint8_t age = 12 - exp_timer[b];
                    e_spr[b].x = exp_x[b];
                    e_spr[b].y = exp_y[b];
                    e_spr[b].frame = 1 + (age / 3);
                    e_spr[b].shader = SH_SPRITES;
                    e_spr[b].arg = 0;
                    exp_timer[b]--;
                }
                else
                {
                    e_spr[b].frame = 0;
                }
            }
            /* 5. HUD напрямую в 0x8000 */
            if ((tick & 3) == 0)
            {
                sprintf(hud_str, "ALESTE LX  SCORE %06lu  FTIME %5u", score, ftime);
                for (i = 0; i < 36; i++)
                {
                    hud_ptr[i * 2 + 0] = (uint8_t)hud_str[i];
                    hud_ptr[i * 2 + 1] = 0xF0;
                }
            }
            memset(&args, 0, sizeof(args));
            args.table = DIR_LAYERS;
            args.viewport = VP_MAIN;
            args.first = 0;
            args.count = 2;
            p3d_call(SH_CALC_PARALLAX, &args);
            memset(&args, 0, sizeof(args));
            args.viewport = VP_MAIN;
            p3d_call(SH_CLEAR, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_LAYERS;
            args.viewport = VP_MAIN;
            args.first = 0;
            args.count = 2;
            p3d_call(SH_LAYERS, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_PLAYER_BULLETS;
            args.viewport = VP_SCREEN;
            args.first = 0;
            args.count = BULLET_COUNT;
            p3d_call(SH_SPRITES, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_ENEMY_SWARM;
            args.viewport = VP_SCREEN;
            args.first = 0;
            args.count = ENEMY_COUNT;
            p3d_call(SH_SPRITES, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_EXPLOSIONS;
            args.viewport = VP_SCREEN;
            args.first = 0;
            args.count = EXP_COUNT;
            p3d_call(SH_SPRITES, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_PLAYER_SHIP;
            args.viewport = VP_SCREEN;
            args.first = 0;
            args.count = 1;
            p3d_call(SH_SPRITES, &args);
            memset(&args, 0, sizeof(args));
            args.table = DIR_HUD_BAR;
            args.viewport = VP_SCREEN;
            args.count = 36;
            args.param = ((uint16_t)180 << 8) | 16;
            p3d_call(SH_TEXT, &args);
            ftime = time_get();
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
