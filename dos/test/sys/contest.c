#include <stdint.h>
#include <cpm.h>
#include "drivers/console.h"
#include "drivers/display.h"
#include "drivers/gpu.h"
#include "drivers/dma.h"

int main(void) {
    static const uint16_t pal[16] = {
        0x000, 0x00A, 0x0A0, 0x0AA, 0xA00, 0xA0A, 0xA50, 0xAAA,
        0x555, 0x55F, 0x5F5, 0x5FF, 0xF55, 0xF5F, 0xFF5, 0xFFF
    };
    uint8_t i;

    dma_install();
    gpu_init();
    display_init();
    con_drv_init();

    display_set_mode(DISPLAY_MODE_M64_320);
    con_drv_select(CON_BACKEND_P3DE_16COL, 1);

    con_drv_bind_screen(1);
    con_drv_set_color(14, 1);
    con_drv_clear();
    con_drv_gotoxy(4, 5);
    con_drv_puts("ALESTE LX P3DE 16-COLOR CONSOLE!");
    con_drv_set_color(15, 4);
    con_drv_gotoxy(4, 8);
    con_drv_puts("RED BOX + WHITE TEXT (con_drv)");
    con_drv_set_color(10, 0);
    con_drv_gotoxy(4, 11);
    con_drv_puts("GREEN TEXT ON BLACK - PRESS KEY");

    while (bdos(11, 0)) bdos(1, 0);
    while (!bdos(11, 0)) { }
    bdos(1, 0);
    return 0;
}
