#include "drivers/display.h"
#include "hardware/memmap.h"
#include "bios/errors.h"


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

static uint8_t cur_disp_mode = DISPLAY_MODE_M16_640;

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

uint8_t display_mode_count(void) {
    return DISPLAY_MODE_COUNT;
}

uint8_t display_mode_info(uint8_t mode_id, display_mode_info_t *out) {
    if (!out || mode_id >= DISPLAY_MODE_COUNT) return ERR_INVALID_PARAM;
    *out = mode_table[mode_id];
    return 0;
}

uint8_t display_get_mode(void) {
    return cur_disp_mode;
}

uint8_t display_set_mode(uint8_t mode_id) {
    if (mode_id >= DISPLAY_MODE_COUNT) return ERR_NOT_SUPPORTED;
    cur_disp_mode = mode_id;
    if (mode_id == DISPLAY_MODE_M64_320) {
        return display_init();
    }
    return 0;
}

uint8_t display_surface(uint8_t which, surface_t *out) {
    const display_mode_info_t *m;
    uint16_t bits_per_line;
    if (!out || cur_disp_mode >= DISPLAY_MODE_COUNT) return ERR_INVALID_PARAM;
    m = &mode_table[cur_disp_mode];
    bits_per_line = m->width * (uint16_t)m->bpp;
    out->width  = m->width;
    out->height = m->height;
    out->pitch  = bits_per_line >> 3;
    out->bpp    = m->bpp;
    if (cur_disp_mode <= DISPLAY_MODE_M16_80) {
        out->phys = MM_TEXT_PHYS;
        out->caps = SURF_CPU | SURF_DMA;
    } else if (cur_disp_mode == DISPLAY_MODE_M64_320) {
        if (which == DISPLAY_BACK) {
            uint8_t back_page = display_get_back();
            out->phys = (uint32_t)back_page << 16;
        } else {
            out->phys = (uint32_t)MM_GFX8_PAGE0 << 16;
        }
        out->caps = SURF_DMA | SURF_GPU;
    } else {
        out->phys = (uint32_t)MM_GFX8_PAGE0 << 16;
        out->caps = SURF_DMA;
    }
    return 0;
}

uint8_t display_pal_load(uint8_t first, uint8_t count, const uint16_t *rgb12_arr) {
    uint16_t i, n = count ? count : 256;
    if (!rgb12_arr) return ERR_INVALID_PARAM;
    for (i = 0; i < n; i++) {
        display_pal_set((uint8_t)(first + i), rgb12_arr[i]);
    }
    return 0;
}