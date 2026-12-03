#include "drivers/dma_queue.h"

extern void _dmaq_detect;
extern void _dmaq_install;
extern void _dmaq_uninstall;
extern void _dmaq_submit;
extern void _dmaq_wait;

uint8_t dmaq_detect(void) __naked {
    __asm
        call __dmaq_detect
        jr nc, dq_det_ok
        xor a
    dq_det_ok:
        ld l, a
        ret
    __endasm;
}

void dmaq_install(void) {
    __asm
        call __dmaq_install
    __endasm;
}

void dmaq_uninstall(void) {
    __asm
        call __dmaq_uninstall
    __endasm;
}

/* __sdcccall(1): req передаётся в HL, результат возвращается в A */
uint8_t dmaq_submit(const dma_req_t *req) __naked {
    (void)req;
    __asm
        call __dmaq_submit
        ret nc
        xor a
        ret
    __endasm;
}

/* __sdcccall(1): ticket передаётся в A */
void dmaq_wait(uint8_t ticket) __naked {
    (void)ticket;
    __asm
        jp __dmaq_wait
    __endasm;
}
