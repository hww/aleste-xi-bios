/* =============================================================================
 * MEMTEST.COM - tests of the slot 3 allocator (drivers/mmu/mmu_mem.asm)
 * Shaeon (Carlos Palmero), for the AlesteLX core.
 *
 *   1. install: free count, reserved segments, per S-bank counters
 *   2. alloc_seg until exhaustion: unique, never reserved, S-bank right
 *   3. release: owner check, then everything back
 *   4. hints: STRICT and AVOID for each S-bank, STRICT exhaustion
 *   5. partly used blocks are filled first
 *   6. alloc_block: alignment, S-bank, the four segments busy, exhaustion
 *   7. fragmentation: no free block left, single segments still available
 *   8. retain / release reference counts
 *   9. compat API (alloc / free / stats)
 *  10. owner recorded per segment (checked through release)
 *
 * The allocator state is reset with install at the start and at the end.
 * ============================================================================= */
#include "tlib.h"

extern void _mmu_mgr_install;
extern void _mmu_mgr_command;
extern void _mmu_mgr_alloc;
extern void _mmu_mgr_free;
extern void _mmu_mgr_stats;
extern void _mmu_mgr_alloc_seg;
extern void _mmu_mgr_alloc_block;
extern void _mmu_mgr_retain_seg;
extern void _mmu_mgr_release_seg;

#define A_INSTALL   ((uint16_t)&_mmu_mgr_install)
#define A_COMMAND   ((uint16_t)&_mmu_mgr_command)
#define A_ALLOC     ((uint16_t)&_mmu_mgr_alloc)
#define A_FREE      ((uint16_t)&_mmu_mgr_free)
#define A_STATS     ((uint16_t)&_mmu_mgr_stats)
#define A_ASEG      ((uint16_t)&_mmu_mgr_alloc_seg)
#define A_ABLK      ((uint16_t)&_mmu_mgr_alloc_block)
#define A_RETAIN    ((uint16_t)&_mmu_mgr_retain_seg)
#define A_RELEASE   ((uint16_t)&_mmu_mgr_release_seg)

#define CMD_INFO    0x62
#define AVOID       0x40
#define STRICT      0x80
#define ERR_NO_MEMORY 0x10      /* inc/bios/errors.inc */
#define ERR_NO_SBANK  0x14
#define ERR_NOT_OWNER 0x18
#define OWNER_A     5
#define OWNER_B     6

static const uint8_t reserved_tab[] = { 0x00, 0x03, 0x08, 0x0F, 0x10, 0x1B, 0xB0, 0xB3,
                                        0xC0, 0xC3, 0xD0, 0xD3, 0xE8, 0xEF,
                                        0xF4, 0xF7, 0xFC, 0xFF };

static uint8_t is_reserved(uint8_t s) {
    uint8_t i;
    for (i = 0; i < sizeof(reserved_tab); i += 2)
        if (s >= reserved_tab[i] && s <= reserved_tab[i + 1]) return 1;
    return 0;
}

static uint8_t used[32];                  /* bitmap of segments we hold */
static uint8_t list[256];
static uint16_t n_list;
static uint8_t info[10];

static uint8_t bit_get(uint8_t s) { return (used[s >> 3] >> (s & 7)) & 1; }
static void bit_set(uint8_t s) { used[s >> 3] |= (uint8_t)(1 << (s & 7)); }
static void bits_clear(void) { uint8_t i; for (i = 0; i < 32; i++) used[i] = 0; }

static void install(void) { abi_call(A_INSTALL); }
static uint16_t free_segs(void) { abi_call(A_STATS); return r_hl(); }

static void get_info(void) {
    set_hl((uint16_t)info);
    r_a = CMD_INFO;
    abi_call(A_COMMAND);
}

/* returns segment, or 0xFF00 | error */
static uint16_t aseg(uint8_t hint, uint8_t owner) {
    r_b = hint; r_c = owner;
    if (abi_call(A_ASEG)) return 0xFF00 | r_a;
    return r_a;
}

static uint16_t ablk(uint8_t hint, uint8_t owner) {
    r_b = hint; r_c = owner;
    if (abi_call(A_ABLK)) return 0xFF00 | r_a;
    return r_a;
}

