/* multitsk.c - Two isolated user environments + screens under preemptive scheduler */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "drivers/gpu.h"
#include "drivers/display.h"
#include "drivers/dma.h"
#include "drivers/screen.h"
#include "drivers/mmu.h"

extern void _env_install;
extern void _env_create_sys;
extern void _env_handle_to_phys;
extern void _sched_install;
extern void _sched_command;
extern void _sched_create;
extern void _sched_yield;
extern uint8_t mt_upay[], mt_upay_end[];

#define SCHED_CMD_ALLOC_TCB     0x72
#define SCHED_CMD_SET_PRIO      0x73
#define SCHED_CMD_START_PREEMPT 0x74
#define SCHED_CMD_STOP_PREEMPT  0x75
#define SCHED_CMD_BIND_ENV      0x76

static uint8_t res_a, arg_a, arg_b, arg_d, arg_e, arg_l;
static uint16_t res_hl, arg_ix, arg_de;
static int checks = 0, failed = 0;

static void check(int cond, const char *msg) {
    checks++;
    if (!cond) {
        failed++;
        printf("  FAIL: %s\n", msg);
    }
}

static uint8_t call_noarg(uint16_t fn) {
    arg_ix = fn;
    __asm
        push ix
        ld ix, (_arg_ix)
        ld de, na_ret
        push de
        jp (ix)
    na_ret:
        jr c, na_err
        xor a
    na_err:
        ld (_res_a), a
        pop ix
    __endasm;
    return res_a;
}

static uint8_t create_env(void) {
    __asm
        EXTERN __env_create_sys
        call __env_create_sys
        jr c, ce_err
        ld (_res_a), a
        jp ce_done
    ce_err:
        xor a
        ld (_res_a), a
    ce_done:
    __endasm;
    return res_a;
}

static uint8_t env_seg0(uint8_t env_id) {
    arg_l = env_id;
    __asm
        EXTERN __env_command, __env_handle_to_phys
        push ix
        ld a, (_arg_l)
        ld l, a
        ld h, 0
        ld a, 0x64
        call __env_command
        ld a, 4
        ld hl, 0
        call __env_handle_to_phys
        ld a, e
        ld (_res_a), a
        ld a, h
        ld (_arg_b), a
        pop ix
    __endasm;
    return (uint8_t)(((res_a & 0x3F) << 2) | (arg_b >> 6));
}

static uint16_t sched_cmd(uint8_t cmd, uint8_t d, uint8_t e, uint8_t l) {
    arg_a = cmd; arg_d = d; arg_e = e; arg_l = l;
    __asm
        EXTERN __sched_command
        push ix
        ld a, (_arg_d)
        ld d, a
        ld a, (_arg_e)
        ld e, a
        ld a, (_arg_l)
        ld l, a
        ld a, (_arg_a)
        call __sched_command
        jr c, sc_err
        ld (_res_hl), hl
        jp sc_done
    sc_err:
        ld hl, 0
        ld (_res_hl), hl
    sc_done:
        pop ix
    __endasm;
    return res_hl;
}

static uint8_t sched_create(uint16_t tcb, uint16_t entry) {
    arg_ix = tcb; arg_de = entry;
    __asm
        EXTERN __sched_create
        push ix
        ld ix, (_arg_ix)
        ld de, (_arg_de)
        call __sched_create
        jr c, scr_err
        xor a
    scr_err:
        ld (_res_a), a
        pop ix
    __endasm;
    return res_a;
}

static uint8_t set_win2(uint8_t bank) {
    arg_b = bank;
    __asm
        EXTERN __mmu_set_page
        ld a, (_arg_b)
        ld b, a
        ld a, 2
        call __mmu_set_page
        ld (_res_a), a
    __endasm;
    return res_a;
}

static void win2_write(uint8_t bank, uint16_t off, const void *src, uint16_t len) {
    uint8_t prev = set_win2(bank);
    if (src) memcpy((void *)(0x8000 + off), src, len);
    else memset((void *)(0x8000 + off), 0, len);
    set_win2(prev);
}

static void win2_read(uint8_t bank, uint16_t off, void *dst, uint16_t len) {
    uint8_t prev = set_win2(bank);
    memcpy(dst, (void *)(0x8000 + off), len);
    set_win2(prev);
}

