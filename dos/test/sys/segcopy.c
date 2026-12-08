/* =============================================================================
 * SEGCOPY.COM - tests of SEG_RANGE_COPY
 *   __mmu_seg_range_copy (drivers/mmu/mmu_copy.asm): segments, DMA
 *   __env_seg_copy (drivers/mmu/env.asm): the same with handles; the syscall
 *   0x15 runs this code after copying the descriptor from user memory
 *
 *   1. hww's example (§10) as written, and corrected
 *   2. ranges that cross segments on both sides at odd offsets; every byte of
 *      the destination chains is checked (copied range and the rest)
 *   3. len = 0 -> 65536, with and without offsets; the longest chains (8)
 *   4. mechanical checks: chain lengths, ranges one byte too long, flags;
 *      nothing is copied after an error; registers kept
 *   5. a full DMA queue: the copy waits and still finishes
 *   6. 50 copies in a row: tickets wrap past 255 (bitmap of the queue)
 *   7. handles (__env_seg_copy): pool handles of an env, bad handles,
 *      no env selected
 *
 * Shaeon (Carlos Palmero), for the AlesteLX core.
 * ============================================================================= */
#include "tlib.h"

extern void _mmu_seg_range_copy;
extern void _mmu_set_page;
extern void _mmu_mgr_alloc_seg;
extern void _mmu_mgr_release_seg;
extern void _mmu_mgr_install;
extern void _mmu_seg_to_phys;
extern void _env_install;
extern void _env_command;
extern void _env_create_sys;
extern void _env_handle_to_phys;
extern void _env_seg_copy;
extern void _dmaq_submit;
extern void _dmaq_wait;

#define A_COPY      ((uint16_t)&_mmu_seg_range_copy)
#define A_SET_PAGE  ((uint16_t)&_mmu_set_page)
#define A_ALLOC     ((uint16_t)&_mmu_mgr_alloc_seg)
#define A_RELEASE   ((uint16_t)&_mmu_mgr_release_seg)
#define A_MGR_INST  ((uint16_t)&_mmu_mgr_install)
#define A_SEG2PHYS  ((uint16_t)&_mmu_seg_to_phys)
#define A_ENV_INST  ((uint16_t)&_env_install)
#define A_ENV_CMD   ((uint16_t)&_env_command)
#define A_CREATE    ((uint16_t)&_env_create_sys)
#define A_H2P       ((uint16_t)&_env_handle_to_phys)
#define A_ENV_COPY  ((uint16_t)&_env_seg_copy)
#define A_SUBMIT    ((uint16_t)&_dmaq_submit)
#define A_WAIT      ((uint16_t)&_dmaq_wait)

#define ERR_NOT_SUPPORTED 0x01
#define ERR_INVALID_PARAM 0x02
#define ERR_NOT_OWNER     0x18
#define CMD_SELECT        0x64
#define OWNER             0x70
#define NSEG              16
#define WIN1 ((volatile uint8_t *)0x4000)

typedef struct {
    uint8_t  src_n, dst_n;
    uint16_t src_off, dst_off, len;
    uint8_t  flags;
    uint8_t  chain[16];
} desc_t;

static desc_t d;
static uint8_t seg[NSEG];          /* scratch segments: 0..7 source, 8..15 destination */
static uint8_t nseg;
/* The allocator hands out segments below 30h that are in use: the text
   screen (C40000h = 10h), the 8-bit screen (14h..17h) and this program's own
   pages 0..2 (24h..26h) are not in its reserve table (it has 20h..22h for
   LX-DOS). Those are taken here and kept, never written. */
#define LOW_OK 0x30
static uint8_t blk[64];
static uint8_t nblk;

/* ---- memory ---------------------------------------------------------------- */
static uint8_t set_page(uint8_t w, uint8_t bank) {
    r_a = w; r_b = bank; abi_call(A_SET_PAGE); return r_a;
}

/* source pattern and destination background, both from the segment number */
#define PAT(s, hi, lo) ((uint8_t)((lo) ^ (hi) ^ (uint8_t)((s) * 0x3B)))
#define BKG(s, hi, lo) ((uint8_t)(PAT(s, hi, lo) ^ 0xA5))

static void fill_seg(uint8_t s, uint8_t bkg) {
    uint8_t prev = set_page(1, s);
    uint8_t hi, c;
    uint16_t lo;
    volatile uint8_t *p = WIN1;
    for (hi = 0; hi < 64; hi++) {
        c = hi ^ (uint8_t)(s * 0x3B);
        if (bkg) c ^= 0xA5;
        for (lo = 0; lo < 256; lo++) *p++ = (uint8_t)lo ^ c;
    }
    set_page(1, prev);
}

static void fill_all(void) {
    uint8_t i;
    for (i = 0; i < NSEG; i++) fill_seg(seg[i], i >= 8);
}