static uint16_t release(uint8_t seg, uint8_t owner) {
    r_a = seg; r_c = owner;
    if (abi_call(A_RELEASE)) return 0xFF00 | r_a;
    return 0;
}

static uint16_t retain(uint8_t seg) {
    r_a = seg;
    if (abi_call(A_RETAIN)) return 0xFF00 | r_a;
    return 0;
}

static uint16_t n_reserved, n_free0;
static uint16_t bank_free0[4];

static void t_install(void) {
    uint16_t s;
    uint8_t b;
    group("install: counters");
    install();
    n_reserved = 0;
    for (b = 0; b < 4; b++) bank_free0[b] = 0;
    for (s = 0; s < 256; s++) {
        if (is_reserved((uint8_t)s)) n_reserved++;
        else bank_free0[(s >> 2) & 3]++;
    }
    n_free0 = free_segs();
    check_eq(n_free0, 256 - n_reserved, "free segments after install");
    get_info();
    check(r_cy == 0, "CMD_INFO CF=0");
    check_eq(info[0] | ((uint16_t)info[1] << 8), n_free0, "CMD_INFO free count");
    for (b = 0; b < 4; b++)
        check_eq(info[2 + b], bank_free0[b], "free segments per S-bank");
    group_end();
}

static void t_exhaust(void) {
    uint16_t r;
    uint8_t s, dup = 0, resv = 0, sb = 0;
    group("alloc_seg until exhaustion");
    bits_clear();
    n_list = 0;
    for (;;) {
        r = aseg(0, OWNER_A);
        if (r & 0xFF00) break;
        s = (uint8_t)r;
        if (bit_get(s)) dup++;
        if (is_reserved(s)) resv++;
        if (r_b != ((s >> 2) & 3) + 1) sb++;
        bit_set(s);
        list[n_list++] = s;
        if (n_list > 256) break;
    }
    check_eq(n_list, n_free0, "segments handed out");
    check_eq(dup, 0, "duplicates");
    check_eq(resv, 0, "reserved segments handed out");
    check_eq(sb, 0, "wrong S-bank in B");
    check_eq(r, 0xFF00 | ERR_NO_MEMORY, "next alloc fails with ERR_NO_MEMORY");
    check_eq(free_segs(), 0, "free count 0");
    group_end();
}

static void t_release(void) {
    uint16_t i;
    uint8_t bad = 0;
    group("release: owner check, all back");
    check_eq(release(list[0], OWNER_B), 0xFF00 | ERR_NOT_OWNER, "release by another owner");
    check_eq(free_segs(), 0, "still 0 free after a refused release");
    check_eq(release(0x00, OWNER_A), 0xFF00 | ERR_NOT_OWNER, "release of a reserved segment");
    for (i = 0; i < n_list; i++)
        if (release(list[i], OWNER_A)) bad++;
    check_eq(bad, 0, "releases refused");
    check_eq(free_segs(), n_free0, "free count back");
    check_eq(release(list[0], OWNER_A), 0xFF00 | ERR_NOT_OWNER, "release of a free segment");
    get_info();
    for (i = 0; i < 4; i++)
        check_eq(info[2 + i], bank_free0[i], "per S-bank counters back");
    group_end();
}

