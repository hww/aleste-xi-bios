/* =============================================================================
 * MMUTEST.COM - tests of the MMU HAL (drivers/mmu/mmu.asm)
 * Shaeon (Carlos Palmero), for the AlesteLX core.
 *
 * Every result is checked against the MMU registers read back from the ports,
 * and page mappings against real memory contents:
 *   1. detect, get_sys_ctx
 *   2. sbank_of for all 256 segments
 *   3. seg_to_phys
 *   4. get_context / get_page against the hardware (FA, FC..FF)
 *   5. map_page / set_page with data in two scratch segments
 *   6. lock / unlock nesting and the interrupt flag
 *   7. set_context: switch, "already active" skip, stale tag, restore
 *   8. 600 contexts (tags wrap at 255): every switch still lands
 *
 * Window 1 (4000..7FFF) is used as the test window: the program and its
 * stack must stay below 4000h (they do: the .COM is a few KB) and above
 * 8000h. Scratch segments 40h and 41h (physical D00000..D07FFF) are free in
 * every current memory map.
 * ============================================================================= */
#include "tlib.h"

extern void _mmu_detect;
extern void _mmu_get_context;
extern void _mmu_set_context;
extern void _mmu_map_page;
extern void _mmu_lock;
extern void _mmu_unlock;
extern void _mmu_set_page;
extern void _mmu_get_page;
extern void _mmu_sbank_of;
extern void _mmu_seg_to_phys;
extern void _mmu_is_ctx_active;
extern void _mmu_get_sys_ctx;

#define A_DETECT      ((uint16_t)&_mmu_detect)
#define A_GET_CTX     ((uint16_t)&_mmu_get_context)
#define A_SET_CTX     ((uint16_t)&_mmu_set_context)
#define A_MAP_PAGE    ((uint16_t)&_mmu_map_page)
#define A_LOCK        ((uint16_t)&_mmu_lock)
#define A_UNLOCK      ((uint16_t)&_mmu_unlock)
#define A_SET_PAGE    ((uint16_t)&_mmu_set_page)
#define A_GET_PAGE    ((uint16_t)&_mmu_get_page)
#define A_SBANK_OF    ((uint16_t)&_mmu_sbank_of)
#define A_SEG2PHYS    ((uint16_t)&_mmu_seg_to_phys)
#define A_IS_ACTIVE   ((uint16_t)&_mmu_is_ctx_active)
#define A_SYS_CTX     ((uint16_t)&_mmu_get_sys_ctx)

#define PORT_SUP_SLOT 0xEB     /* mapper v3: the supervisor's set */
#define PORT_WIN0     0xEC
#define PORT_WIN1     0xED
#define SEG_X         0x40
#define SEG_Y         0x41
#define WIN1          ((volatile uint8_t *)0x4000)

typedef struct { uint8_t tag, slot, page[4]; } ctx_t;

static ctx_t cur, cx, cy;
static uint8_t save1[256];

static void lock(void)   { abi_call(A_LOCK); }
static void unlock(void) { abi_call(A_UNLOCK); }

static uint8_t get_page(uint8_t w) { r_a = w; abi_call(A_GET_PAGE); return r_a; }

static uint8_t set_page(uint8_t w, uint8_t bank) {
    r_a = w; r_b = bank; abi_call(A_SET_PAGE); return r_a;
}

static void get_ctx(ctx_t *c) { set_de((uint16_t)c); abi_call(A_GET_CTX); }

static uint8_t set_ctx(ctx_t *c) { set_hl((uint16_t)c); return abi_call(A_SET_CTX); }

static uint8_t is_active(ctx_t *c) { set_hl((uint16_t)c); abi_call(A_IS_ACTIVE); return r_a; }

static void fill(uint8_t seed) {
    uint16_t i;
    for (i = 0; i < 256; i++) WIN1[i] = (uint8_t)(seed + i * 7);
    WIN1[0x3FFF] = seed ^ 0x5A;          /* last byte of the window */
}