int main(void) {
    uint8_t env1, env2, seg1, seg2, s0, s1;
    uint16_t tcb0, tcb1, tcb2, plen;
    uint8_t st1[6], st2[6];
    uint16_t cnt1, cnt2;

    printf("MULTITSK: 2 isolated user envs + screens under preemptive sched\n");

    __asm
        di
    __endasm;
    check(call_noarg((uint16_t)&_env_install) == 0, "env_install() == 0");
    check(call_noarg((uint16_t)&_sched_install) == 0, "sched_install() == 0");

    scr_deinit();
    gpu_init();
    display_init();
    check(scr_init() == 0, "scr_init() == 0");

    s0 = scr_open(DISPLAY_MODE_M16_640, 0, 0);
    s1 = scr_open(DISPLAY_MODE_M64_320, 0, 0);
    check(s0 != 0xFF && s1 != 0xFF && s0 != s1, "opened 2 virtual screens (s0, s1)");

    env1 = create_env();
    env2 = create_env();
    check(env1 >= 2 && env2 >= 2 && env1 != env2, "created 2 isolated environments");

    seg1 = env_seg0(env1);
    seg2 = env_seg0(env2);
    check(seg1 != 0 && seg2 != 0 && seg1 != seg2, "distinct physical memory pools");

    plen = (uint16_t)(mt_upay_end - mt_upay);
    win2_write(seg1, 0x0100, mt_upay, plen);
    win2_write(seg1, 0x3000, NULL, 16);
    win2_write(seg1, 0x3001, &s0, 1);

    win2_write(seg2, 0x0100, mt_upay, plen);
    win2_write(seg2, 0x3000, NULL, 16);
    win2_write(seg2, 0x3001, &s1, 1);

    tcb0 = sched_cmd(SCHED_CMD_ALLOC_TCB, 0, 0, 0);
    tcb1 = sched_cmd(SCHED_CMD_ALLOC_TCB, 0, 0, 0);
    tcb2 = sched_cmd(SCHED_CMD_ALLOC_TCB, 0, 0, 0);
    printf("  tcbs: %04X %04X %04X\n", tcb0, tcb1, tcb2);
    check(tcb0 && tcb1 && tcb2, "allocated TCB 0, 1, 2");

    sched_cmd(SCHED_CMD_BIND_ENV, 1, env1, s0);
    sched_cmd(SCHED_CMD_BIND_ENV, 2, env2, s1);

    sched_cmd(SCHED_CMD_SET_PRIO, 0, 2, 0);
    sched_cmd(SCHED_CMD_SET_PRIO, 1, 2, 0);
    sched_cmd(SCHED_CMD_SET_PRIO, 2, 2, 0);

    check(sched_create(tcb1, 0x0100) == 0, "sched_create(task1 -> env1:0100h)");
    check(sched_create(tcb2, 0x0100) == 0, "sched_create(task2 -> env2:0100h)");

    scr_activate(s0);
    check(scr_active_id() == s0, "screen s0 active");

    sched_cmd(SCHED_CMD_START_PREEMPT, 0x13, 0x88, 0);
    __asm
        ei
    __endasm;
    {
        volatile uint16_t spin;
        for (spin = 0; spin < 20000U; spin++) ;
        scr_activate(s1);
        check(scr_active_id() == s1, "switched active screen to s1");
        for (spin = 0; spin < 20000U; spin++) ;
    }

    scr_activate(s0);
    sched_cmd(SCHED_CMD_STOP_PREEMPT, 0, 0, 0);
    __asm
        di
    __endasm;

    win2_read(seg1, 0x3000, st1, 6);
    win2_read(seg2, 0x3000, st2, 6);
    cnt1 = st1[2] | ((uint16_t)st1[3] << 8);
    cnt2 = st2[2] | ((uint16_t)st2[3] << 8);

    call_noarg((uint16_t)&_sched_install);
    call_noarg((uint16_t)&_env_install);
    scr_close(s1);
    scr_close(s0);
    scr_deinit();
    display_set_mode(DISPLAY_MODE_M16_640);
    display_pal_set(0, 0x000);
    display_pal_set(1, 0xFFF);
    display_deinit();

    printf("  task1: env=%u (want %u) scr=%u cnt=%u rst20=%u\n", st1[0], env1, st1[1], cnt1, st1[4]);
    printf("  task2: env=%u (want %u) scr=%u cnt=%u rst20=%u\n", st2[0], env2, st2[1], cnt2, st2[4]);

    check(st1[0] == env1 && st2[0] == env2, "each user task ran in its own isolated env_id");
    check(st1[4] == 1 && st2[4] == 1, "both user tasks executed RST 20h driver calls");
    check(cnt1 > 0 && cnt2 > 0, "both user tasks ran concurrently under timer preemption");

    printf("=== MULTITSK: %d checks, %d failed: %s ===\n",
           checks, failed, failed == 0 ? "OK" : "FAIL");
    return failed ? 1 : 0;
}
