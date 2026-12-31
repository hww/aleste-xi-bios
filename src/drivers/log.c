#include "drivers/log.h"

static uint8_t l_arg_a, l_arg_e, l_res_a;
static uint16_t l_arg_hl, l_res_hl;

uint8_t log_init(void) __naked {
    __asm
        EXTERN __log_init
        call __log_init
        ld l, a
        ret
    __endasm;
}

uint8_t log_set_level(uint8_t min_level) {
    l_arg_e = min_level;
    __asm
        EXTERN __log_command
        ld a, (_l_arg_e)
        ld e, a
        ld a, 0x20
        call __log_command
        ld (_l_res_a), a
    __endasm;
    return l_res_a;
}

uint16_t log_get_count(void) {
    __asm
        EXTERN __log_command
        ld a, 0x22
        call __log_command
        ld (_l_res_hl), hl
    __endasm;
    return l_res_hl;
}

uint8_t log_write(uint8_t level, const char *msg) {
    l_arg_a = level;
    l_arg_hl = (uint16_t)msg;
    __asm
        EXTERN __log_write
        ld hl, (_l_arg_hl)
        ld a, (_l_arg_a)
        call __log_write
        ld (_l_res_a), a
    __endasm;
    return l_res_a;
}
