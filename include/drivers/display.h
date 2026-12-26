#ifndef DRIVERS_DISPLAY_H
#define DRIVERS_DISPLAY_H

#include <stdint.h>
#ifndef __SDCC
#define __sdcccall(x)
#define __z88dk_fastcall
#endif

/* Видеорежимы (3 класса буферов: 16, 32 и 64 КБ; высота 200 строк) */
enum {
    DISPLAY_MODE_M16_640 = 0,   /* 16 КБ: 640x200, 1 bpp (текст / монохром) */
    DISPLAY_MODE_M16_320 = 1,   /* 16 КБ: 320x200, 2 bpp */
    DISPLAY_MODE_M16_160 = 2,   /* 16 КБ: 160x200, 4 bpp */
    DISPLAY_MODE_M16_80  = 3,   /* 16 КБ:  80x200, 8 bpp */
    DISPLAY_MODE_M32_640 = 4,   /* 32 КБ: 640x200, 2 bpp */
    DISPLAY_MODE_M32_320 = 5,   /* 32 КБ: 320x200, 4 bpp */
    DISPLAY_MODE_M32_160 = 6,   /* 32 КБ: 160x200, 8 bpp */
    DISPLAY_MODE_M64_640 = 7,   /* 64 КБ: 640x200, 4 bpp */
    DISPLAY_MODE_M64_320 = 8,   /* 64 КБ: 320x200, 8 bpp */
    DISPLAY_MODE_COUNT   = 9
};

/* Выбор буфера для display_surface() */
#define DISPLAY_FRONT   0
#define DISPLAY_BACK    1

/* Флаги возможностей поверхности (surface_t.caps) */
#define SURF_CPU        0x01    /* Помещается в 16 КБ окно CPU (класс 16 КБ) */
#define SURF_DMA        0x02    /* Поддерживается DMA/блиттером */
#define SURF_GPU        0x04    /* Поддерживается 3D/GPU */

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
