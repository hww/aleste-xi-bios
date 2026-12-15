// === FILE: p3game.c (System BIOS ABI) ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_sys.h"
#include "p3game.h"
#include "p3d_time.h"

#define ENEMY_COUNT   64
#define BULLET_COUNT  16
#define EXP_COUNT     16

static const int8_t sin128[128] = {
    0, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 16, 18, 19, 20, 21,
    23, 24, 25, 26, 27, 27, 28, 29, 30, 30, 31, 31, 31, 32, 32, 32,
    32, 32, 32, 32, 31, 31, 31, 30, 30, 29, 28, 27, 27, 26, 25, 24,
    23, 21, 20, 19, 18, 16, 15, 14, 12, 11, 9, 8, 6, 5, 3, 2,
    0, -2, -3, -5, -6, -8, -9, -11, -12, -14, -15, -16, -18, -19, -20, -21,
    -23, -24, -25, -26, -27, -27, -28, -29, -30, -30, -31, -31, -31, -32, -32, -32,
    -32, -32, -32, -32, -31, -31, -31, -30, -30, -29, -28, -27, -27, -26, -25, -24,
    -23, -21, -20, -19, -18, -16, -15, -14, -12, -11, -9, -8, -6, -5, -3, -2
};

static const uint16_t ship_frames[4] = {
    FRM_PLAYER_SHIP_1, FRM_PLAYER_SHIP_2, FRM_PLAYER_SHIP_3, FRM_PLAYER_SHIP_4
};
static const uint16_t bul_frames[2] = {
    FRM_PLAYER_BULLETS_1, FRM_PLAYER_BULLETS_2
};
static const uint16_t enm_frames[4] = {
    FRM_ENEMY_SWARM_1, FRM_ENEMY_SWARM_2, FRM_ENEMY_SWARM_3, FRM_ENEMY_SWARM_4
};
static const uint16_t exp_frames[4] = {
    FRM_EXPLOSIONS_1, FRM_EXPLOSIONS_2, FRM_EXPLOSIONS_3, FRM_EXPLOSIONS_4
};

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

static void sys_mem_write(uint8_t base_seg, uint16_t dst_offset, const uint8_t *src, uint16_t len)
{
    p3d_sys_map_win2(base_seg);
    while (len > 0)
    {
        uint16_t win_off = dst_offset & 0x3FFFU;
        uint16_t chunk = 0x4000U - win_off;
        if (chunk > len) chunk = len;
        mmu_map(2, base_seg + (dst_offset >> 14));
        memcpy((uint8_t *)(MAP_WIN_ADDR + win_off), src, chunk);
        dst_offset += chunk;
        src += chunk;
        len -= chunk;
    }
    p3d_sys_unmap_win2();
}

static int load_table_bank_file(uint8_t base_seg, uint8_t target_page)
{
    struct fcb fc;
    uint16_t offset = 0, dir_off = 0, hdr_loaded = 0;
    uint8_t dir_cnt = 0, old_bank = 0, i;

    memset(&fc, 0, sizeof(fc));
    fc.drive = 0;
    memcpy(fc.name, "P3GAME  ", 8);
    memcpy(fc.ext, "BNK", 3);

    if (bdos(15, (uint16_t)&fc) == 0xFF)
    {
        printf("Error: Cannot open P3GAME.BNK\n");
        return 0;
    }
    while (hdr_loaded < 512)
    {
        bdos(26, (uint16_t)(io_buf + hdr_loaded));
        if (bdos(20, (uint16_t)&fc) != 0) break;
        hdr_loaded += 128;
    }
    if (hdr_loaded < sizeof(BankHeader)) return 0;

    {
        BankHeader *hdr = (BankHeader *)io_buf;
        TableDesc *dir;
        if (hdr->signature != 0x5033) return 0;
        old_bank = hdr->bank_id;
        dir_cnt = hdr->dir_count;
        dir_off = hdr->dir_offset;
        hdr->bank_id = target_page;
        dir = (TableDesc *)(io_buf + dir_off);
        vp_off  = dir[0].src_offset;
        spr_off = dir[DIR_PLAYER_SHIP].src_offset;
        bul_off = dir[DIR_PLAYER_BULLETS].src_offset;
        enm_off = dir[DIR_ENEMY_SWARM].src_offset;
        exp_off = dir[DIR_EXPLOSIONS].src_offset;
        txt_off = dir[DIR_HUD_BAR].src_offset;
        for (i = 0; i < dir_cnt; i++)
        {
            if (dir[i].src_bank == old_bank) dir[i].src_bank = target_page;
            if (dir[i].dst_bank == old_bank) dir[i].dst_bank = target_page;
        }
    }
    sys_mem_write(base_seg, 0, io_buf, hdr_loaded);
    offset = hdr_loaded;
    while (1)
    {
        bdos(26, (uint16_t)io_buf);
        if (bdos(20, (uint16_t)&fc) != 0) break;
        sys_mem_write(base_seg, offset, io_buf, 128);
        offset += 128;
    }
    bdos(16, (uint16_t)&fc);
    printf("Loaded P3GAME.BNK (%u bytes) into page 0x%02X\n", offset, target_page);
    return 1;
}

