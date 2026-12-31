#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "drivers/log.h"
#include "drivers/display.h"

extern uint8_t _env_install;
extern uint8_t _env_create_sys;
extern uint8_t _log_write;

static uint8_t res_a, arg_a, arg_b;
static uint16_t arg_hl;

static uint8_t call_noarg(uint16_t fn) {
    arg_hl = fn;
    __asm
        ld hl, (_arg_hl)
        call @tramp
        ld (_res_a), a
        jr @done
    @tramp:
        jp (hl)
    @done:
    __endasm;
    return res_a;
}

static uint8_t create_env(void) {
    __asm
        EXTERN __env_create_sys
        call __env_create_sys
        jr c, @ce_err
        ld (_res_a), a
        jr @ce_ok
    @ce_err:
        ld a, 0xFF
        ld (_res_a), a
    @ce_ok:
    __endasm;
    return res_a;
}

static uint8_t env_seg0(uint8_t env_id) {
    arg_a = env_id;
    __asm
        EXTERN __env_command, __env_handle_to_phys
        push ix
        ld a, (_arg_a)
        ld l, a
        ld h, 0
        ld a, 0x64
        call __env_command
        ld a, 4
        ld hl, 0
        call __env_handle_to_phys
        ld a, e
        ld (_res_a), a
        pop ix
    __endasm;
    return res_a;
}

static uint8_t win2_swap(uint8_t bank) __z88dk_fastcall __naked {
    (void)bank;
    __asm
        EXTERN __mmu_set_page
        ld b, l
        ld a, 2
        call __mmu_set_page
        ld l, a
        ret
    __endasm;
}

/* Крошечная user-mode программа:
 *   Mode 0 (arg_b == 0): вызывает __log_write(LOG_INFO, 0x0130) через RST 20h и выходит
 *   Mode 1 (arg_b == 1): пишет сообщение в 0xE4 через __log_write и делает INT_OFF underflow (0xF9)!
 */
static const uint8_t user_prog[] = {
    0x3E, 0x01,             /* 0100: ld a, LOG_INFO (1) */
    0x21, 0x30, 0x01,       /* 0102: ld hl, 0x0130 */
    0xE7,                   /* 0105: rst 20h -> __log_write */
    0x00, 0x00, 0x00, 0x00, /* 0106..0109: patched with 5-byte RST20 call */
    0x00,
    0x3A, 0x20, 0x01,       /* 010B: ld a, (0x0120) ; mode flag */
    0xB7,                   /* 010E: or a */
    0x28, 0x05,             /* 010F: jr z, 0x0116 (exit) */
    0x01, 0x55, 0xAA,       /* 0111: ld bc, 0xAA55 (маркер регистра для NMI дампа) */
    0xD3, 0xF9,             /* 0114: out (0xF9), a -> USER INT_ON underflow -> NMI! */
    0x3E, 0x00,             /* 0116: ld a, 0 */
    0xC9                    /* 0118: ret -> ENV_EXIT */
};

int main(void) {
    int mode_nmi = 0, mode_user_nmi = 0, mode_ldbb = 0;
    uint8_t env, seg, prev;
    uint16_t c0, c1;
    uint8_t clen = *(uint8_t *)0x0080U;
    char *cmdline = (char *)0x0081U;
    if (clen > 120) clen = 120;
    cmdline[clen] = 0;
    {
        uint8_t k;
        for (k = 0; k < clen; k++) {
            if (cmdline[k] == '-' && cmdline[k + 1] == '-') {
                if (cmdline[k + 2] == 'U') mode_user_nmi = 1;
                else if (cmdline[k + 2] == 'N') mode_nmi = 1;
                else if (cmdline[k + 2] == 'L') mode_ldbb = 1;
            }
        }
    }

    printf("NMITEST: debug port 0xE4 logger & NMI 0066h test\n");

    printf("  [1] log_init\n");
    log_init();
    log_set_level(LOG_WARN);
    log_write(LOG_DEBUG, "filtered debug message");
    log_write(LOG_INFO,  "filtered info message");
    c0 = log_get_count();
    log_set_level(LOG_DEBUG);
    log_write(LOG_INFO, "supervisor log message OK");
    log_write(LOG_WARN, "supervisor warning message OK");
    c1 = log_get_count();
    printf("  [2] count=%u\n", c1);
    printf("  log filter check: before=%u after=%u (%s)\n",
           c0, c1, (c0 == 0 && c1 == 2) ? "OK" : "FAIL");

    /* Запуск user-mode окружения и лог через RST 20h */
    printf("  [3] env_install\n");
    call_noarg((uint16_t)&_env_install);
    env = create_env();
    seg = env_seg0(env);
    prev = win2_swap(seg);
    memcpy((void *)0x8100U, user_prog, sizeof(user_prog));
    /* Вызываем __log_write через слот пользовательского трамплина в 0xFC00 */
    {
        uint16_t slot_addr = (uint16_t)&_log_write;
        *(uint8_t  *)0x8105U = 0xCD; /* CALL slot_addr */
        *(uint16_t *)0x8106U = slot_addr;
        *(uint8_t  *)0x8108U = 0x00;
        *(uint8_t  *)0x8109U = 0x00;
        *(uint8_t  *)0x810AU = 0x00;
        *(uint8_t  *)0x8120U = (uint8_t)mode_user_nmi;
        strcpy((char *)0x8130U, "user-mode log via RST 20h OK");
        win2_swap(prev);
        arg_a = env;

    }

    printf("  [4] before mode check\n");
    if (mode_ldbb) {
        log_write(LOG_WARN, "triggering LD B,B software breakpoint");
        __asm
            ld b, b
        __endasm;
        printf("  LD B,B passed (debugger break disabled)\n");
        return 0;
    }

    if (mode_nmi) {
        log_write(LOG_ERR, "switching to graphics mode and triggering supervisor NMI!");
        display_init();
        display_set_mode(DISPLAY_MODE_M64_320);
        __asm
            ld hl, 0xDEAD
            ld de, 0xBEEF
            ld bc, 0x1234
            out (0xE9), a       ; supervisor INT_ON underflow -> NMI!
        __endasm;
    }

    /* Входим в user-mode окружение */
    arg_a = env;
    __asm
        ld a, (_arg_a)
        ld hl, 0x0100
        ld de, 0
        ld c, 0
        EXTERN __env_user_call
        push ix
        push iy
        call __env_user_call
        pop iy
        pop ix
    __endasm;

    printf("  user-mode RST 20h log count=%u (%s)\n",
           log_get_count(), log_get_count() == 3 ? "OK" : "FAIL");
    printf("=== NMITEST: OK ===\n");
    return 0;
}