static void t_hints(void) {
    uint8_t b, bad_strict = 0, bad_avoid = 0;
    uint16_t r, n;
    group("hints: STRICT, AVOID");
    for (b = 0; b < 4; b++) {
        r = aseg(STRICT | (b + 1), OWNER_A);
        if ((r & 0xFF00) || ((r >> 2) & 3) != b) bad_strict++;
        if (!(r & 0xFF00)) release((uint8_t)r, OWNER_A);
        r = aseg(AVOID | (b + 1), OWNER_A);
        if ((r & 0xFF00) || ((r >> 2) & 3) == b) bad_avoid++;
        if (!(r & 0xFF00)) release((uint8_t)r, OWNER_A);
    }
    check_eq(bad_strict, 0, "STRICT gave another S-bank");
    check_eq(bad_avoid, 0, "AVOID gave the avoided S-bank");

    /* use up S-bank B (index 1) with STRICT */
    n_list = 0;
    for (n = 0; n < 256; n++) {
        r = aseg(STRICT | 2, OWNER_A);
        if (r & 0xFF00) break;
        list[n_list++] = (uint8_t)r;
    }
    check_eq(n_list, bank_free0[1], "STRICT B hands out all of S-bank B");
    check_eq(r, 0xFF00 | ERR_NO_SBANK, "then ERR_NO_SBANK");
    r = aseg(2, OWNER_A);                  /* preference only: falls back */
    check((r & 0xFF00) == 0 && ((r >> 2) & 3) != 1, "plain hint B falls back to another S-bank");
    if (!(r & 0xFF00)) release((uint8_t)r, OWNER_A);
    for (n = 0; n < n_list; n++) release(list[n], OWNER_A);
    check_eq(free_segs(), n_free0, "free count back");
    group_end();
}

static void t_partial(void) {
    uint16_t a, b, c;
    group("partly used blocks first");
    a = aseg(0, OWNER_A);       /* may fill the last hole of a reserved block */
    b = aseg(0, OWNER_A);       /* starts a block (or continues a's) */
    c = aseg(0, OWNER_A);
    check(!((a | b | c) & 0xFF00), "three segments");
    check_eq(c >> 2, b >> 2, "next segment in the same 64 KB block");
    release((uint8_t)a, OWNER_A);
    release((uint8_t)b, OWNER_A);
    release((uint8_t)c, OWNER_A);
    group_end();
}

static uint16_t n_blocks_free(void) {
    uint8_t blk, s, ok;
    uint16_t n = 0;
    for (blk = 0; blk < 64; blk++) {
        ok = 1;
        for (s = 0; s < 4; s++) if (is_reserved(blk * 4 + s)) ok = 0;
        n += ok;
    }
    return n;
}

static void t_block(void) {
    uint16_t r, s, n, want;
    uint8_t bad_align = 0, bad_sb = 0, b;
    group("alloc_block");
    r = ablk(0, OWNER_A);
    check((r & 0xFF00) == 0, "alloc_block CF=0");
    check_eq(r & 3, 0, "aligned to 4");
    check_eq(r_b, ((r >> 2) & 3) + 1, "S-bank in B");
    check_eq(free_segs(), n_free0 - 4, "four segments taken");
    /* none of the four comes back from alloc_seg */
    bits_clear();
    n_list = 0;
    for (;;) {
        s = aseg(0, OWNER_B);
        if (s & 0xFF00) break;
        list[n_list++] = (uint8_t)s;
    }
    for (s = 0; s < n_list; s++)
        if ((list[s] & 0xFC) == (uint8_t)r) bad_align++;
    check_eq(bad_align, 0, "block segments handed out again");
    for (s = 0; s < n_list; s++) release(list[s], OWNER_B);
    for (s = 0; s < 4; s++) release((uint8_t)(r + s), OWNER_A);
    check_eq(free_segs(), n_free0, "free count back");

    for (b = 0; b < 4; b++) {
        r = ablk(STRICT | (b + 1), OWNER_A);
        if ((r & 0xFF00) || ((r >> 2) & 3) != b) bad_sb++;
        if (!(r & 0xFF00)) for (s = 0; s < 4; s++) release((uint8_t)(r + s), OWNER_A);
    }
    check_eq(bad_sb, 0, "STRICT block in the wrong S-bank");

    want = n_blocks_free();
    n_list = 0;
    for (n = 0; n < 64; n++) {
        r = ablk(0, OWNER_A);
        if (r & 0xFF00) break;
        list[n_list++] = (uint8_t)r;
    }
    check_eq(n_list, want, "blocks available");
    check_eq(r, 0xFF00 | ERR_NO_MEMORY, "then ERR_NO_MEMORY");
    for (n = 0; n < n_list; n++)
        for (s = 0; s < 4; s++) release((uint8_t)(list[n] + s), OWNER_A);
    check_eq(free_segs(), n_free0, "free count back");
    group_end();
}