static int real_main(void)
{
    uint8_t tbl_seg = 0xFF, tbl_page = 0, i, b;
    GpuArgs args;

    io_buf = (uint8_t *)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 512 > 0x4000) io_buf += 512;

    if (p3d_sys_init(&tbl_seg, &tbl_page) != 0) return 1;

    if (!load_table_bank_file(tbl_seg, tbl_page))
    {
        p3d_sys_done(tbl_seg);
        return 1;
    }

    for (i = 0; i < ENEMY_COUNT; i++)
    {
        enm_base_x[i] = 36 + ((i * 43) % 248);
        enm_y[i] = -16 - (int16_t)((i * 19) % 220);
        enm_phase[i] = (uint8_t)(i * 11);
        enm_speed[i] = (uint8_t)(1 + (i % 3));
    }
    memset(bul_active, 0, sizeof(bul_active));
    memset(exp_timer, 0, sizeof(exp_timer));

    display_pal_set(0, 0x000);
    display_pal_set(1, 0x126);
    display_pal_set(3, 0x36B);
    display_pal_set(6, 0xEFF);
    display_pal_set(7, 0xEFF);
    display_pal_set(8, 0x912);
    display_pal_set(9, 0xE32);
    display_pal_set(10, 0xF92);
    display_pal_set(11, 0xFE5);
    display_pal_set(14, 0x2CE);
    display_pal_set(15, 0xFFF);

    {
        uint16_t tick = 0, ftime = 0;
        uint32_t score = 1200;
        int16_t cam_y = 0, player_x = 160, player_y = 155;
        char hud_str[40];
        int16_t *cam_ptr  = (int16_t *)(MAP_WIN_ADDR + vp_off + 8);
        Sprite  *ship_ptr = (Sprite  *)(MAP_WIN_ADDR + spr_off);
        Sprite  *b_spr    = (Sprite  *)(MAP_WIN_ADDR + bul_off);
        Sprite  *swarm    = (Sprite  *)(MAP_WIN_ADDR + enm_off);
        Sprite  *e_spr    = (Sprite  *)(MAP_WIN_ADDR + exp_off);
        uint8_t *hud_ptr  = (uint8_t *)(MAP_WIN_ADDR + txt_off);

        p3d_sys_map_win2(tbl_seg);
        ship_ptr->shader = SH_SPRITES_KEY;
        ship_ptr->arg = 0;

        while (1)
        {
            if (kbd_hit()) {
                uint8_t ch = kbd_getc();
                if (ch == KBD_ESC || ch == 'q' || ch == 'Q') break;
            }
            if (kbd_key_state(KEY_ESC) || kbd_key_state(KEY_Q)) break;
            if (kbd_key_state(KEY_LEFT)  || kbd_key_state(KEY_A)) player_x -= 3;
            if (kbd_key_state(KEY_RIGHT) || kbd_key_state(KEY_D)) player_x += 3;
            if (kbd_key_state(KEY_UP)    || kbd_key_state(KEY_W)) player_y -= 3;
            if (kbd_key_state(KEY_DOWN)  || kbd_key_state(KEY_S)) player_y += 3;

            time_start();
            cam_y -= 2;
            cam_ptr[0] = 64 + ((player_x - 160) >> 1);
            cam_ptr[1] = cam_y;
            ship_ptr->x = player_x;
            ship_ptr->y = player_y;
            ship_ptr->frame_addr = ship_frames[(tick >> 2) & 3];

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
                    if (bul_y[b] < -16) { bul_active[b] = 0; b_spr[b].frame_addr = 0; }
                    else
                    {
                        b_spr[b].x = bul_x[b];
                        b_spr[b].y = bul_y[b];
                        b_spr[b].frame_addr = bul_frames[tick & 1];
                        b_spr[b].shader = SH_SPRITES_KEY;
                        b_spr[b].arg = 0;
                    }
                }
                else b_spr[b].frame_addr = 0;
            }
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
                                uint8_t k;
                                for (k = 0; k < EXP_COUNT; k++)
                                {
                                    if (exp_timer[k] == 0)
                                    {
                                        exp_timer[k] = 12;
                                        exp_x[k] = ex;
                                        exp_y[k] = enm_y[i];
                                        break;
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
                swarm[i].frame_addr = enm_frames[((tick >> 2) + i) & 3];
                swarm[i].shader = SH_SPRITES_KEY;
                swarm[i].arg = 0;
            }
            for (b = 0; b < EXP_COUNT; b++)
            {
                if (exp_timer[b] > 0)
                {
                    uint8_t age = 12 - exp_timer[b];
                    e_spr[b].x = exp_x[b];
                    e_spr[b].y = exp_y[b];
                    e_spr[b].frame_addr = exp_frames[age / 3];
                    e_spr[b].shader = SH_SPRITES_KEY;
                    e_spr[b].arg = 0;
                    exp_timer[b]--;
                } else
                  e_spr[b].frame_addr = 0;
            }
            if ((tick & 3) == 0) {
              sprintf(hud_str, "ALESTE LX  SCORE %06lu  FTIME %5u", score,
                      ftime);
              for (i = 0; i < 36; i++) {
                hud_ptr[i * 2 + 0] = (uint8_t)hud_str[i];
                hud_ptr[i * 2 + 1] = 0xF0;
              }
            }
            memset(&args, 0, sizeof(args));
            args.table = DIR_LAYERS;
            args.viewport = VP_MAIN;
            args.count = 2;
            p3d_sys_call(SH_CALC_PARALLAX, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.viewport = VP_MAIN;
            p3d_sys_call(SH_CLEAR, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.table = DIR_LAYERS;
            args.viewport = VP_MAIN;
            args.count = 2;
            p3d_sys_call(SH_LAYERS, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.table = DIR_PLAYER_BULLETS;
            args.viewport = VP_SCREEN;
            args.count = BULLET_COUNT;
            p3d_sys_call(SH_SPRITES, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.table = DIR_ENEMY_SWARM;
            args.viewport = VP_SCREEN;
            args.count = ENEMY_COUNT;
            p3d_sys_call(SH_SPRITES, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.table = DIR_EXPLOSIONS;
            args.viewport = VP_SCREEN;
            args.count = EXP_COUNT;
            p3d_sys_call(SH_SPRITES, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.table = DIR_PLAYER_SHIP;
            args.viewport = VP_SCREEN;
            args.count = 1;
            p3d_sys_call(SH_SPRITES, &args, tbl_page);
            memset(&args, 0, sizeof(args));
            args.table = DIR_HUD_BAR;
            args.viewport = VP_SCREEN;
            args.count = 36;
            args.param = ((uint16_t)180 << 8) | 16;
            p3d_sys_call(SH_TEXT, &args, tbl_page);
            ftime = time_get();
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