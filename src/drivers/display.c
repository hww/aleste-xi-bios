#include "drivers/display.h"

uint8_t display_detect(void) __naked {
    __asm
        EXTERN __display_detect
        call __display_detect
        ld l, a
        ret
    __endasm;
}

uint8_t display_init(void) __naked {
    __asm
        EXTERN __display_init
        call __display_init
        ld l, a
        ret
    __endasm;
}

uint8_t display_deinit(void) __naked {
    __asm
        EXTERN __display_deinit
        call __display_deinit
        ld l, a
        ret
    __endasm;
}

uint8_t display_flip(void) __naked {
    __asm
        EXTERN __display_flip
        call __display_flip
        ld l, a
        ret
    __endasm;
}

uint8_t display_get_back(void) __naked {
    __asm
        EXTERN __display_get_back
        call __display_get_back
        ld l, e
        ret
    __endasm;
}

uint8_t display_wait_vblank(uint16_t timeout) __naked {
    (void)timeout;
    __asm
        EXTERN __display_wait_vblank
        ld hl, 2
        add hl, sp
        ld e, (hl)
        inc hl
        ld d, (hl)
        call __display_wait_vblank
        ld l, a
        ret
    __endasm;
}

void display_pal_set(uint8_t idx, uint16_t rgb12) __naked {
    (void)idx; (void)rgb12;
    __asm
        EXTERN __display_pal_set
        ld hl, 2
        add hl, sp
        ld a, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        jp __display_pal_set
    __endasm;
}