/* checks every byte of the destination chain of d (segments, not handles)
   against the source pattern (copied range) or the background (the rest).
   Returns the number of wrong bytes (up to 255). */
static uint8_t verify(const uint8_t *dch, const uint8_t *sch) {
    uint8_t i, prev, bad = 0, sidx = 0, s = 0, ds, got;
    uint32_t a = d.dst_off, b = (uint32_t)d.dst_off + (d.len ? d.len : 0x10000UL), st;
    uint16_t off, lo, hi, so = 0;
    for (i = 0; i < d.dst_n; i++) {
        ds = dch[i];
        st = (uint32_t)i * 0x4000UL;
        /* copied part of this segment: [lo, hi) */
        lo = a > st ? (a - st > 0x4000 ? 0x4000 : (uint16_t)(a - st)) : 0;
        hi = b > st ? (b - st > 0x4000 ? 0x4000 : (uint16_t)(b - st)) : 0;
        if (hi < lo) hi = lo;
        if (hi > lo) {               /* where its first byte comes from */
            uint32_t sl = (uint32_t)d.src_off + (st + lo - a);
            sidx = (uint8_t)(sl >> 14);
            so = (uint16_t)sl & 0x3FFF;
            s = sch[sidx];
        }
        prev = set_page(1, ds);
        for (off = 0; off < 0x4000; off++) {
            got = WIN1[off];
            if (off >= lo && off < hi) {
                if (got != PAT(s, so >> 8, so & 0xFF) && bad < 255) bad++;
                if (++so == 0x4000) { so = 0; s = sch[++sidx]; }
            } else if (got != BKG(ds, off >> 8, off & 0xFF) && bad < 255) bad++;
        }
        set_page(1, prev);
    }
    return bad;
}

/* the expected number of DMA requests: the same loop, in C */
static uint8_t pieces(void) {
    uint32_t len = d.len ? d.len : 0x10000UL;
    uint16_t sp = d.src_off & 0x3FFF, dp = d.dst_off & 0x3FFF, n;
    uint8_t k = 0;
    while (len) {
        n = 0x4000 - sp;
        if (0x4000 - dp < n) n = 0x4000 - dp;
        if (len < n) n = (uint16_t)len;
        sp += n; dp += n; len -= n; k++;
        if (sp == 0x4000) sp = 0;
        if (dp == 0x4000) dp = 0;
    }
    return k;
}

static void set_desc(uint8_t sn, uint8_t dn, uint16_t so, uint16_t dof, uint16_t len) {
    uint8_t i;
    d.src_n = sn; d.dst_n = dn; d.src_off = so; d.dst_off = dof; d.len = len; d.flags = 0;
    for (i = 0; i < sn; i++) d.chain[i] = seg[i];
    for (i = 0; i < dn; i++) d.chain[sn + i] = seg[8 + i];
}

/* calls the copy; returns carry, A in r_a; checks that BC, DE, HL are kept */
static uint8_t regs_ok;
static uint8_t do_copy(uint16_t entry) {
    uint8_t cy;
    r_b = 0x12; r_c = 0x34; r_d = 0x56; r_e = 0x78;
    set_hl((uint16_t)&d);
    cy = abi_call(entry);
    regs_ok = r_b == 0x12 && r_c == 0x34 && r_d == 0x56 && r_e == 0x78 && r_hl() == (uint16_t)&d;
    return cy;
}

/* one full case with segments: fill, copy, count, verify */
static void copy_case(uint8_t sn, uint8_t dn, uint16_t so, uint16_t dof, uint16_t len, const char *what) {
    uint8_t cy, bad, want;
    fill_all();
    set_desc(sn, dn, so, dof, len);
    want = pieces();
    cy = do_copy(A_COPY);
    if (cy) {
        check_eq(0xE000 | r_a, 0, what);
        return;
    }
    check_eq(r_a, want, what);
    bad = verify(&d.chain[sn], d.chain);
    check_eq(bad, 0, "  bytes wrong in the destination chain");
}

static void t_example(void) {
    group("hww's example (sec. 10)");
    /* as written: 20 KB from offset 8000h of 3 segments needs D000h bytes,
       the chain has C000h: refused */
    fill_all();
    set_desc(3, 4, 0x8000, 0x0000, 0x5000);
    check(do_copy(A_COPY) && r_a == ERR_INVALID_PARAM, "src_off 8000h + 5000h > 3 segments: refused");
    check_eq(verify(&d.chain[3], d.chain) == 0 ? 0 : 1, 1, "(background check sees no copy)");
    /* corrected: from offset 6000h (second segment, 2000h in) */
    copy_case(3, 4, 0x6000, 0x0000, 0x5000, "src_off 6000h, 20 KB: 3 requests");
    check(regs_ok, "BC, DE, HL kept");
    group_end();
}