static uint8_t same(uint8_t seed) {
    uint16_t i;
    for (i = 0; i < 256; i++)
        if (WIN1[i] != (uint8_t)(seed + i * 7)) return 0;
    return ((volatile uint8_t *)0x7FFF)[0] == (uint8_t)(seed ^ 0x5A);
}

static void t_detect(void) {
    uint16_t p;
    group("detect, get_sys_ctx");
    check(abi_call(A_DETECT) == 0, "detect returns CF=0");
    abi_call(A_SYS_CTX);
    p = r_hl();
    check(r_cy == 0, "get_sys_ctx CF=0");
    check_eq(((uint8_t *)p)[0], 1, "system context tag");
    group_end();
}

static void t_sbank(void) {
    uint16_t s;
    uint8_t bad = 0;
    group("sbank_of, 256 segments");
    for (s = 0; s < 256; s++) {
        r_a = (uint8_t)s;
        if (abi_call(A_SBANK_OF) || r_a != ((s >> 2) & 3)) bad++;
    }
    check_eq(bad, 0, "segments with a wrong S-bank");
    group_end();
}

static void t_phys(void) {
    static const uint8_t segs[] = { 0x00, 0x01, 0x03, 0x40, 0x7F, 0xA5, 0xFF };
    static const uint16_t offs[] = { 0x0000, 0x0001, 0x1234, 0x3FFF };
    uint8_t i, j;
    uint32_t want, got;
    group("seg_to_phys");
    for (i = 0; i < sizeof(segs); i++)
        for (j = 0; j < 4; j++) {
            r_a = segs[i];
            set_hl(offs[j]);
            abi_call(A_SEG2PHYS);
            got = ((uint32_t)r_de() << 16) | r_hl();
            want = 0xC00000UL + (uint32_t)segs[i] * 0x4000UL + offs[j];
            if (got != want) {
                t_fail++;
                printf("    FAIL: seg %02X off %04X -> %02X%04X, want %02X%04X\n",
                       segs[i], offs[j], (uint8_t)(got >> 16), (uint16_t)got,
                       (uint8_t)(want >> 16), (uint16_t)want);
            } else t_pass++;
        }
    group_end();
}

static void t_shadow(void) {
    uint8_t w;
    group("get_context / get_page vs hardware");
    get_ctx(&cur);
    check_eq(cur.slot, inp(PORT_SUP_SLOT), "context slot vs port EB");
    for (w = 0; w < 4; w++) {
        check_eq(cur.page[w], inp(PORT_WIN0 + w), "context page vs port EC+w");
        check_eq(get_page(w), inp(PORT_WIN0 + w), "get_page vs port EC+w");
    }
    r_a = 4;
    check(abi_call(A_GET_PAGE) == 1, "get_page(4) fails");
    group_end();
}

static void t_pages(void) {
    uint8_t old, prev, i;
    uint8_t keep_d, keep_e;
    group("map_page / set_page with data");
    for (i = 0; i < 255; i++) save1[i] = WIN1[i];
    save1[255] = WIN1[255];
    lock();
    old = get_page(1);

    prev = set_page(1, SEG_X);
    check_eq(prev, old, "set_page returns the old bank");
    check_eq(inp(PORT_WIN1), SEG_X, "window 1 -> X (port)");
    fill(0x11);
    prev = set_page(1, SEG_Y);
    check_eq(prev, SEG_X, "set_page returns X");
    fill(0x77);
    check(same(0x77), "Y holds its data");
    set_page(1, SEG_X);
    check(same(0x11), "X kept its data after Y was written");

    r_a = 1; r_b = SEG_Y; r_d = 0xA5; r_e = 0x5A;
    abi_call(A_SET_PAGE);
    keep_d = r_d; keep_e = r_e;
    check(keep_d == 0xA5 && keep_e == 0x5A, "set_page keeps DE");

    r_a = 1; r_b = SEG_X;
    check(abi_call(A_MAP_PAGE) == 0, "map_page CF=0");
    check(same(0x11), "map_page maps X");
    r_a = 4; r_b = SEG_X;
    check(abi_call(A_MAP_PAGE) == 1, "map_page(4) fails");
    r_a = 4; r_b = SEG_X;
    check(abi_call(A_SET_PAGE) == 1, "set_page(4) fails");

    set_page(1, old);
    unlock();
    check_eq(inp(PORT_WIN1), old, "window 1 restored (port)");
    for (i = 0; i < 255; i++) if (WIN1[i] != save1[i]) break;
    check(i == 255 && WIN1[255] == save1[255], "program window content back");
    group_end();
}

