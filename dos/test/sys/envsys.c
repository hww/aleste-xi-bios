/* =============================================================================
 * ENVSYS.COM - syscalls through the real gate, from user mode
 *
 * Makes an environment (__env_create_sys), copies envsys_u.asm to 0100h of
 * its page 0 and runs it with __env_enter_user. That program calls the
 * kernel with CALL ENV_GATE (FFFBh: OUT (F2h),A, accepted only there by the
 * GATE register, mapper v3) and the exit on RET, and logs
 * A, F, B, C, D, E, H, L after each call in its own memory; ENV_EXIT brings
 * it back here with the exit code. Then this side checks:
 *
 *   1. enter_user / ENV_EXIT: exit code, CF, cur_id back to 0, our map,
 *      GATE, our 0038h and our interrupt state back, all the env's memory
 *      released
 *   2. the log: ENV_CUR, unknown function, SEG_ALLOC, SEG_QUERY, PUT_PAGE,
 *      GET_PAGE, SEG_RANGE_COPY (0x15) between a handle and the pool,
 *      UNPUT_PAGE, the refusals (pages 0 and 3 pinned: code, gate and
 *      stack; page 4), MEM_INFO, SEG_FREE and its refusals
 *   3. 50000 null calls with interrupts on (the VBlank line on during the
 *      run): none fails, IX and IY kept, interrupts still on, and
 *      interrupts were taken in user mode
 *
 * Shaeon (Carlos Palmero), for the AlesteLX core.
 * ============================================================================= */
#include <string.h>
#include "tlib.h"

extern void _env_install;
extern void _env_command;
extern void _env_create_sys;
extern void _env_handle_to_phys;
extern void _env_enter_user;
extern void _env_cur_id;
extern void _mmu_mgr_install;
extern void _mmu_mgr_stats;
extern void _mmu_set_page;
extern uint16_t _env_uirq;
extern void _display_mode_info;
extern uint8_t upay[], upay_end[];

#define A_INSTALL   ((uint16_t)&_env_install)
#define A_COMMAND   ((uint16_t)&_env_command)
#define A_CREATE    ((uint16_t)&_env_create_sys)
#define A_H2P       ((uint16_t)&_env_handle_to_phys)
#define A_ENTER     ((uint16_t)&_env_enter_user)
#define A_CUR       ((uint16_t)&_env_cur_id)
#define A_MGR_INST  ((uint16_t)&_mmu_mgr_install)
#define A_STATS     ((uint16_t)&_mmu_mgr_stats)
#define A_SET_PAGE  ((uint16_t)&_mmu_set_page)

#define ERR_NOT_SUPPORTED 0x01
#define ERR_INVALID_PARAM 0x02
#define ERR_PINNED        0x16
#define ERR_SELF_UNMAP    0x17
#define ERR_NOT_OWNER     0x18
#define CMD_SELECT        0x64
#define EXIT_CODE         0x5A
#define NLOG              25
#define WIN2 ((volatile uint8_t *)0x8000)

static uint16_t free_segs(void) { abi_call(A_STATS); return r_hl(); }
static uint8_t cur_id(void) { abi_call(A_CUR); return r_a; }

static uint8_t select_env(uint8_t id) {
    r_a = CMD_SELECT; r_h = 0; r_l = id;
    return abi_call(A_COMMAND);
}

static uint8_t set_page(uint8_t w, uint8_t bank) {
    r_a = w; r_b = bank; abi_call(A_SET_PAGE); return r_a;
}

static uint32_t h2phys(uint8_t h) {
    r_a = h; set_hl(0);
    if (abi_call(A_H2P)) return 0;
    return ((uint32_t)r_de() << 16) | r_hl();
}

static uint8_t h2seg(uint8_t h) {
    uint32_t p = h2phys(h);
    if (!p) return 0;
    return (uint8_t)((p >> 14) & 0xFF);
}

typedef struct { uint8_t a, f, b, c, d, e, h, l; } logent_t;
static logent_t lg[NLOG + 1];
static uint8_t minfo[10];
static uint8_t dinfo[6];
static uint8_t id, seg[4], ex_a, ex_cy, bank0[4], bank1[4], iff1, mmio, vbl;
static uint16_t gate0, gate1, vec0, vec1;
static uint16_t free0, free1, irq0, irq1, plen;
static uint16_t rst0, rst1, rst_src;                /* MMU v4b */
static uint8_t depth_s, depth_u, xstat;

