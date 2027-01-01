#include "drivers/console.h"

uint8_t con_drv_select(uint8_t backend_id, uint8_t scr_id) __sdcccall(0) __naked {
    (void)backend_id; (void)scr_id;
    __asm
        EXTERN _con_select
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        call _con_select
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_init(void) __naked {
    __asm
        EXTERN __con_init
        call __con_init
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_deinit(void) __naked {
    __asm
        EXTERN __con_deinit
        call __con_deinit
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_putc(char ch) __sdcccall(0) __naked {
    (void)ch;
    __asm
        EXTERN __con_putc
        ld hl, 2
        add hl, sp
        ld c, (hl)
        call __con_putc
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_puts(const char *s) __sdcccall(0) __naked {
    (void)s;
    __asm
        EXTERN __con_puts
        ld hl, 2
        add hl, sp
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        call __con_puts
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_set_color(uint8_t fg, uint8_t bg) __sdcccall(0) __naked {
    (void)fg; (void)bg;
    __asm
        EXTERN __con_command
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        ld b, 0x20
        call __con_command
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_gotoxy(uint8_t col, uint8_t row) __sdcccall(0) __naked {
    (void)col; (void)row;
    __asm
        EXTERN __con_command
        ld hl, 2
        add hl, sp
        ld d, (hl)
        inc hl
        ld e, (hl)
        ld b, 0x22
        call __con_command
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_clear(void) __naked {
    __asm
        EXTERN __con_command
        ld b, 0x24
        call __con_command
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_set_window(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2) __sdcccall(0) __naked {
    (void)x1; (void)y1; (void)x2; (void)y2;
    __asm
        EXTERN __con_command
        ld hl, 2
        add hl, sp
        ld b, (hl)
        inc hl
        ld c, (hl)
        inc hl
        ld d, (hl)
        inc hl
        ld e, (hl)
        ld h, b
        ld l, c
        ld b, 0x25
        call __con_command
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_cursor(uint8_t visible) __sdcccall(0) __naked {
    (void)visible;
    __asm
        EXTERN __con_command
        ld hl, 2
        add hl, sp
        ld e, (hl)
        ld b, 0x26
        call __con_command
        ld l, a
        ret
    __endasm;
}

uint8_t con_drv_bind_screen(uint8_t scr_id) __sdcccall(0) __naked {
    (void)scr_id;
    __asm
        EXTERN __con_command
        ld hl, 2
        add hl, sp
        ld e, (hl)
        ld b, 0x27
        call __con_command
        ld l, a
        ret
    __endasm;
}
