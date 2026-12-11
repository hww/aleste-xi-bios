#include "drivers/screen.h"

uint8_t scr_detect(void) __naked {
    __asm
        EXTERN __scr_detect
        call __scr_detect
        ld l, a
        ret
    __endasm;
}

uint8_t scr_init(void) __naked {
    __asm
        EXTERN __scr_init
        call __scr_init
        ld l, a
        ret
    __endasm;
}

uint8_t scr_deinit(void) __naked {
    __asm
        EXTERN __scr_deinit
        call __scr_deinit
        ld l, a
        ret
    __endasm;
}