static uint32_t pool0_phys;

static void win2_write(uint8_t bank, uint16_t off, const void *src, uint16_t len) {
    uint8_t prev = set_page(2, bank);
    if (src) memcpy((void *)(0x8000 + off), src, len);
    else memset((void *)(0x8000 + off), 0, len);
    set_page(2, prev);
}

static void win2_fill_ee(uint8_t bank, uint16_t off, uint16_t len) {
    uint8_t prev = set_page(2, bank);
    memset((void *)(0x8000 + off), 0xEE, len);
    set_page(2, prev);
}

static void win2_read(uint8_t bank, uint16_t off, void *dst, uint16_t len) {
    uint8_t prev = set_page(2, bank);
    memcpy(dst, (void *)(0x8000 + off), len);
    set_page(2, prev);
}

#define CF(n) (lg[n].f & 1)

static void t_run(void) {
    uint8_t i, prev;
    group("enter_user and ENV_EXIT");
    abi_call(A_MGR_INST);
    abi_call(A_INSTALL);
    free0 = free_segs();
    check(abi_call(A_CREATE) == 0, "create_sys");
    id = r_a;
    check(select_env(id) == 0, "select");
    pool0_phys = h2phys(4);
    for (i = 0; i < 4; i++) seg[i] = h2seg(4 + i);
    check(seg[0] && seg[3] == seg[0] + 3, "pool: 4 segments in a row");
    printf("  env %u, pool %02X..%02X, program %u bytes\n", id, seg[0], seg[3],
           (uint16_t)(upay_end - upay));
    /* the program at 0100h of its page 0, the log area cleared */
    plen = (uint16_t)(upay_end - upay);
    (void)prev;
    win2_write(seg[0], 0x0000, NULL, 0x80);
    win2_write(seg[0], 0x0100, upay, plen);
    win2_fill_ee(seg[0], 0x3000, (NLOG + 1) * 8);
    win2_fill_ee(seg[0], 0x3800, 10);
    for (i = 0; i < 4; i++) bank0[i] = inp(0xEC + i);
    gate0 = inp(0xE2) | (inp(0xE3) << 8);
    vec0 = *(volatile uint16_t *)0x0039;
    rst0 = *(volatile uint16_t *)0x0021;
    irq0 = _env_uirq;
    /* the VBlank line of the PIC on, so that interrupts come often (as
       SYSTEST with VBLANK = 1); LX-DOS only has the keyboard line on */
    mmio = inp(0xEA);
    outp(0xEA, 0);
    vbl = inp(0x09) & 0x04;
    outp(0x00, 0x22);
    outp(0xEA, mmio);
    r_h = 0x01; r_l = 0x00;
    ex_cy = abi_call(A_ENTER);
    ex_a = r_a;
    outp(0xEA, 0);
    if (!vbl) outp(0x00, 0x32);
    outp(0xEA, mmio);
    iff1 = iff_on();
    for (i = 0; i < 4; i++) bank1[i] = inp(0xEC + i);
    gate1 = inp(0xE2) | (inp(0xE3) << 8);
    vec1 = *(volatile uint16_t *)0x0039;
    rst1 = *(volatile uint16_t *)0x0021;
    rst_src = inp(0xE0) | (inp(0xE1) << 8);
    depth_s = inp(0xE8);
    depth_u = inp(0xF8);
    xstat = inp(0xF1);
    irq1 = _env_uirq;
    free1 = free_segs();
    check(!ex_cy && ex_a == EXIT_CODE, "exit code 5Ah, CF = 0");
    check_eq(cur_id(), 0, "cur_id back to 0 (the parent)");
    check(bank1[0] == bank0[0] && bank1[1] == bank0[1] && bank1[2] == bank0[2] &&
          bank1[3] == bank0[3], "our map untouched");
    check(gate1 == gate0 && vec1 == vec0, "GATE and our 0038h back");
    check(rst1 == rst0, "our 0020h back (RST 20h hook)");
    check(depth_s == 0 && depth_u == 0, "MMU v4b: INT_OFF depths back to 0");
    check(!(xstat & 0x08), "MMU v4b: no depth_error");
    check(iff1, "our interrupts on again");
    check_eq(free1, free0, "all its memory released");
    /* the log and MEM_INFO's buffer, from its page 0 (released, not reused) */
    win2_read(seg[0], 0x3000, lg, sizeof(lg));
    win2_read(seg[0], 0x3800, minfo, 10);
    win2_read(seg[0], 0x3810, dinfo, 6);
    /* the record is free: the same id comes back */
    check(abi_call(A_CREATE) == 0 && r_a == id, "its record is free again");
    abi_call(A_INSTALL);
    abi_call(A_MGR_INST);
    group_end();
}

