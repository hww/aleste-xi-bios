#ifndef BIOS_DRIVERS_BASE_H
#define BIOS_DRIVERS_BASE_H

#include "bios/errors.h"
#include "bios/drivers_defs.h"

#pragma pack(push, 1)
typedef struct {
    const char* name;        // Имя драйвера (ASCIIZ)
    uint8_t version_major;   // Старшая версия
    uint8_t version_minor;   // Младшая версия
    uint16_t api_flags;      // Флаги возможностей
    uint8_t irq_vector;      // Вектор прерывания (если API_HAS_IRQ)
    uint8_t reserved;        // Резерв
} DriverInfo;
#pragma pack(pop)

#define IS_VIDEO_CMD(cmd)    ((cmd) >= 0x10 && (cmd) < 0x20)
#define IS_AUDIO_CMD(cmd)    ((cmd) >= 0x20 && (cmd) < 0x30)
#define IS_STORAGE_CMD(cmd)  ((cmd) >= 0x30 && (cmd) < 0x40)
#define IS_INPUT_CMD(cmd)    ((cmd) >= 0x40 && (cmd) < 0x50)
#define IS_NETWORK_CMD(cmd)  ((cmd) >= 0x50 && (cmd) < 0x60)
#define IS_MMU_CMD(cmd)      ((cmd) >= 0x60 && (cmd) < 0x70)
#define IS_SYSTEM_CMD(cmd)   ((cmd) >= 0x70 && (cmd) < 0x80)

#define DRIVER_VTABLE_BASE_SIZE 15
#define DRIVER_MAX_EXTRA_METHODS 10
#define DRIVER_VTABLE_FULL_SIZE (DRIVER_VTABLE_BASE_SIZE + \
                                 DRIVER_MAX_EXTRA_METHODS * 3)

#define DRIVER_HAS_FLAG(info, flag) ((info)->api_flags & (flag))
#define IS_STATIC_DEVICE(info) DRIVER_HAS_FLAG(info, API_STATIC_DEVICE)

#endif // BIOS_DRIVERS_H
