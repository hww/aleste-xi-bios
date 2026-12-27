/* scrtest.c -- Multi-screen switching test (Ctrl+Alt+F1/F2 like Linux tty, ESC to exit) */
#include <stdint.h>
#include "drivers/gpu.h"
#include "drivers/display.h"
#include "drivers/dma.h"
#include "drivers/kbd.h"
#include "drivers/screen.h"
#include "hardware/memmap.h"

static void bdos_putc(uint8_t ch) __z88dk_fastcall __naked {
    (void)ch;
    __asm
        push ix
        ld e, l
        ld c, 2
        call 5
        pop ix
        ret
    __endasm;
}

static void cpm_puts(const char *s) { while (*s) bdos_putc(*s++); }
static void cpm_puthex(uint8_t v) {
    const char *hex = "0123456789ABCDEF";
    bdos_putc(hex[v >> 4]);
    bdos_putc(hex[v & 0x0F]);
}

static void draw_screen0(void) {
    dma_fill(MM_GFX8_PHYS, 0x00, 16000); dma_wait();
    dma_fill(MM_GFX8_PHYS + 8 * 80, 0xFF, 12 * 80); dma_wait();
    dma_fill(MM_GFX8_PHYS + 180 * 80, 0xFF, 12 * 80); dma_wait();
}

static void draw_screen1(void) {
    uint8_t y;
    for (y = 0; y < 200; y += 4) {
        dma_fill(MM_GFX8_PHYS + (uint32_t)y * 320, (uint8_t)(16 + (y >> 2)), 4 * 320);
    }
    dma_fill(MM_GFX8_PHYS + 12 * 320 + 20, 15, 280);
    dma_fill(MM_GFX8_PHYS + 188 * 320 + 20, 15, 280);
} 

int main(void) {
    uint8_t rc, s0, s1, i, cur = 0xFF;

    gpu_init();
    display_init();
    rc = scr_init();
    if (rc != 0) {
        cpm_puts("scr_init err=");
        cpm_puthex(rc);
        cpm_puts("\r\n");
        return 1;
    }

    s0 = scr_open(DISPLAY_MODE_M16_640, 0, 0);
    s1 = scr_open(DISPLAY_MODE_M64_320, 0, 0);
    if (s0 == 0xFF || s1 == 0xFF) {
        cpm_puts("scr_open err s0=");
        cpm_puthex(s0);
        cpm_puts(" s1=");
        cpm_puthex(s1);
        cpm_puts("\r\n");
        if (s0 != 0xFF) scr_close(s0);
        if (s1 != 0xFF) scr_close(s1);
        scr_deinit();
        return 1;
    }

    scr_key_mode(s0, SCR_IN_STATE);
    scr_key_mode(s1, SCR_IN_STATE);

    scr_palette(s0, 0, 0x000);
    scr_palette(s0, 1, 0xFFF);

    scr_palette(s1, 0, 0x000);
    scr_palette(s1, 14, 0xFE4);
    scr_palette(s1, 15, 0xFFF);
    for (i = 0; i < 50; i++) {
        uint16_t r = (uint16_t)((i * 15) / 49);
        uint16_t b = (uint16_t)(15 - r);
        uint16_t g = (uint16_t)((i < 25) ? (i * 15 / 24) : ((49 - i) * 15 / 24));
        scr_palette(s1, (uint8_t)(16 + i), (uint16_t)((r << 8) | (g << 4) | b));
    }

    scr_activate(s0);

    while (1) {
        uint8_t active = scr_active_id();
        if (active != 0xFF) scr_key_poll(active);

        if (active != cur) {
            cur = active;
            if (cur == s0) draw_screen0();
            else if (cur == s1) draw_screen1();
        }

        if (cur != 0xFF && scr_key_down(cur, KEY_ESC)) break;
    }

    scr_close(s1);
    scr_close(s0);
    scr_deinit();

    display_set_mode(DISPLAY_MODE_M16_640);
    display_pal_set(0, 0x000);
    display_pal_set(1, 0xFFF);
    display_deinit();
    return 0;
}