static void t_lock(void) {
    group("lock / unlock and IFF");
    cpu_ei();
    lock();
    check(!iff_on(), "lock disables interrupts");
    lock();
    unlock();
    check(!iff_on(), "nested unlock keeps them off");
    unlock();
    check(iff_on(), "last unlock re-enables them");
    unlock();
    check(iff_on(), "extra unlock does nothing");

    cpu_di();
    lock();
    unlock();
    check(!iff_on(), "lock/unlock with DI leaves them off");
    cpu_ei();
    group_end();
}

static void t_context(void) {
    uint8_t tag;
    group("set_context, skip, stale tag, restore");
    lock();
    get_ctx(&cur);
    cx = cur; cx.tag = 0; cx.page[1] = SEG_X;
    cy = cur; cy.tag = 0; cy.page[1] = SEG_Y;

    check(set_ctx(&cx) == 0, "set_context(X) CF=0");
    check_eq(inp(PORT_WIN1), SEG_X, "window 1 = X after set_context");
    check(cx.tag >= 2, "set_context assigned a tag");
    check(is_active(&cx) == 1, "X is active");
    check(same(0x11), "X data visible");

    tag = cx.tag;
    check(set_ctx(&cx) == 0, "set_context(X) again");
    check_eq(cx.tag, tag, "tag unchanged when skipped");
    check_eq(inp(PORT_WIN1), SEG_X, "still X");

    /* stale tag: same tag as the active context, different page */
    cy.tag = cx.tag;
    check(is_active(&cy) == 0, "context with active tag but other page is not active");
    set_ctx(&cy);
    check_eq(inp(PORT_WIN1), SEG_Y, "stale tag still switches to Y");
    check(same(0x77), "Y data visible");

    /* the map changed outside the HAL: the HAL must notice */
    outp(PORT_WIN1, SEG_X);                                  /* mapper v3: one register per window */
    check_eq(get_page(1), SEG_X, "get_page sees a direct OUT");
    check(is_active(&cy) == 0, "Y no longer active after a direct OUT");

    cur.tag = 0;
    set_ctx(&cur);
    unlock();
    check_eq(inp(PORT_WIN1), cur.page[1], "original map restored");
    group_end();
}

static void t_wrap(void) {
    uint16_t n;
    uint8_t bad = 0;
    group("600 contexts, tags wrap");
    lock();
    get_ctx(&cur);
    cx = cur; cx.page[1] = SEG_X; cx.tag = 0;
    cy = cur; cy.page[1] = SEG_Y; cy.tag = 0;
    set_ctx(&cy);                       /* Y keeps this tag from now on */
    for (n = 0; n < 600; n++) {
        cx.tag = 0;                     /* a new tag every time */
        set_ctx(&cx);
        if (inp(PORT_WIN1) != SEG_X) bad++;
        set_ctx(&cy);                   /* old tag: may equal X's after a wrap */
        if (inp(PORT_WIN1) != SEG_Y) bad++;
    }
    cur.tag = 0;
    set_ctx(&cur);
    unlock();
    check_eq(bad, 0, "switches that did not land");
    group_end();
}

int main(void) {
    printf("=== MMUTEST: MMU HAL ===\n");
    t_detect();
    t_sbank();
    t_phys();
    t_shadow();
    t_pages();
    t_lock();
    t_context();
    t_wrap();
    return t_summary("MMUTEST");
}
