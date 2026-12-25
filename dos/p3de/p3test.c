// === FILE: p3dtest.c (System BIOS ABI version) ===
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "p3d_sys.h"
#include "drivers/gpu.h"
#include "drivers/display.h"
#include "drivers/dma.h"
#include "drivers/mmu.h"
#include "drivers/mmu_mem.h"
#include "drivers/kbd.h"
#include "drivers/p3d_abi.h"

#define TBL_VIEWPORTS 1
#define TBL_SPRITES   3
#define TBL_TEXT      8
#define TBL_FONT      9

static uint8_t run_shader(uint8_t shader_id, GpuArgs *args, uint8_t fb_page, uint8_t table_page) {
    uint8_t st = 0, rc;
    args->fb_page    = fb_page;
    args->table_page = table_page;
    rc = gpu_call(shader_id, args, sizeof(GpuArgs) / 2);
    if (rc != 0) {
        printf("gpu_call(0x%02X) err: 0x%02X\n", shader_id, rc);
        return rc;
    }
    rc = gpu_wait(50, &st);
    if (rc != 0) {
        printf("gpu_wait(0x%02X) timeout\n", shader_id);
        return rc;
    }
    return 0;
}

int main(void) {
    uint8_t err, tbl_seg, tbl_page, fb_page;
    uint32_t tbl_phys;
    GpuArgs args;

    static const uint8_t spr_gfx[64] = {
        0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,
        0x00,0x0F,0x0C,0x0C,0x0C,0x0C,0x0F,0x00,
        0x0F,0x0C,0x0E,0x0E,0x0E,0x0E,0x0C,0x0F,
        0x0F,0x0C,0x0E,0x00,0x00,0x0E,0x0C,0x0F,
        0x0F,0x0C,0x0E,0x00,0x00,0x0E,0x0C,0x0F,
        0x0F,0x0C,0x0E,0x0E,0x0E,0x0E,0x0C,0x0F,
        0x00,0x0F,0x0C,0x0C,0x0C,0x0C,0x0F,0x00,
        0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00
    };

    printf("1. Initializing system GPU & Display drivers...\n");
    err = gpu_init();
    if (err != 0) {
        printf("gpu_init failed: 0x%02X\n", err);
        return 1;
    }
    err = display_init();
    if (err != 0) {
        printf("display_init failed: 0x%02X\n", err);
        return 1;
    }
    display_set_mode(DISPLAY_MODE_M64_320);

    /* Выделяем 64 КБ (4 сегмента) через системный MMU для размещения таблиц сцены */
    tbl_seg = mmu_alloc(4);
    if (tbl_seg == 0xFF) {
        printf("mmu_alloc(4) failed\n");
        display_deinit();
        return 1;
    }
    tbl_page = (uint8_t)((tbl_seg >> 2) | 0xC0);
    tbl_phys = (uint32_t)tbl_page << 16;

    printf("2. Uploading scene tables to 0x%06lX via system DMA...\n", tbl_phys);
    {
        static BankHeader hdr;
        static TableDesc  dir[4];
        static Viewport   vp;
        static Sprite     spr;
        static FrameDesc  frm;
        static uint8_t    txt[18];
        static uint8_t    fnt[512];

        memset(&hdr, 0, sizeof(hdr));
        hdr.signature   = 0x5033;
        hdr.version     = 7;
        hdr.bank_id     = tbl_page;
        hdr.dir_count   = 4;
        hdr.dir_offset  = 0x0020;
        hdr.remap_tbl   = 0xFF;
        hdr.blend_tbl   = 0xFF;
        hdr.shaders_tbl = 0xFF;
        dma_copy(dma_phys(&hdr), tbl_phys + 0x0000UL, sizeof(hdr));

        memset(dir, 0, sizeof(dir));
        dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1;
        dir[0].src_bank = tbl_page; dir[0].src_offset = 0x0200;

        dir[1].kind = TBL_TEXT; dir[1].flags = 0x01; dir[1].count = 9;
        dir[1].src_bank = tbl_page; dir[1].src_offset = 0x0300;
        dir[1].w = 9; dir[1].h = 1; dir[1].aux = 2;

        dir[2].kind = TBL_FONT; dir[2].count = 64;
        dir[2].src_bank = tbl_page; dir[2].src_offset = 0x0400;
        dir[2].w = 8; dir[2].h = 8; dir[2].param0 = 0x20;

        dir[3].kind = TBL_SPRITES; dir[3].count = 1;
        dir[3].src_bank = tbl_page; dir[3].src_offset = 0x0600;
        dir[3].dst_bank = tbl_page;
        dma_copy(dma_phys(dir), tbl_phys + 0x0020UL, sizeof(dir));

        memset(&vp, 0, sizeof(vp));
        vp.min_x = 0; vp.max_x = 319;
        vp.min_y = 0; vp.max_y = 199;
        vp.flags = 0x01;
        vp.bg_color = 0x01;
        dma_copy(dma_phys(&vp), tbl_phys + 0x0200UL, sizeof(vp));

        txt[0]='A'; txt[1]=0xF0; txt[2]='L'; txt[3]=0xF0; txt[4]='E'; txt[5]=0xF0;
        txt[6]='S'; txt[7]=0xF0; txt[8]='T'; txt[9]=0xF0; txt[10]='E'; txt[11]=0xF0;
        txt[12]=' '; txt[13]=0x00; txt[14]='L'; txt[15]=0xE0; txt[16]='X'; txt[17]=0xE0;
        dma_copy(dma_phys(txt), tbl_phys + 0x0300UL, sizeof(txt));

        memset(fnt, 0, sizeof(fnt));
        memcpy(fnt + ('A' - 0x20)*8, "\x18\x3C\x66\x66\x7E\x66\x66\x00", 8);
        memcpy(fnt + ('E' - 0x20)*8, "\x7E\x60\x60\x7C\x60\x60\x7E\x00", 8);
        memcpy(fnt + ('L' - 0x20)*8, "\x60\x60\x60\x60\x60\x60\x7E\x00", 8);
        memcpy(fnt + ('S' - 0x20)*8, "\x3C\x66\x60\x3C\x06\x66\x3C\x00", 8);
        memcpy(fnt + ('T' - 0x20)*8, "\x7E\x18\x18\x18\x18\x18\x18\x00", 8);
        memcpy(fnt + ('X' - 0x20)*8, "\x66\x66\x3C\x18\x3C\x66\x66\x00", 8);
        dma_copy(dma_phys(fnt), tbl_phys + 0x0400UL, sizeof(fnt));

        memset(&spr, 0, sizeof(spr));
        spr.x          = 160;
        spr.y          = 100;
        spr.frame_addr = 0x0620 >> 1;
        spr.shader     = SH_SPRITES_KEY;
        spr.arg        = 0;
        dma_copy(dma_phys(&spr), tbl_phys + 0x0600UL, sizeof(spr));

        memset(&frm, 0, sizeof(frm));
        frm.offset = 0x0700;
        frm.stride = 8;
        frm.w      = 8;
        frm.h      = 8;
        frm.ax     = 4;
        frm.ay     = 4;
        dma_copy(dma_phys(&frm), tbl_phys + 0x0620UL, sizeof(frm));

        dma_copy(dma_phys(spr_gfx), tbl_phys + 0x0700UL, sizeof(spr_gfx));
    }

    printf("3. Setting palette and rendering...\n");
    display_pal_set(0, 0x000);
    display_pal_set(1, 0x00F);
    display_pal_set(12, 0xF00);
    display_pal_set(14, 0xFF0);
    display_pal_set(15, 0xFFF);

    fb_page = display_get_back();

    memset(&args, 0, sizeof(args));
    args.fb_pitch = 320;
    args.viewport = 0;
    run_shader(SH_CLEAR, &args, fb_page, tbl_page);
    run_shader(SH_DBG_LINE, &args, fb_page, tbl_page);

    args.table = 3;
    args.count = 1;
    run_shader(SH_SPRITES, &args, fb_page, tbl_page);

    memset(&args, 0, sizeof(args));
    args.fb_pitch = 320;
    args.table    = 1;
    args.viewport = 0;
    args.count    = 9;
    args.param    = ((uint16_t)40 << 8) | 124;
    run_shader(SH_TEXT, &args, fb_page, tbl_page);

    display_flip();
    display_wait_vblank(10);

    getchar();

    p3d_sys_done(tbl_seg);
    return 0;
}
