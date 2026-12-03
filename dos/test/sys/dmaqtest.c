#include <cpm.h>
#include <stdint.h>

extern void _dmaq_install;
extern void _dmaq_submit;
extern void _dmaq_wait;
extern void _dma_phys;

typedef struct {
    uint8_t  src[3];
    uint8_t  dst[3];
    uint16_t width;
    uint16_t height;
    int16_t  sstride;
    int16_t  dstride;
    uint8_t  key;
    uint8_t  mode;
} dma_req_t;

static dma_req_t req;
static uint8_t phys_tmp[3];

static void dmaq_reset(void) __naked {
    __asm
        jp __dmaq_install
    __endasm;
}

static uint8_t dmaq_push(dma_req_t *r) __naked {
    (void)r;
    __asm
        call __dmaq_submit
        jr nc, dq_ok
        xor a
    dq_ok:
        ld l, a
        ret
    __endasm;
}

static void dmaq_wait_ticket(uint8_t ticket) __naked {
    (void)ticket;
    __asm
        ld a, l
        jp __dmaq_wait
    __endasm;
}

static void calc_phys_tmp(uint16_t addr) __naked {
    (void)addr;
    __asm
        call __dma_phys
        ld a, l
        ld (_phys_tmp), a
        ld a, h
        ld (_phys_tmp + 1), a
        ld a, e
        ld (_phys_tmp + 2), a
        ret
    __endasm;
}

static void set_src(uint16_t addr) {
    calc_phys_tmp(addr);
    req.src[0] = phys_tmp[0];
    req.src[1] = phys_tmp[1];
    req.src[2] = phys_tmp[2];
}

static void set_dst(uint16_t addr) {
    calc_phys_tmp(addr);
    req.dst[0] = phys_tmp[0];
    req.dst[1] = phys_tmp[1];
    req.dst[2] = phys_tmp[2];
}

static void puts_cpm(const char *s) {
    bdos(9, (uint16_t)s);
}

static void check(const char *name, uint8_t ok) {
    puts_cpm(ok ? "  [OK]   $" : "  [FAIL] $");
    puts_cpm(name);
}

static uint8_t check_fill(uint16_t addr, uint16_t len, uint8_t val) {
    uint8_t *p = (uint8_t *)addr;
    uint16_t i;
    for (i = 0; i < len; i++) {
        if (p[i] != val) return 0;
    }
    return 1;
}

int main(void) {
    uint8_t t1, t2, t3, t4, t5;
    uint8_t *buf_a = (uint8_t *)0x8000;
    uint8_t *buf_b = (uint8_t *)0x8200;
    uint8_t *buf_c = (uint8_t *)0x8400;
    uint16_t i;

    puts_cpm("=== DMA QUEUE & IRQ TEST ===\r\n$");

    dmaq_reset();

    for (i = 0; i < 256; i++) {
        buf_a[i] = 0x00;
        buf_b[i] = 0x11;
        buf_c[i] = 0x77;
    }

    /* 1. Одиночный FILL (0x5A) */
    set_dst(0x8000);
    req.width   = 256;
    req.height  = 1;
    req.sstride = 0;
    req.dstride = 0;
    req.key     = 0x5A;
    req.mode    = 1;

    t1 = dmaq_push(&req);
    check("single submit -> ticket == 1\r\n$", t1 == 1);
    dmaq_wait_ticket(t1);
    check("single FILL 0x5A completed\r\n$", check_fill(0x8000, 256, 0x5A));

    /* 2. Серия из 4 задач в очередь */
    set_dst(0x8000);
    req.key  = 0xAA;
    req.mode = 1;
    t2 = dmaq_push(&req);

    set_src(0x8000);
    set_dst(0x8200);
    req.mode = 0;
    t3 = dmaq_push(&req);

    set_dst(0x8000);
    req.key  = 0x33;
    req.mode = 1;
    t4 = dmaq_push(&req);

    set_src(0x8200);
    set_dst(0x8400);
    req.key  = 0xAA;
    req.mode = 2;
    t5 = dmaq_push(&req);

    check("4 queued tickets issued (2..5)\r\n$", (t2 == 2 && t3 == 3 && t4 == 4 && t5 == 5));

    dmaq_wait_ticket(t5);

    check("task 2+3: buf_b got 0xAA\r\n$", check_fill(0x8200, 256, 0xAA));
    check("task 4:   buf_a got 0x33\r\n$", check_fill(0x8000, 256, 0x33));
    check("task 5:   buf_c kept 0x77\r\n$", check_fill(0x8400, 256, 0x77));

    puts_cpm("=== DONE ===\r\n$");
    return 0;
}
