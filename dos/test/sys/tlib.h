/* =============================================================================
 * tlib.h - small helpers shared by the MMU / allocator / env tests
 * Shaeon (Carlos Palmero), for the AlesteLX core.
 *
 * abi_call(addr) loads A, B, C, D, E, H, L from r_a..r_l, calls a BIOS entry
 * point and stores the registers and the carry flag back. IX and IY are kept
 * (sdcc uses IX as frame pointer).
 *
 * Checks print only failures; each group prints one line with its result.
 * ============================================================================= */
#ifndef TLIB_H
#define TLIB_H

#include <stdio.h>
#include <stdint.h>

uint8_t r_a, r_b, r_c, r_d, r_e, r_h, r_l, r_cy;
uint16_t r_target;

static void abi_call_raw(void) __naked {
    __asm
        push ix
        push iy
        ld hl, abi_call_back
        push hl                     ; return address of the BIOS routine
        ld hl, (_r_target)
        push hl                     ; RET below jumps to the target
        ld a, (_r_b)
        ld b, a
        ld a, (_r_c)
        ld c, a
        ld a, (_r_d)
        ld d, a
        ld a, (_r_e)
        ld e, a
        ld a, (_r_h)
        ld h, a
        ld a, (_r_l)
        ld l, a
        ld a, (_r_a)
        ret
    abi_call_back:
        ld (_r_a), a
        ld a, 0
        rla                         ; carry -> bit 0
        ld (_r_cy), a
        ld a, b
        ld (_r_b), a
        ld a, c
        ld (_r_c), a
        ld a, d
        ld (_r_d), a
        ld a, e
        ld (_r_e), a
        ld a, h
        ld (_r_h), a
        ld a, l
        ld (_r_l), a
        pop iy
        pop ix
        ret
    __endasm;
}

/* r_a = a, r_b = b ... then call; returns carry (1 = error) */
static uint8_t abi_call(uint16_t target) {
    r_target = target;
    abi_call_raw();
    return r_cy;
}

static uint16_t r_hl(void) { return ((uint16_t)r_h << 8) | r_l; }
static uint16_t r_de(void) { return ((uint16_t)r_d << 8) | r_e; }
static void set_hl(uint16_t v) { r_h = v >> 8; r_l = v & 0xFF; }
static void set_de(uint16_t v) { r_d = v >> 8; r_e = v & 0xFF; }

/* ---- ports ---------------------------------------------------------------- */
static uint8_t io_port;
static uint8_t io_val;

static void inp_raw(void) __naked {
    __asm
        ld a, (_io_port)
        ld c, a
        in a, (c)
        ld (_io_val), a
        ret
    __endasm;
}

static void outp_raw(void) __naked {
    __asm
        ld a, (_io_port)
        ld c, a
        ld a, (_io_val)
        out (c), a
        ret
    __endasm;
}

static uint8_t inp(uint8_t port) { io_port = port; inp_raw(); return io_val; }
static void outp(uint8_t port, uint8_t v) { io_port = port; io_val = v; outp_raw(); }

/* 1 if interrupts are enabled (IFF2), read twice for the NMOS Z80 quirk */
static uint8_t iff_on(void) __naked {
    __asm
        ld a, i
        jp pe, iff_on_yes
        ld a, i
        jp pe, iff_on_yes
        ld l, 0
        ret
    iff_on_yes:
        ld l, 1
        ret
    __endasm;
}

static void cpu_di(void) __naked { __asm di
    ret __endasm; }
static void cpu_ei(void) __naked { __asm ei
    ret __endasm; }

/* ---- results -------------------------------------------------------------- */
static uint16_t t_pass, t_fail, g_fail0;
static const char *g_name;

static void group(const char *name) {
    g_name = name;
    g_fail0 = t_fail;
}

static void group_end(void) {
    printf("  [%s] %s\n", (t_fail == g_fail0) ? "OK" : "FAIL", g_name);
}

static void check(uint8_t ok, const char *what) {
    if (ok) t_pass++;
    else {
        t_fail++;
        printf("    FAIL: %s\n", what);
    }
}

/* failure with values */
static void check_eq(uint16_t got, uint16_t want, const char *what) {
    if (got == want) t_pass++;
    else {
        t_fail++;
        printf("    FAIL: %s: got %04X, want %04X\n", what, got, want);
    }
}

static int t_summary(const char *name) {
    printf("=== %s: %u checks, %u failed: %s ===\n", name,
           t_pass + t_fail, t_fail, t_fail ? "FAIL" : "OK");
    return t_fail ? 1 : 0;
}

#endif
