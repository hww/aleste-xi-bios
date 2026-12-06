/* =============================================================================
 * ENVTEST.COM - tests of the environment manager (drivers/mmu/env.asm),
 * kernel-side API. The syscall path (OUT (F2h),A from user mode) gets its own
 * test when the gateway is rewritten (step 2).
 *
 *   1. install / reset, cur_id, get_info
 *   2. create_sys: ids, 64 KB pool taken from the allocator, owned by the env
 *   3. 8 environments, the 9th refused, pools never overlap
 *   4. ENV_CMD_SELECT: valid, invalid and free ids
 *   5. handle_to_phys: pool head across the 64 KB, pool parts, bad handles
 *   6. the kernel tables live in page 3: program memory is not touched
 *   7. reset frees the slots (but not the segments: they belong to the
 *      allocator, which is reset at the end)
 *
 * Original checks by hww (ENVTEST v1) are kept in groups 1-3 and 7.
 * ============================================================================= */
#include "tlib.h"

extern void _env_install;
extern void _env_get_info;
extern void _env_command;
extern void _env_create_sys;
extern void _env_handle_to_phys;
extern void _env_cur_id;
extern void _mmu_mgr_install;
extern void _mmu_mgr_stats;
extern void _mmu_mgr_release_seg;
extern void _mmu_seg_to_phys;

#define A_INSTALL   ((uint16_t)&_env_install)
#define A_INFO      ((uint16_t)&_env_get_info)
#define A_COMMAND   ((uint16_t)&_env_command)
#define A_CREATE    ((uint16_t)&_env_create_sys)
#define A_H2P       ((uint16_t)&_env_handle_to_phys)
#define A_CUR       ((uint16_t)&_env_cur_id)
#define A_MGR_INST  ((uint16_t)&_mmu_mgr_install)
#define A_STATS     ((uint16_t)&_mmu_mgr_stats)
#define A_RELEASE   ((uint16_t)&_mmu_mgr_release_seg)
#define A_SEG2PHYS  ((uint16_t)&_mmu_seg_to_phys)

#define CMD_RESET   0x00
#define CMD_SELECT  0x64
#define ERR_NOT_OWNER 0x18
#define MAX_ENVS    8
#define ID_BASE     2

static uint8_t ids[MAX_ENVS];
static uint32_t base[MAX_ENVS];

static uint16_t free_segs(void) { abi_call(A_STATS); return r_hl(); }
static uint8_t cur_id(void) { abi_call(A_CUR); return r_a; }

static uint16_t create(void) {
    if (abi_call(A_CREATE)) return 0xFF00 | r_a;
    return r_a;
}

static uint8_t select_env(uint8_t id) {
    r_a = CMD_SELECT; r_h = 0; r_l = id;
    return abi_call(A_COMMAND);
}

/* returns 1 on error, phys in *p */
static uint8_t h2p(uint8_t handle, uint16_t off, uint32_t *p) {
    r_a = handle;
    set_hl(off);
    if (abi_call(A_H2P)) return 1;
    *p = ((uint32_t)r_de() << 16) | r_hl();
    return 0;
}

/* simple checksum of a memory range */
static uint16_t sum(uint16_t from, uint16_t to) {
    uint16_t s = 0, a;
    for (a = from; a < to; a++) s = (uint16_t)(s * 31 + *(volatile uint8_t *)a);
    return s;
}

static uint16_t free0;

static void t_install(void) {
    const char *name;
    group("install, cur_id, get_info");
    abi_call(A_MGR_INST);
    check(abi_call(A_INSTALL) == 0, "install CF=0");
    free0 = free_segs();
    check_eq(cur_id(), 0, "cur_id == 0");
    check(abi_call(A_INFO) == 0, "get_info CF=0");
    name = *(const char **)r_hl();
    check(name[0] == 'A' && name[7] == 'L' && name[8] == 'X', "driver name");
    group_end();
}