static void t_frag(void) {
    uint16_t r, n, k;
    group("fragmentation");
    /* one segment in every free block (STRICT per bank keeps it simple:
       take all, then give back 3 of each 4) */
    n_list = 0;
    for (n = 0; n < 256; n++) {
        r = aseg(0, OWNER_A);
        if (r & 0xFF00) break;
        list[n_list++] = (uint8_t)r;
    }
    k = 0;
    for (n = 0; n < n_list; n++)
        if ((list[n] & 3) != 0) { release(list[n], OWNER_A); }
        else list[k++] = list[n];
    r = ablk(0, OWNER_A);
    check((r & 0xFF00) != 0, "no whole block free");
    r = aseg(0, OWNER_A);
    check((r & 0xFF00) == 0, "single segment still available");
    if (!(r & 0xFF00)) release((uint8_t)r, OWNER_A);
    for (n = 0; n < k; n++) release(list[n], OWNER_A);
    check_eq(free_segs(), n_free0, "free count back");
    group_end();
}

static void t_refs(void) {
    uint16_t s, f;
    group("retain / release");
    s = aseg(0, OWNER_A);
    f = free_segs();
    check(retain((uint8_t)s) == 0, "retain");
    check(retain((uint8_t)s) == 0, "retain again");
    release((uint8_t)s, OWNER_A);
    check_eq(free_segs(), f, "still held after 1st release");
    release((uint8_t)s, OWNER_A);
    check_eq(free_segs(), f, "still held after 2nd release");
    release((uint8_t)s, OWNER_A);
    check_eq(free_segs(), f + 1, "freed after 3rd release");
    check(retain((uint8_t)s) != 0, "retain of a free segment fails");
    group_end();
}

static void t_compat(void) {
    uint16_t f;
    uint8_t start, i, ok = 1;
    group("compat alloc / free / stats");
    f = free_segs();
    r_a = 3;
    check(abi_call(A_ALLOC) == 0, "alloc(3)");
    start = r_a;
    check_eq(free_segs(), f - 3, "three segments taken");
    for (i = 0; i < 3; i++) {
        uint16_t r = release((uint8_t)(start + i), OWNER_B);
        if (r != (0xFF00 | ERR_NOT_OWNER)) ok = 0;   /* they belong to SYSTEM */
    }
    check(ok, "segments owned by SYSTEM");
    r_a = start; r_b = 3;
    abi_call(A_FREE);
    check_eq(free_segs(), f, "free(start, 3)");
    r_a = 0;
    check(abi_call(A_ALLOC) == 1, "alloc(0) fails");
    r_a = 1;
    check(abi_call(A_ALLOC) == 0, "alloc(1)");
    start = r_a;
    r_a = start; r_b = 1;
    abi_call(A_FREE);
    check_eq(free_segs(), f, "free(start, 1)");
    group_end();
}

static void t_owner(void) {
    uint16_t a, b;
    group("owner recorded per segment");
    a = aseg(0, OWNER_A);
    b = aseg(0, OWNER_B);
    check_eq(release((uint8_t)a, OWNER_B), 0xFF00 | ERR_NOT_OWNER, "A's segment refused to B");
    check_eq(release((uint8_t)b, OWNER_A), 0xFF00 | ERR_NOT_OWNER, "B's segment refused to A");
    check_eq(release((uint8_t)a, OWNER_A), 0, "A releases its own");
    check_eq(release((uint8_t)b, OWNER_B), 0, "B releases its own");
    a = ablk(0, OWNER_B);
    check_eq(release((uint8_t)a, OWNER_A), 0xFF00 | ERR_NOT_OWNER, "block segment refused to A");
    for (b = 0; b < 4; b++) release((uint8_t)(a + b), OWNER_B);
    check_eq(free_segs(), n_free0, "free count back");
    group_end();
}

int main(void) {
    printf("=== MEMTEST: slot 3 allocator ===\n");
    t_install();
    t_exhaust();
    t_release();
    t_hints();
    t_partial();
    t_block();
    t_frag();
    t_refs();
    t_compat();
    t_owner();
    install();
    return t_summary("MEMTEST");
}
