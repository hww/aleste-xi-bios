#ifndef DRIVERS_DISPLAY_H
#define DRIVERS_DISPLAY_H

#include <stdint.h>
#include "drivers/display_defs.h"
#ifndef __SDCC
#define __sdcccall(x)
#define __z88dk_fastcall
#endif

typedef struct {
    uint16_t width;
    uint16_t height;
    uint8_t  bpp;
    uint8_t  buffers;
} display_mode_info_t;

typedef struct {
    uint32_t phys;      /* Физический адрес пикселя (0,0) */
    uint16_t width;     /* Ширина в пикселях */
    uint16_t height;    /* Высота в строках */
    uint16_t pitch;     /* Байт на строку */
    uint8_t  bpp;       /* 1, 2, 4 или 8 бит на пиксель */
    uint8_t  caps;      /* Битовая маска SURF_* */
} surface_t;            /* 10 байт */

uint8_t display_detect(void);
uint8_t display_init(void);
uint8_t display_deinit(void);

uint8_t display_mode_count(void);
uint8_t display_mode_info(uint8_t mode_id, display_mode_info_t *out) __sdcccall(0);
uint8_t display_set_mode(uint8_t mode_id) __z88dk_fastcall;
uint8_t display_get_mode(void);
uint8_t display_surface(uint8_t which, surface_t *out);

uint8_t display_flip(void);
uint8_t display_get_back(void);
uint8_t display_wait_vblank(uint16_t timeout) __sdcccall(0);
void    display_pal_set(uint8_t idx, uint16_t rgb12) __sdcccall(0);
uint8_t display_pal_load(uint8_t first, uint8_t count, const uint16_t *rgb12_arr) __sdcccall(0);


#endif
