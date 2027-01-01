#ifndef DRIVERS_CONSOLE_H
#define DRIVERS_CONSOLE_H

#include <stdint.h>

#define CON_BACKEND_MONO_1BIT   0
#define CON_BACKEND_P3DE_16COL  1

uint8_t con_drv_select(uint8_t backend_id, uint8_t scr_id) __sdcccall(0);
uint8_t con_drv_init(void) __sdcccall(0);
uint8_t con_drv_deinit(void) __sdcccall(0);
uint8_t con_drv_putc(char ch) __sdcccall(0);
uint8_t con_drv_puts(const char *s) __sdcccall(0);
uint8_t con_drv_set_color(uint8_t fg, uint8_t bg) __sdcccall(0);
uint8_t con_drv_gotoxy(uint8_t col, uint8_t row) __sdcccall(0);
uint8_t con_drv_clear(void) __sdcccall(0);
uint8_t con_drv_set_window(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2) __sdcccall(0);
uint8_t con_drv_cursor(uint8_t visible) __sdcccall(0);
uint8_t con_drv_bind_screen(uint8_t scr_id) __sdcccall(0);

#endif
