#ifndef P3D_SYS_H
#define P3D_SYS_H

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "drivers/gpu.h"
#include "drivers/display.h"
#include "drivers/dma.h"
#include "drivers/mmu.h"
#include "drivers/mmu_mem.h"
#include "drivers/kbd.h"
#include "drivers/p3d_abi.h"

#define MAP_WIN_ADDR 0x8000U

static uint8_t p3d_saved_win2_seg = 0;

static inline uint8_t p3d_sys_init_gpu_only(void) {
    uint8_t err = gpu_init();
    if (err != 0) {
        printf("gpu_init failed: 0x%02X\n", err);
        return err;
    }
    return 0;
}

static inline uint8_t p3d_sys_init(uint8_t *out_seg, uint8_t *out_page) {
    uint8_t err = gpu_init();
    if (err != 0) {
        printf("gpu_init failed: 0x%02X\n", err);
        return err;
    }
    err = display_init();
    if (err != 0) {
        printf("display_init failed: 0x%02X\n", err);
        return err;
    }
    err = display_set_mode(DISPLAY_MODE_M64_320);
    if (err != 0) {
        printf("display_set_mode failed: 0x%02X\n", err);
        return err;
    }
    *out_seg = mmu_alloc(4);
    if (*out_seg == 0xFF) {
        printf("mmu_alloc(4) failed\n");
        display_set_mode(DISPLAY_MODE_M16_640);
        display_deinit();
        return 0xFF;
    }
    *out_page = (uint8_t)((*out_seg >> 2) | 0xC0);
    return 0;
}

static inline void p3d_sys_done(uint8_t tbl_seg) {
    if (tbl_seg != 0xFF) {
        mmu_free(tbl_seg, 4);
    }
    display_set_mode(DISPLAY_MODE_M16_640);
    display_pal_set(0, 0x000);
    display_pal_set(1, 0xFFF);
    display_deinit();
}

static inline void p3d_sys_map_win2(uint8_t seg) {
    mmu_ctx_t ctx;
    mmu_get_ctx(&ctx);
    p3d_saved_win2_seg = ctx.pages[2];
    mmu_map(2, seg);
}

static inline void p3d_sys_unmap_win2(void) {
    mmu_map(2, p3d_saved_win2_seg);
}

static inline uint8_t p3d_sys_call(uint8_t shader_id, GpuArgs *args, uint8_t tbl_page) {
    uint8_t st = 0, rc;
    args->fb_page    = display_get_back();
    args->table_page = tbl_page;
    if (args->fb_pitch == 0) args->fb_pitch = 320;
    rc = gpu_call(shader_id, args, sizeof(GpuArgs) / 2);
    if (rc != 0) {
        printf("gpu_call(0x%02X) err: 0x%02X\n", shader_id, rc);
        return rc;
    }
    rc = gpu_wait(250, &st);
    if (rc != 0) {
        printf("gpu_wait(0x%02X) timeout\n", shader_id);
        return rc;
    }
    return 0;
}

static inline uint8_t p3d_sys_call_direct(uint8_t shader_id, const void *args16) {
    uint8_t st = 0, rc;
    rc = gpu_call(shader_id, args16, 8);
    if (rc != 0) return rc;
    return gpu_wait(50, &st);
}

static uint8_t p3d_app_stack[512];
static uint16_t p3d_saved_sp;
static int (*p3d_entry_fn)(void);

static int p3d_trampoline(void) __naked {
    __asm
        ld (_p3d_saved_sp), sp
        ld sp, _p3d_app_stack + 512
        ld hl, @ret_addr
        push hl
        ld hl, (_p3d_entry_fn)
        jp (hl)
@ret_addr:
        ld sp, (_p3d_saved_sp)
        ret
    __endasm;
}

#define P3D_RUN_MAIN__(fn) \
    int main(void) { \
        p3d_entry_fn = (fn); \
        return p3d_trampoline(); \
    }
#define P3D_RUN_MAIN(fn) \
    int main(void) { \
        return fn(); \
    }

#endif
