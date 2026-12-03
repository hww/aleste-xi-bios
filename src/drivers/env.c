#include "drivers/env.h"

extern void _env_detect;
extern void _env_install;
extern void _env_get_info;
extern void _env_command;
extern void _env_uninstall;
extern void _env_syscall;
extern void _env_enter_user;
extern void _env_create_sys;
extern void _env_handle_to_phys;
extern void _env_cur_id;

void env_init(void) {
    __asm
        call __env_install
    __endasm;
}

uint8_t env_cur_id(void) {
    __asm
        call __env_cur_id
        ld l, a
    __endasm;
    return 0;
}

uint8_t env_create_sys(void) {
    __asm
        call __env_create_sys
        jr nc, env_cs_ok
        xor a
    env_cs_ok:
        ld l, a
    __endasm;
    return 0;
}

void env_enter_user(void) {
    __asm
        call __env_enter_user
    __endasm;
}

uint32_t env_handle_to_phys(uint8_t handle, uint16_t offset) __naked {
    handle; offset;
    __asm
        ld hl, #2
        add hl, sp
        ld a, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        call __env_handle_to_phys
        jr nc, env_h2p_ok
        ld de, #0
        ld hl, #0
    env_h2p_ok:
        ret
    __endasm;
}
