#ifndef DRIVERS_GPU_H
#define DRIVERS_GPU_H

#include <stdint.h>
#include "gfx2d.h"

/* Состояния драйвера GPU */
#define GPU_STATE_ABSENT   0
#define GPU_STATE_PRESENT  1
#define GPU_STATE_READY    2

/* Флаги статуса gpu_status() */
#define GPU_ST_BUSY        0x01
#define GPU_ST_DONE        0x02
#define GPU_ST_ERROR       0x04

/* Специфичные команды gpu_command() */
#define GPU_CMD_LOAD_FIRMWARE  0x20
#define GPU_CMD_SET_HOOK       0x21
#define GPU_CMD_SET_WAIT_LIMIT 0x22
#define GPU_CMD_GET_STATS      0x23

typedef struct {
    uint16_t signature;
    uint16_t abi_version;
    uint16_t load_limit;
    uint16_t vec_base;
    uint16_t args_addr;
    uint16_t args_max;
    uint16_t image_off;
    uint8_t  vec_count;
    uint8_t  user_first;
    uint8_t  image_bank;
    uint8_t  _r;
} gpu_fw_desc_t;

uint8_t gpu_detect(void);
uint8_t gpu_init(void);
uint8_t gpu_deinit(void);
uint8_t gpu_command(uint8_t cmd, void *param);
uint8_t gpu_start(uint32_t pkt_phys);
uint8_t gpu_poll(uint8_t *status_out);
uint8_t gpu_call(uint8_t entry, const void *payload, uint8_t words);
uint8_t gpu_load(uint32_t img_phys);
uint8_t gpu_wait(uint16_t timeout_ticks, uint8_t *status_out);
uint8_t gpu_status(uint8_t *last_status_out);

#endif
