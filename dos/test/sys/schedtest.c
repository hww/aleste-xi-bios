#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define T_SIZE              32
#define EV_MSG              1
#define SCHED_CMD_EXIT      0x70
#define SCHED_CMD_SCHEDULE  0x71
#define SCHED_CMD_ALLOC_TCB 0x72
#define SCHED_CMD_SET_PRIO      0x73
#define SCHED_CMD_START_PREEMPT 0x74
#define SCHED_CMD_STOP_PREEMPT  0x75

static uint8_t *tcb0;
static uint8_t *tcb1;
static uint8_t task1_stk[256];
static volatile uint8_t trace_step = 0;
static volatile uint16_t preempt_hits = 0;
static volatile uint16_t got_arg = 0;
static volatile uint8_t got_mask = 0;
static volatile uint8_t arg_a, arg_d, arg_e, res_a;
static volatile uint16_t arg_hl, arg_ix, res_hl;
static int checks = 0, failed = 0;

static void check(int cond, const char *msg) {
    checks++;
    if (!cond) {
        failed++;
        printf("  FAIL: %s\n", msg);
    }
}

static uint8_t call_sched_detect(void) {
    __asm
        EXTERN __sched_detect
        call __sched_detect
        ld (_res_a), a
    __endasm;
    return res_a;
}

static uint8_t call_sched_install(void) {
    __asm
        EXTERN __sched_install
        call __sched_install
        jr c, inst_err
        xor a
    inst_err:
        ld (_res_a), a
    __endasm;
    return res_a;
}

static uint16_t call_sched_cmd_hl(uint8_t cmd, uint8_t d_arg, uint8_t e_arg) {
    arg_a = cmd;
    arg_d = d_arg;
    arg_e = e_arg;
    __asm
        EXTERN __sched_command
        ld a, (_arg_d)
        ld d, a
        ld a, (_arg_e)
        ld e, a
        ld a, (_arg_a)
        call __sched_command
        jr c, cmd_hl_err
        ld (_res_hl), hl
        jp cmd_hl_done
    cmd_hl_err:
        ld hl, 0
        ld (_res_hl), hl
    cmd_hl_done:
    __endasm;
    return res_hl;
}

static uint8_t call_sched_create(void *tcb, void (*entry)(void)) {
    arg_ix = (uint16_t)tcb;
    arg_hl = (uint16_t)entry;
    __asm
        EXTERN __sched_create
        push ix
        ld ix, (_arg_ix)
        ld de, (_arg_hl)
        call __sched_create
        jr c, crt_err
        xor a
    crt_err:
        ld (_res_a), a
        pop ix
    __endasm;
    return res_a;
}

static void call_sched_yield(void) {
    __asm
        EXTERN __sched_yield
        call __sched_yield
    __endasm;
}

static uint16_t call_sched_wait(uint8_t mask) {
    arg_a = mask;
    __asm
        EXTERN __sched_wait
        ld a, (_arg_a)
        ld l, a
        call __sched_wait
        ld (_got_mask), a
        ld (_res_hl), hl
    __endasm;
    return res_hl;
}

static uint8_t call_sched_send(uint8_t dst, uint8_t ev, uint16_t arg) {
    arg_d = dst;
    arg_e = ev;
    arg_hl = arg;
    __asm
        EXTERN __sched_send
        ld a, (_arg_d)
        ld d, a
        ld a, (_arg_e)
        ld e, a
        ld hl, (_arg_hl)
        call __sched_send
        jr c, snd_err
        xor a
    snd_err:
        ld (_res_a), a
    __endasm;
    return res_a;
}

static uint16_t call_timer_count(void) {
    __asm
        EXTERN __timer_get_count
        call __timer_get_count
        ld (_res_hl), hl
    __endasm;
    return res_hl;
}

static void task1_entry(void) {
    __asm
        ld sp, _task1_stk + 256
    __endasm;
    trace_step = 2;
    /* Lower task 1 priority (3 -> 1) below task 0 (prio 2) and yield back */
    call_sched_cmd_hl(SCHED_CMD_SET_PRIO, 1, 1);
    call_sched_yield();
    /* Resumed when task 0 blocks in sched_wait(EV_MSG): send message 0x1234 */
    trace_step = 3;
    call_sched_send(0, EV_MSG, 0x1234);
    for (;;) {
        preempt_hits++;
    }
}

int main(void) {
    uint8_t r;

    printf("SCHEDTEST: task switching & event queue\n");

    r = call_sched_detect();
    check(r == 1, "sched_detect() == 1");

    r = call_sched_install();
    check(r == 0, "sched_install() == 0");

    r = call_sched_send(0, 8, 0x55AA);
    check(r != 0, "sched_send(ev=8) rejects invalid event");

    tcb0 = (uint8_t *)call_sched_cmd_hl(SCHED_CMD_ALLOC_TCB, 0, 0);
    tcb1 = (uint8_t *)call_sched_cmd_hl(SCHED_CMD_ALLOC_TCB, 0, 0);
    check(tcb0 != NULL && tcb1 != NULL && tcb1 == tcb0 + T_SIZE, "allocated TCB 0 and TCB 1");

    if (tcb0 && tcb1) {
        call_sched_cmd_hl(SCHED_CMD_SET_PRIO, 0, 2);
        call_sched_cmd_hl(SCHED_CMD_SET_PRIO, 1, 3);

        r = call_sched_create(tcb1, task1_entry);
        check(r == 0, "sched_create(task1) == 0");

        trace_step = 1;
        call_sched_yield();
        check(trace_step == 2, "yield switched to higher-priority task 1 and returned");

        got_arg = call_sched_wait(1 << EV_MSG);
        check(trace_step == 3, "sched_wait blocked task 0 and resumed task 1");
        check(got_mask == (1 << EV_MSG) && got_arg == 0x1234, "received event EV_MSG with arg 0x1234");
    }

    /* Test timer-driven preemption: both tasks prio 2, task 1 spins without yield! */
    call_sched_cmd_hl(SCHED_CMD_SET_PRIO, 0, 2);
    call_sched_cmd_hl(SCHED_CMD_SET_PRIO, 1, 2);
    preempt_hits = 0;
    call_sched_cmd_hl(SCHED_CMD_START_PREEMPT, 0x00, 0xC8); /* DE = 5000 us (5 ms) */
    __asm
        ei
    __endasm;
    {
        uint16_t spin;
        for (spin = 0; spin < 60000U; spin++) {
            if (preempt_hits > 0) break;
        }
    }
    call_sched_cmd_hl(SCHED_CMD_STOP_PREEMPT, 0, 0);
    check(preempt_hits > 0, "timer IRQ preempted spinning task 1 without explicit yield");

    call_sched_cmd_hl(SCHED_CMD_STOP_PREEMPT, 0, 0);
    r = call_sched_install();
    check(r == 0, "sched_install() clean teardown");

    printf("=== SCHEDTEST: %d checks, %d failed: %s ===\n",
           checks, failed, failed == 0 ? "OK" : "FAIL");
    return failed ? 1 : 0;
}
