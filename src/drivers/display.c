#include "drivers/display.h"
#include "hardware/memmap.h"

uint8_t display_detect(void) __naked {
    __asm
        EXTERN __display_detect
        call __display_detect
        ld l, a
        ret
    __endasm;
}

uint8_t display_init(void) __naked {
    __asm
        EXTERN __display_init
        call __display_init
        ld l, a
        ret
    __endasm;
}

uint8_t display_deinit(void) __naked {
    __asm
        EXTERN __display_deinit
        call __display_deinit
        ld l, a
        ret
    __endasm;
}

uint8_t display_mode_count(void) __naked {
    __asm
        EXTERN __display_mode_count
        call __display_mode_count
        ld l, a
        ret
    __endasm;
}

static const display_mode_info_t mode_table[DISPLAY_MODE_COUNT] = {
    { 640, 200, 1, 1 }, /* M16_640 */
    { 320, 200, 2, 1 }, /* M16_320 */
    { 160, 200, 4, 1 }, /* M16_160 */
    {  80, 200, 8, 1 }, /* M16_80  */
    { 640, 200, 2, 1 }, /* M32_640 */
    { 320, 200, 4, 1 }, /* M32_320 */
    { 160, 200, 8, 1 }, /* M32_160 */
    { 640, 200, 4, 1 }, /* M64_640 */
    { 320, 200, 8, 2 }, /* M64_320 */
};


uint8_t display_mode_info(uint8_t mode_id, display_mode_info_t *out) {
    if (!out || mode_id >= DISPLAY_MODE_COUNT) return 0x02;
    *out = mode_table[mode_id];
    return 0;
}

uint8_t display_set_mode(uint8_t mode_id) __z88dk_fastcall __naked {
    (void)mode_id;
    __asm
        EXTERN __display_set_mode
        ld a, l
        call __display_set_mode
        ld l, a
        ret
    __endasm;
}

uint8_t display_get_mode(void) __naked {
    __asm
        EXTERN __display_get_mode
        call __display_get_mode
        ld l, a
        ret
    __endasm;
}

static uint8_t display_surface_asm(uint8_t which, surface_t *out) __sdcccall(0) __naked {
    (void)which; (void)out;
    __asm
        EXTERN __display_surface
        ld hl, 2
        add hl, sp
        ld a, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        call __display_surface
        ld l, a
        ret
    __endasm;
}


uint8_t display_surface(uint8_t which, surface_t *out) {
    uint8_t m = display_get_mode();
    const display_mode_info_t *info;
    if (!out || m >= DISPLAY_MODE_COUNT) return 0x02;
    info = &mode_table[m];
    out->width  = info->width;
    out->height = info->height;
    out->pitch  = (info->width * (uint16_t)info->bpp) >> 3;
    out->bpp    = info->bpp;
    if (m <= DISPLAY_MODE_M16_80) {
        out->phys = MM_TEXT_PHYS;
        out->caps = SURF_CPU | SURF_DMA;
    } else if (m == DISPLAY_MODE_M64_320) {
        out->phys = (which == DISPLAY_BACK) ? ((uint32_t)display_get_back() << 16) : ((uint32_t)MM_GFX8_PAGE0 << 16);
        out->caps = SURF_DMA | SURF_GPU;
    } else {
        out->phys = (uint32_t)MM_GFX8_PAGE0 << 16;
        out->caps = SURF_DMA;
    }
    return 0;
}


uint8_t display_flip(void) __naked {
    __asm
        EXTERN __display_flip
        call __display_flip
        ld l, a
        ret
    __endasm;
}

uint8_t display_get_back(void) __naked {
    __asm
        EXTERN __display_get_back
        call __display_get_back
        ld l, e
        ret
    __endasm;
}

uint8_t display_wait_vblank(uint16_t timeout) __naked {
    (void)timeout;
    __asm
        EXTERN __display_wait_vblank
        ld hl, 2
        add hl, sp
        ld e, (hl)
        inc hl
        ld d, (hl)
        call __display_wait_vblank
        ld l, a
        ret
    __endasm;
}

void display_pal_set(uint8_t idx, uint16_t rgb12) __naked {
    (void)idx; (void)rgb12;
    __asm
        EXTERN __display_pal_set
        ld hl, 2
        add hl, sp
        ld a, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        jp __display_pal_set
    __endasm;
}

uint8_t display_pal_load(uint8_t first, uint8_t count, const uint16_t *rgb12_arr) __sdcccall(0) __naked {
    (void)first; (void)count; (void)rgb12_arr;
    __asm
        EXTERN __display_pal_load
        ld hl, 2
        add hl, sp
        ld a, (hl)
        inc hl
        ld c, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        call __display_pal_load
        ld l, a
        ret
    __endasm;
}
