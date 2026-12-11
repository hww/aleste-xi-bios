#ifndef DRIVERS_SCREEN_H
#define DRIVERS_SCREEN_H

#include <stdint.h>

uint8_t scr_detect(void);
uint8_t scr_init(void);
uint8_t scr_deinit(void);

#endif
