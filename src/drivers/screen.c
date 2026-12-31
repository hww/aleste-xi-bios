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

uint8_t scr_open(uint8_t mode, uint8_t table_page, const scr_ops_t *kernel_ops)  __sdcccall(0)  __naked {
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

uint8_t scr_palette(uint8_t id, uint8_t index, uint16_t rgb12) __naked   __sdcccall(0) {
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
// =====================================================================
// Screem
// =====================================================================
uint8_t scr_key_mode(uint8_t id, uint8_t mode) __sdcccall(0) __naked {
    (void)id; (void)mode;
    __asm
        EXTERN __scr_key_mode
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        call __scr_key_mode
        ld l, a
        ret
    __endasm;
}

uint8_t scr_key_get(uint8_t id, key_event_t *ev) __sdcccall(0) __naked {
    (void)id; (void)ev;
    __asm
        EXTERN __scr_key_get
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld h, (hl)
        ld l, e
        call __scr_key_get
        ld l, a
        ret
    __endasm;
}

void scr_key_poll(uint8_t id) __z88dk_fastcall __naked {
    (void)id;
    __asm
        EXTERN __scr_key_poll
        ld d, l
        jp __scr_key_poll
    __endasm;
}

uint8_t scr_key_down(uint8_t id, uint8_t code) __sdcccall(0) __naked {
    (void)id; (void)code;
    __asm
        EXTERN __scr_key_down
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        call __scr_key_down
        ld l, a
        ret
    __endasm;
}

uint8_t scr_key_pressed(uint8_t id, uint8_t code) __sdcccall(0) __naked {
    (void)id; (void)code;
    __asm
        EXTERN __scr_key_pressed
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        call __scr_key_pressed
        ld l, a
        ret
    __endasm;
}

uint8_t scr_key_released(uint8_t id, uint8_t code) __sdcccall(0) __naked {
    (void)id; (void)code;
    __asm
        EXTERN __scr_key_released
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        call __scr_key_released
        ld l, a
        ret
    __endasm;
}

uint8_t scr_key_locks(void) __naked {
    __asm
        EXTERN __kbd_locks
        call __kbd_locks
        ld l, a
        ret
    __endasm;
}

uint8_t scr_set_auto(uint8_t id, uint8_t entry, uint8_t table_idx, uint8_t vp_idx) __sdcccall(0) __naked {
    (void)id; (void)entry; (void)table_idx; (void)vp_idx;
    __asm
        EXTERN __scr_command
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld b, (hl)
        inc hl
        ld l, (hl)
        ld h, b
        ld a, 0x20
        call __scr_command
        ld l, a
        ret
    __endasm;
}

uint8_t scr_touch(uint8_t id) __z88dk_fastcall __naked {
    (void)id;
    __asm
        EXTERN __scr_command
        ld d, l
        ld a, 0x21
        call __scr_command
        ld l, a
        ret
    __endasm;
}
