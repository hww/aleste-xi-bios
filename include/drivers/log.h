#ifndef DRIVERS_LOG_H
#define DRIVERS_LOG_H

#include <stdint.h>

#define LOG_DEBUG 0
#define LOG_INFO  1
#define LOG_WARN  2
#define LOG_ERR   3
#define LOG_OFF   4

#define LOG_CMD_SET_LEVEL 0x20
#define LOG_CMD_GET_LEVEL 0x21
#define LOG_CMD_GET_COUNT 0x22

uint8_t  log_init(void);
uint8_t  log_set_level(uint8_t min_level);
uint16_t log_get_count(void);
uint8_t  log_write(uint8_t level, const char *msg);

#endif
