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

uint8_t scr_open(uint8_t mode, uint8_t table_page, const scr_ops_t *kernel_ops) __naked  {
    (void)mode;
    (void)table_page;
    (void)kernel_ops;
    __asm
        EXTERN __scr_open
        ld hl, 2
        add hl, sp
        ld d, (hl)          ; mode
        inc hl
        ld e, (hl)          ; table_page
        inc hl
        ld c, (hl)
        inc hl
        ld b, (hl)          ; BC = kernel_ops
        ld h, b
        ld l, c             ; HL = kernel_ops
        call __scr_open
        jr c, _scr_open_err
        ld l, a
        ret
    _scr_open_err:
        ld l, 0xFF
        ret
    __endasm;
}

uint8_t scr_close(uint8_t id) __z88dk_fastcall __naked {
    (void)id;
    __asm
        EXTERN __scr_close
        ld d, l
        call __scr_close
        ld l, a
        ret
    __endasm;
}

uint8_t scr_palette(uint8_t id, uint8_t index, uint16_t rgb12) __naked  {
    (void)id;
    (void)index;
    (void)rgb12;
    __asm
        EXTERN __scr_palette
        ld hl, 2
        add hl, sp
        ld d, (hl)          ; id
        inc hl
        ld e, (hl)          ; index
        inc hl
        ld c, (hl)
        inc hl
        ld b, (hl)          ; rgb12
        ld h, b
        ld l, c
        call __scr_palette
        ld l, a
        ret
    __endasm;
}

uint8_t scr_palette_load(uint8_t id, uint8_t first, uint16_t count, const uint16_t *rgb12_arr) {
    uint16_t i;
    uint8_t rc = 0;
    for (i = 0; i < count; i++) {
        rc = scr_palette(id, (uint8_t)(first + i), rgb12_arr[i]);
        if (rc != 0) break;
    }
    return rc;
}

uint8_t scr_activate(uint8_t id) __z88dk_fastcall __naked {
    (void)id;
    __asm
        EXTERN __scr_activate
        ld d, l
        call __scr_activate
        ld l, a
        ret
    __endasm;
}

uint8_t scr_poll_events(uint8_t id) __z88dk_fastcall __naked {
    (void)id;
    __asm
        EXTERN __scr_info
        ld d, l
        call __scr_info
        ld l, a
        ret
    __endasm;
}

uint8_t scr_active_id(void) __naked {
    __asm
        EXTERN __scr_info
        ld d, 0xFF
        call __scr_info
        ld l, a
        ret
    __endasm;
}