static void t_cross(void) {
    group("ranges across segments");
    copy_case(3, 2, 0x3FFF, 0x0001, 0x4002, "3FFFh -> 0001h, 4002h bytes");
    copy_case(4, 3, 0x2345, 0x1F00, 0x7777, "2345h -> 1F00h, 7777h bytes");
    copy_case(1, 1, 0x0100, 0x2000, 0x0001, "one byte");
    copy_case(2, 2, 0x0000, 0x0000, 0x8000, "two whole segments");
    group_end();
}

static void t_64k(void) {
    group("len = 0 -> 65536, chains of 8");
    copy_case(4, 4, 0x0000, 0x0000, 0x0000, "64 KB, 4 -> 4 segments");
    copy_case(5, 5, 0x1000, 0x3000, 0x0000, "64 KB at odd offsets, 5 -> 5");
    copy_case(8, 8, 0xFFFF, 0x8001, 0x4001, "longest chains, offset FFFFh");
    group_end();
}

static uint16_t sum_dst(void) {
    uint8_t prev = set_page(1, seg[8]);
    uint16_t i, s = 0;
    for (i = 0; i < 0x4000; i += 7) s = (uint16_t)(s * 31 + WIN1[i]);
    set_page(1, prev);
    return s;
}

static void bad_case(uint8_t sn, uint8_t dn, uint16_t so, uint16_t dof, uint16_t len, uint8_t flags,
                     uint8_t err, const char *what) {
    set_desc(sn, dn, so, dof, len);
    d.flags = flags;
    check(do_copy(A_COPY) && r_a == err && regs_ok, what);
}

static void t_checks(void) {
    uint16_t s0;
    group("mechanical checks");
    fill_all();
    s0 = sum_dst();
    bad_case(0, 1, 0, 0, 1, 0, ERR_INVALID_PARAM, "src_n = 0");
    bad_case(1, 0, 0, 0, 1, 0, ERR_INVALID_PARAM, "dst_n = 0");
    bad_case(9, 1, 0, 0, 1, 0, ERR_INVALID_PARAM, "src_n = 9");
    bad_case(1, 9, 0, 0, 1, 0, ERR_INVALID_PARAM, "dst_n = 9");
    bad_case(2, 2, 0x4000, 0, 0x4001, 0, ERR_INVALID_PARAM, "source one byte past the chain");
    bad_case(2, 2, 0, 0x7FFF, 0x0002, 0, ERR_INVALID_PARAM, "destination one byte past the chain");
    bad_case(1, 1, 0x4000, 0, 1, 0, ERR_INVALID_PARAM, "offset = chain size");
    bad_case(3, 3, 0, 0, 0, 0, ERR_INVALID_PARAM, "64 KB in 3 segments");
    bad_case(1, 1, 0, 0, 1, 1, ERR_NOT_SUPPORTED, "flags bit 0 (software path)");
    bad_case(1, 1, 0, 0, 1, 2, ERR_NOT_SUPPORTED, "reserved flag bit");
    check_eq(sum_dst(), s0, "nothing copied after the errors");
    set_desc(2, 2, 0x4000, 0, 0x4000);
    check(do_copy(A_COPY) == 0 && r_a == 1, "exactly to the end of the chain: accepted");
    group_end();
}

/* ---- DMA queue -------------------------------------------------------------- */
typedef struct {
    uint8_t src[3], dst[3];
    uint16_t width, height;
    int16_t sstride, dstride;
    uint8_t key, mode;
} dma_req_t;
static dma_req_t fq;

static void t_full(void) {
    uint8_t i, n = 0, last = 0, ok = 1, prev;
    uint16_t k;
    group("full DMA queue");
    fill_all();                                 /* before the fills are queued */
    /* 15 fills of 16 KB of seg[7] (a source segment not used below) */
    r_a = seg[7]; set_hl(0); abi_call(A_SEG2PHYS);
    fq.dst[0] = r_l; fq.dst[1] = r_h; fq.dst[2] = r_e;
    fq.width = 0x4000; fq.height = 1; fq.key = 0xC3; fq.mode = 1;
    for (i = 0; i < 15; i++) {
        set_hl((uint16_t)&fq);
        if (abi_call(A_SUBMIT) == 0) { n++; last = r_a; }
    }
    check_eq(n, 15, "15 requests queued");
    set_desc(5, 5, 0x0800, 0x3800, 0x0000);
    check(do_copy(A_COPY) == 0 && r_a == 9, "64 KB copy behind them: 9 requests");
    check_eq(verify(&d.chain[5], d.chain), 0, "  bytes wrong in the destination chain");
    r_a = last; abi_call(A_WAIT);
    prev = set_page(1, seg[7]);
    for (k = 0; k < 0x4000; k++) if (WIN1[k] != 0xC3) { ok = 0; break; }
    set_page(1, prev);
    check(ok, "the fills finished too");
    group_end();
}

