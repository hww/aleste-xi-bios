#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "drivers/gpu.h"
#include "drivers/display.h"
#include "drivers/dma.h"
#include "drivers/font.h"
#include "drivers/p3d_abi.h"

__sfr __at 0xEE io_bank2;

static uint8_t rev8(uint8_t v) {
    uint8_t r = 0, b;
    for (b = 0; b < 8; b++) if (v & (0x80 >> b)) r |= (1 << b);
    return r;
}

int main(void) {
    static const uint16_t pal[16] = {
        0x000, 0x00A, 0x0A0, 0x0AA, 0xA00, 0xA0A, 0xA50, 0xAAA,
        0x555, 0x55F, 0x5F5, 0x5FF, 0xF55, 0xF5F, 0xFF5, 0xFFF
    };
    font_t fnt;
    uint8_t i;
    uint16_t k, font_bytes;
    BankHeader *hdr;
    TableDesc *dir;
    Viewport *vp;
    uint16_t *txt;
    GpuArgs args;

    dma_install();
    if (gpu_init() != 0) return 1;
    if (display_init() != 0) return 1;

    font_init();
    if (font_get(font_default(), &fnt) != 0) return 1;
    font_bytes = fnt.count * fnt.glyph_bytes;

    if (display_set_mode(DISPLAY_MODE_M64_320) != 0) return 1;

    /* Копируем шрифт по точному физическому адресу из font_get() в 0xFB0200 */
    dma_copy(fnt.phys, 0xFB0200UL, font_bytes);
    dma_wait();

    io_bank2 = 0xEC;
    memset((void *)0x8000U, 0, 0x0200U);
    memset((void *)0x8A00U, 0, 2000U);

    hdr = (BankHeader *)0x8000U;
    hdr->signature   = 0x5033;
    hdr->version     = 1;
    hdr->bank_id     = 0xFB;
    hdr->dir_count   = 3;
    hdr->dir_offset  = 0x0020;
    hdr->remap_tbl   = 0xFF;
    hdr->blend_tbl   = 0xFF;
    hdr->shaders_tbl = 0xFF;

    dir = (TableDesc *)0x8020U;
    dir[0].kind = TBL_VIEWPORTS; dir[0].count = 1;
    dir[0].src_bank = 0xFB; dir[0].src_offset = 0x0080;

    dir[1].kind = TBL_FONT; dir[1].count = fnt.count;
    dir[1].src_bank = 0xFB; dir[1].src_offset = 0x0200;
    dir[1].w = fnt.w; dir[1].h = fnt.h; dir[1].param0 = fnt.first;

    dir[2].kind = TBL_TEXT; dir[2].flags = 0; dir[2].count = 1000;
    dir[2].src_bank = 0xFB; dir[2].src_offset = 0x0A00;
    dir[2].w = 40; dir[2].h = 25; dir[2].aux = 1;

    vp = (Viewport *)0x8080U;
    vp->max_x = 320;
    vp->max_y = 200;

    txt = (uint16_t *)0x8A00U;
    for (k = 0; k < 1000; k++) txt[k] = P3D_TEXT_CELL_PACK(' ', 1, 7);

    {
        const char *l1 = "ALESTE LX P3D TEXT SHADER (SH_TEXT)";
        const char *l2 = "FONT MANAGER + 16-COLOR CGA PALETTE";
        const char *l3 = "PRESS ANY KEY TO EXIT TO LX-DOS";
        for (k = 0; l1[k]; k++) txt[2 * 40 + 2 + k] = P3D_TEXT_CELL_PACK(l1[k], 1, 14);
        for (k = 0; l2[k]; k++) txt[4 * 40 + 2 + k] = P3D_TEXT_CELL_PACK(l2[k], 1, 15);
        for (i = 0; i < 16; i++) {
            char hex = (i < 10) ? ('0' + i) : ('A' + i - 10);
            txt[7 * 40 + 4 + i * 2 + 0] = P3D_TEXT_CELL_PACK(hex, i, 15);
            txt[7 * 40 + 4 + i * 2 + 1] = P3D_TEXT_CELL_PACK(' ', i, 15);
        }
        for (k = 0; l3[k]; k++) txt[11 * 40 + 4 + k] = P3D_TEXT_CELL_PACK(l3[k], 1, 10);
    }
    io_bank2 = 0xD2;

    for (i = 0; i < 16; i++) display_pal_set(i, pal[i]);

    memset(&args, 0, sizeof(args));
    args.table      = 2;
    args.viewport   = 0;
    args.count      = 1000;
    args.param      = 0;
    args.fb_pitch   = 320;
    args.fb_fmt     = P3D_FB_FMT_8BPP;
    args.fb_page    = 0xFA;
    args.table_page = 0xFB;
    gpu_call(SH_TEXT, &args, sizeof(GpuArgs) / 2);
    gpu_wait(250, 0);

    while (bdos(11, 0)) bdos(1, 0);
    while (!bdos(11, 0)) { }
    bdos(1, 0);

    display_set_mode(DISPLAY_MODE_M16_640);
    display_pal_set(0, 0x000);
    display_pal_set(1, 0xFFF);
    return 0;
}
