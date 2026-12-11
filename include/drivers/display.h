#ifndef DRIVERS_DISPLAY_H
#define DRIVERS_DISPLAY_H

#include <stdint.h>

uint8_t display_detect(void);
uint8_t display_init(void);
uint8_t display_deinit(void);
uint8_t display_flip(void);
uint8_t display_get_back(void);
uint8_t display_wait_vblank(uint16_t timeout);
void    display_pal_set(uint8_t idx, uint16_t rgb12);

#endif