static void t_many(void) {
    uint8_t i, bad = 0;
    group("50 copies: tickets wrap");
    fill_all();
    set_desc(5, 5, 0x0800, 0x3800, 0x0000);     /* 9 requests each: 450 tickets */
    for (i = 0; i < 50; i++)
        if (do_copy(A_COPY) || r_a != 9) bad++;
    check_eq(bad, 0, "copies with an error or a wrong count");
    check_eq(verify(&d.chain[5], d.chain), 0, "bytes wrong after the last one");
    group_end();
}

/* ---- handles ---------------------------------------------------------------- */
static uint8_t select_env(uint8_t id) {
    r_a = CMD_SELECT; r_h = 0; r_l = id;
    return abi_call(A_ENV_CMD);
}

static uint8_t h2seg(uint8_t h) {
    r_a = h; set_hl(0);
    if (abi_call(A_H2P)) return 0;
    return (uint8_t)((((uint32_t)r_de() << 16 | r_hl()) - 0xC00000UL) >> 14);
}

static void t_handles(void) {
    uint8_t id, i, sg[4], ok;
    group("handles (__env_seg_copy)");
    abi_call(A_ENV_INST);
    check(abi_call(A_CREATE) == 0, "create_sys");
    id = r_a;
    select_env(id);
    for (i = 0; i < 4; i++) sg[i] = h2seg(4 + i);        /* pool: handles 4..7 */
    check(sg[0] >= LOW_OK && sg[3] == sg[0] + 3, "pool above the screens");
    if (sg[0] < LOW_OK) { select_env(0); group_end(); return; }
    for (i = 0; i < 4; i++) fill_seg(sg[i], i >= 2);
    /* handles 4, 5 -> 6, 7 */
    d.src_n = 2; d.dst_n = 2; d.src_off = 0x1234; d.dst_off = 0x0010; d.len = 0x6000; d.flags = 0;
    d.chain[0] = 4; d.chain[1] = 5; d.chain[2] = 6; d.chain[3] = 7;
    ok = do_copy(A_ENV_COPY) == 0;
    check(ok && r_a == pieces() && regs_ok, "pool handles: copied, count, registers");
    check(d.chain[0] == 4 && d.chain[2] == 6, "caller's descriptor not changed");
    d.chain[0] = sg[0]; d.chain[1] = sg[1]; d.chain[2] = sg[2]; d.chain[3] = sg[3];
    check_eq(verify(&d.chain[2], d.chain), 0, "bytes wrong (checked by segment)");
    d.chain[0] = 4; d.chain[1] = 5; d.chain[2] = 6; d.chain[3] = 8;
    check(do_copy(A_ENV_COPY) && r_a == ERR_NOT_OWNER, "unused handle in the destination: refused");
    d.chain[3] = 0;
    check(do_copy(A_ENV_COPY) && r_a == ERR_INVALID_PARAM, "handle 0: refused");
    d.chain[3] = 7; d.dst_n = 9;
    check(do_copy(A_ENV_COPY) && r_a == ERR_INVALID_PARAM, "dst_n = 9: refused");
    d.dst_n = 2; d.len = 0x8000;
    check(do_copy(A_ENV_COPY) && r_a == ERR_INVALID_PARAM, "range past the chain (MMU check)");
    select_env(0);
    d.len = 0x10;
    check(do_copy(A_ENV_COPY) != 0, "no env selected: refused");
    abi_call(A_ENV_INST);
    abi_call(A_MGR_INST);                       /* frees the kept segments too */
    group_end();
}

int main(void) {
    uint8_t i;
    printf("=== SEGCOPY: SEG_RANGE_COPY ===\n");
    abi_call(A_MGR_INST);
    while (nseg < NSEG && nblk < sizeof(blk)) {
        r_b = 0; r_c = OWNER;
        if (abi_call(A_ALLOC)) break;
        if (r_a < LOW_OK) blk[nblk++] = r_a;
        else seg[nseg++] = r_a;
    }
    if (nseg < NSEG) {
        printf("only %u free segments\n", nseg);
        return 1;
    }
    printf("segments %02X..%02X; %u kept below %02X; map %02X %02X %02X %02X slot %02X\n", seg[0], seg[NSEG - 1], nblk, LOW_OK,
           inp(0xFC), inp(0xFD), inp(0xFE), inp(0xFF), inp(0xFA));

    t_example();
    t_cross();
    t_64k();
    t_checks();
    t_full();
    t_many();
    for (i = 0; i < NSEG; i++) { r_a = seg[i]; r_c = OWNER; abi_call(A_RELEASE); }
    t_handles();                                /* resets the allocator at the end */
    return t_summary("SEGCOPY");
}
