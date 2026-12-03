#include <stdio.h>
#include <stdint.h>

extern void _env_install;
extern void _env_cur_id;
extern void _env_create_sys;
extern void _mmu_mgr_install;
extern void _mmu_mgr_stats;

static void env_reset(void) __naked {
    __asm
        call __env_install
        jp __mmu_mgr_install
    __endasm;
}

static uint8_t env_get_cur(void) __naked {
    __asm
        call __env_cur_id
        ld l, a
        ret
    __endasm;
}

static uint8_t env_new_sys(void) __naked {
    __asm
        call __env_create_sys
        jr nc, new_ok
        xor a
    new_ok:
        ld l, a
        ret
    __endasm;
}

static uint16_t get_free_segs(void) __naked {
    __asm
        jp __mmu_mgr_stats
    __endasm;
}

static void check(const char *name, uint8_t ok) {
    printf("  [%s] %s\n", ok ? "OK" : "FAIL", name);
}

int main(void) {
    uint16_t free0, free1;
    uint8_t i, id;

    printf("=== ENV & MMU .COM TEST ===\n");

    env_reset();
    free0 = get_free_segs();
    printf("Free segments: %u\n", free0);

    check("cur_id == 0", env_get_cur() == 0);

    id = env_new_sys();
    free1 = get_free_segs();
    check("create_sys -> id == 2", id == 2);
    check("System Pool = 4 segments", (free0 - free1) == 4);

    for (i = 1; i < 8; i++) {
        id = env_new_sys();
        if (id != (uint8_t)(2 + i)) break;
    }
    check("all 8 env slots allocated", i == 8);
    check("9th env rejected", env_new_sys() == 0);

    env_reset();
    check("cleanup restores segments", get_free_segs() == free0);

    printf("=== DONE ===\n");
    return 0;
}