static void t_log(void) {
    uint8_t h1 = lg[2].a;
    group("syscalls from user mode (log)");
    check(!CF(0) && lg[0].a == id, "0 ENV_CUR: its id");
    check(CF(1) && lg[1].a == ERR_NOT_SUPPORTED, "1 unknown function: refused");
    check(!CF(2) && h1 == 1, "2 SEG_ALLOC: handle 1");
    check(!CF(3) && lg[3].c == 0x80 && lg[3].d == 0 && lg[3].b >= 1 && lg[3].b <= 4,
          "3 SEG_QUERY: owned, single, S-bank");
    check(!CF(4), "4 PUT_PAGE 1 <- handle 1");
    check(!CF(5) && lg[5].b == h1, "5 GET_PAGE 1 = handle 1");
    check(!CF(6) && lg[6].a >= 1, "6 SEG_RANGE_COPY (0x15)");
    check(!CF(7), "7 PUT_PAGE 1 <- handle 7");
    check_eq(lg[8].a, 0, "8 the copy, seen through page 1: bytes wrong");
    check(!CF(9), "9 UNPUT_PAGE 1");
    check(!CF(10) && lg[10].b == 5, "10 GET_PAGE 1 = pool handle 5 again");
    check(CF(11) && lg[11].a == ERR_PINNED, "11 PUT_PAGE 0: pinned");
    check(CF(12) && lg[12].a == ERR_PINNED, "12 PUT_PAGE 3 (gate and stack): pinned");
    check(CF(13) && lg[13].a == ERR_INVALID_PARAM, "13 PUT_PAGE 4: refused");
    check(!CF(14) && (minfo[0] | minfo[1]) != 0 && minfo[0] != 0xEE, "14 MEM_INFO: filled in");
    check(!CF(15), "15 SEG_FREE handle 1");
    check(CF(16) && lg[16].a == ERR_NOT_OWNER, "16 SEG_FREE handle 1 again: refused");
    check(CF(17) && lg[17].a == ERR_NOT_OWNER, "17 SEG_FREE pool part: refused");
    group_end();

    group("50000 null calls, interrupts on");
    check_eq(lg[18].a, 0, "calls that failed");
    check_eq(((uint16_t)lg[18].h << 8) | lg[18].l, 0xA55A, "IY kept");
    check(lg[18].d & 0x04, "interrupts still on in user mode");
    check(lg[19].a == 0x3C && (lg[19].f & 1) && lg[19].b == 0x12 && lg[19].c == 0x34 &&
          lg[19].d == 0x56 && lg[19].e == 0x78 && lg[19].h == 0x9A && lg[19].l == 0xBC,
          "19 RST 20h: back, registers kept");
    check_eq(rst_src, (uint16_t)&_display_mode_info + 1, "RST_SRC = user trampoline slot + 1");
    check(!CF(21) && lg[21].a == 9, "21 user trampoline: __display_mode_count == 9");
    check(!CF(22) && (dinfo[0] | (dinfo[1] << 8)) == 640 && (dinfo[2] | (dinfo[3] << 8)) == 200 && dinfo[4] == 1,
          "22 user OVL + drv_to_caller: mode 0 = 640x200x1");
    printf("  mode0: cf=%u a=%u w=%u h=%u bpp=%u\n", CF(22), lg[22].a, dinfo[0]|(dinfo[1]<<8), dinfo[2]|(dinfo[3]<<8), dinfo[4]);
    check(lg[23].a == 0xB5, "23 MMU v4c: RST 20h with F0h bit 5 = 0 runs our own 0020h");
    check((lg[23].c & 0x21) == 0, "23 F0h: bit 5 off, still in user mode");
    check(lg[24].a == 0xEE && lg[24].f == 0xEE, "ENV_EXIT did not come back");
    check(irq1 != irq0, "interrupts taken in user mode");
    printf("  interrupts in user mode: %u\n", irq1 - irq0);
    group_end();
}

int main(void) {
    printf("ENVSYS: syscalls from user mode (OUT (F2h),A, exit on RET)\n");
    t_run();
    t_log();
    return t_summary("ENVSYS");
}