static void t_create(void) {
    uint16_t r, f;
    uint8_t i, overlap = 0, j;
    group("create_sys: 8 environments, pools");
    for (i = 0; i < MAX_ENVS; i++) {
        f = free_segs();
        r = create();
        if (r & 0xFF00) break;
        ids[i] = (uint8_t)r;
        check_eq(f - free_segs(), 4, "pool = 4 segments");
    }
    check_eq(i, MAX_ENVS, "all 8 environments created");
    for (i = 0; i < MAX_ENVS; i++) check_eq(ids[i], ID_BASE + i, "ids 2..9 in order");
    check((create() & 0xFF00) != 0, "9th environment refused");
    check_eq(free0 - free_segs(), 4 * MAX_ENVS, "32 segments in pools");
    check_eq(cur_id(), 0, "create_sys leaves cur_id alone");

    for (i = 0; i < MAX_ENVS; i++) {
        select_env(ids[i]);
        if (h2p(4, 0, &base[i])) base[i] = 0;
    }
    select_env(0);
    for (i = 0; i < MAX_ENVS; i++) {
        if ((base[i] & 0xFFFF) != 0) overlap++;          /* 64 KB aligned */
        for (j = 0; j < i; j++) if (base[i] == base[j]) overlap++;
    }
    check_eq(overlap, 0, "pools aligned and distinct");

    /* the pool belongs to the env: the allocator refuses another owner */
    r_a = (uint8_t)((base[0] - 0xC00000UL) >> 14);
    r_c = 0x7E;
    abi_call(A_RELEASE);
    check(r_cy && r_a == ERR_NOT_OWNER, "pool segment refused to another owner");
    group_end();
}

static void t_select(void) {
    group("ENV_CMD_SELECT");
    check(select_env(ids[3]) == 0, "select a valid env");
    check_eq(cur_id(), ids[3], "cur_id follows");
    check(select_env(1) == 1, "id 1 refused");
    check(select_env(ID_BASE + MAX_ENVS) == 1, "id 10 refused");
    check_eq(cur_id(), ids[3], "cur_id unchanged after a refusal");
    check(select_env(0) == 0, "select 0 (none)");
    check_eq(cur_id(), 0, "cur_id 0");
    group_end();
}

static void t_h2p(void) {
    static const uint16_t offs[] = { 0x0000, 0x0001, 0x3FFF, 0x4000, 0x8123, 0xBFFF, 0xC000, 0xFFFF };
    uint32_t p, b;
    uint8_t i, bad = 0;
    group("handle_to_phys");
    uint32_t q;
    check(h2p(4, 0, &p) == 1, "no env selected -> error");
    select_env(ids[1]);
    b = base[1];
    for (i = 0; i < sizeof(offs) / 2; i++) {
        if (h2p(4, offs[i], &p) || p != b + offs[i]) {
            bad++;
            printf("    off %04X -> %02X%04X\n", offs[i], (uint8_t)(p >> 16), (uint16_t)p);
        }
    }
    check_eq(bad, 0, "pool head maps the whole 64 KB");
    check(h2p(5, 0x0010, &p) == 0 && p == b + 0x4010, "pool part 5 = second 16 KB");
    check(h2p(7, 0x3FFF, &p) == 0 && p == b + 0xFFFF, "pool part 7 = last 16 KB");
    check(h2p(5, 0x4000, &q) == 1, "pool part beyond 16 KB refused");
    check(h2p(0, 0, &p) == 1, "handle 0 refused");
    check(h2p(8, 0, &p) == 1, "unused handle refused");
    check(h2p(200, 0, &p) == 1, "out-of-range handle refused");
    /* same answer as the HAL for the first segment */
    r_a = (uint8_t)((b - 0xC00000UL) >> 14);
    set_hl(0x1234);
    abi_call(A_SEG2PHYS);
    check(h2p(4, 0x1234, &p) == 0 && p == (((uint32_t)r_de() << 16) | r_hl()), "matches seg_to_phys");
    select_env(0);
    group_end();
}

static uint16_t sum0;

static void t_tables(void) {
    group("kernel tables in page 3");
    /* 5F00..9300 is where the tables used to be (monitor bss_compiler):
       here it is this program's own memory, which must not change */
    check_eq(sum(0x5F00, 0x9300), sum0, "program memory untouched by create/select/h2p");
    group_end();
}

static void t_reset(void) {
    uint16_t r;
    group("reset");
    r_a = CMD_RESET;
    check(abi_call(A_COMMAND) == 0, "CMD_RESET");
    check_eq(cur_id(), 0, "cur_id 0 after reset");
    check(select_env(ids[0]) == 1, "old env no longer selectable");
    r = create();
    check_eq(r, ID_BASE, "slots free again: first id is 2");
    abi_call(A_MGR_INST);
    check_eq(free_segs(), free0, "allocator reset restores the segments");
    group_end();
}

int main(void) {
    printf("=== ENVTEST: environment manager ===\n");
    sum0 = sum(0x5F00, 0x9300);
    t_install();
    t_create();
    t_select();
    t_h2p();
    t_tables();
    t_reset();
    abi_call(A_INSTALL);
    return t_summary("ENVTEST");
}
