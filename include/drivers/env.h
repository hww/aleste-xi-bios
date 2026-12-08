#ifndef ENV_H
#define ENV_H

#include <stdint.h>

/* ---- Hint S-банков SDRAM ---- */
#define SBANK_ANY       0x00
#define SBANK_A         0x01
#define SBANK_B         0x02
#define SBANK_C         0x03
#define SBANK_D         0x04
#define SBANK_AVOID     0x40
#define SBANK_STRICT    0x80

/* ---- Типы блоков ---- */
#define BLK_TYPE_RAW    0
#define BLK_TYPE_SYS    1

/* ---- Коды системных вызовов (Syscall F2h) ----
 * From user mode only: A = function, C = first argument, B, DE, HL; CALL
 * __env_syscall (vtable +15). Result in A and F (CF = 1: error), and B, C,
 * D, HL by function. BC, DE, HL are not kept; IX, IY are. */
#define SYS_SEG_ALLOC       0x01
#define SYS_SEG_ALLOC_N     0x02
#define SYS_SEG_FREE        0x03
#define SYS_SEG_QUERY       0x04
#define SYS_PUT_PAGE        0x05
#define SYS_UNPUT_PAGE      0x06
#define SYS_GET_PAGE        0x07
#define SYS_MEM_INFO        0x08

#define SYS_BLOCK_ALLOC     0x10
#define SYS_BLOCK_WRITE     0x11
#define SYS_BLOCK_READ      0x12
#define SYS_BLOCK_FILL      0x13
#define SYS_BLOCK_COPY      0x14
#define SYS_BLOCK_LOAD      0x15
#define SYS_BLIT            0x16
#define SYS_BLIT_WAIT       0x17

#define SYS_ENV_SWITCH      0x30
#define SYS_ENV_EXIT        0x31
#define SYS_ENV_CUR         0x32
#define SYS_ENV_SHARE       0x33
#define SYS_ENV_KILL        0x34

/* ---- Структура статистики MEM_INFO (10 байт) ---- */
typedef struct {
    uint16_t free_total;        /* всего свободных сегментов (16 КБ) в слоте 3 */
    uint8_t  sbank_free[4];     /* свободных сегментов по S-банкам A, B, C, D */
    uint8_t  sbank_blk_free[4]; /* свободных блоков (64 КБ) по S-банкам A, B, C, D */
} mem_info_t;

/* ---- Интерфейс менеджера окружений ядра ---- */
void     env_init(void);
uint8_t  env_cur_id(void);
uint8_t  env_create_sys(void);
uint8_t  env_enter_user(uint16_t entry);  /* -> exit code (ENV_EXIT) */
uint32_t env_handle_to_phys(uint8_t handle, uint16_t offset);

#endif /* ENV_H */
