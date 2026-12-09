#ifndef P3D_HW_H
#define P3D_HW_H

#include <stdint.h>

/* Системные порты Aleste LX */
#define PORT_MMIO_PAGE   0xF1
#define PORT_SUPER_SLOT  0xEB   /* mapper v3: SLOT_SUPER; SUPER_MAPPER_0..3 at ECh-EFh */

/* MMIO страница 0: PIC v2 */
#define PORT_PIC_CMD     0x00
#define PORT_PIC_PEND    0x03
#define PIC_CLEAR_VBLANK 0x42

/* MMIO страница 2: Палитра и CRTC */
#define PORT_PAL_IDX     0x00
#define PORT_PAL_LO      0x01
#define PORT_PAL_HI      0x02
#define PORT_CRTC_IDX    0x20
#define PORT_CRTC_DAT    0x21

/* MMIO страница 3: LX-GPU */
#define PORT_GPU_A0      0x00
#define PORT_GPU_A1      0x01
#define PORT_GPU_A2      0x02
#define PORT_GPU_CMD     0x03
#define PORT_GPU_STATUS  0x04

static uint8_t p3d_port_in(uint8_t port) __z88dk_fastcall __naked {
    (void)port;
    __asm
        ld c, l
        in l, (c)
        ret
    __endasm;
}

static void p3d_port_out16(uint16_t port_val) __z88dk_fastcall __naked {
    (void)port_val;
    __asm
        ld c, h
        out (c), l
        ret
    __endasm;
}

#define p3d_port_out(port, val) p3d_port_out16(((uint16_t)(port) << 8) | (uint8_t)(val))


/* Перевод логического 16-битного адреса Z80 в 24-битный физический */
static uint32_t p3d_phys(const void* p) {
    uint16_t a = (uint16_t)p;
    uint8_t win = (uint8_t)(a >> 14);
    uint8_t slot = (uint8_t)(p3d_port_in(PORT_SUPER_SLOT) >> (win * 2)) & 3;
    uint8_t bank = p3d_port_in((uint8_t)(0xEC + win));
    return ((uint32_t)slot << 22) | ((uint32_t)bank << 14) | (a & 0x3FFF);
}

/* VBlank с гарантированным чтением портов без оптимизации SDCC */
static void p3d_vblank_wait(void) {
    uint16_t guard = 65000;
    p3d_port_out(PORT_MMIO_PAGE, 0);
    p3d_port_out(PORT_PIC_CMD, PIC_CLEAR_VBLANK);
    while (!(p3d_port_in(PORT_PIC_PEND) & 0x04) && --guard) {
        p3d_port_in(0xF4);
        p3d_port_in(0xF5);
    }
}

/* CRTC и Палитра */
static void p3d_crtc_set(uint8_t reg, uint8_t v) {
    p3d_port_out(PORT_MMIO_PAGE, 2);
    p3d_port_out(PORT_CRTC_IDX, reg);
    p3d_port_out(PORT_CRTC_DAT, v);
}

static uint8_t p3d_crtc_get(uint8_t reg) {
    p3d_port_out(PORT_MMIO_PAGE, 2);
    p3d_port_out(PORT_CRTC_IDX, reg);
    return p3d_port_in(PORT_CRTC_DAT);
}

static void p3d_pal_set(uint8_t idx, uint16_t rgb) {
    p3d_port_out(PORT_MMIO_PAGE, 2);
    p3d_port_out(PORT_PAL_IDX, idx);
    p3d_port_out(PORT_PAL_LO, (uint8_t)rgb);
    p3d_port_out(PORT_PAL_HI, (uint8_t)(rgb >> 8));
}

/* LX-GPU */
static void p3d_gpu_start(uint32_t pk) {
    p3d_port_out(PORT_MMIO_PAGE, 3);
    p3d_port_out(PORT_GPU_A0, (uint8_t)pk);
    p3d_port_out(PORT_GPU_A1, (uint8_t)(pk >> 8));
    p3d_port_out(PORT_GPU_A2, (uint8_t)(pk >> 16));
    p3d_port_out(PORT_GPU_CMD, 1);
}

static uint8_t p3d_gpu_wait(void) {
    uint8_t s;
    p3d_port_out(PORT_MMIO_PAGE, 3);
    do {
        s = p3d_port_in(PORT_GPU_STATUS);
        p3d_port_in(0xF4);
        p3d_port_in(0xF5);
    } while (!(s & 0x80));
    return s;
}

#endif
