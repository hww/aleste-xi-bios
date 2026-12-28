#include "drivers/gpu.h"
#include "drivers/p3d_abi.h"

uint8_t gpu_detect(void) __naked {
    __asm
        EXTERN __gpu_detect
        call __gpu_detect
        ld l, a
        ret
    __endasm;
}

uint8_t gpu_init(void) __naked {
    __asm
        EXTERN __gpu_init
        call __gpu_init
        ld l, a
        ret
    __endasm;
}

uint8_t gpu_deinit(void) __naked {
    __asm
        EXTERN __gpu_deinit
        call __gpu_deinit
        ld l, a
        ret
    __endasm;
}

uint8_t gpu_command(uint8_t cmd, void *param) __naked {
    (void)cmd; (void)param;
    __asm
        EXTERN __gpu_command
        ld hl, 2
        add hl, sp
        ld a, (hl)
        inc hl
        ld e, (hl)
        inc hl
        ld d, (hl)
        ex de, hl
        call __gpu_command
        ld l, a
        ret c
        ld l, #0
        ret
    __endasm;
}

uint8_t gpu_call(uint8_t entry, const void *payload, uint8_t words) __naked {
    (void)entry; (void)payload; (void)words;
    __asm
        EXTERN __gpu_call
        ld hl, 2
        add hl, sp
        ld a, (hl)          ; entry
        inc hl
        ld e, (hl)          ; payload lo
        inc hl
        ld d, (hl)          ; payload hi
        inc hl
        ld c, (hl)          ; words
        ex de, hl           ; HL = payload
        call __gpu_call
        ld l, a
        ret
    __endasm;
}

uint8_t gpu_wait(uint16_t timeout_ticks, uint8_t *status_out) __naked {
    (void)timeout_ticks; (void)status_out;
    __asm
        EXTERN __gpu_wait
        ld hl, 2
        add hl, sp
        ld e, (hl)
        inc hl
        ld d, (hl)
        inc hl
        ld c, (hl)
        inc hl
        ld b, (hl)
        push bc
        call __gpu_wait
        pop hl
        ld c, a
        ld a, h
        or l
        jr z, @no_st
        ld (hl), b
    @no_st:
        ld l, c
        ret
    __endasm;
}

void gpu_bind_surface(GpuClientArgs *args, const surface_t *s) {
    if (!args || !s) return;
    args->fb_pitch = s->width;
    switch (s->bpp) {
        case 16: args->fb_fmt = P3D_FB_FMT_16BPP; break;
        case 4:  args->fb_fmt = P3D_FB_FMT_4BPP;  break;
        case 2:  args->fb_fmt = P3D_FB_FMT_2BPP;  break;
        case 1:  args->fb_fmt = P3D_FB_FMT_1BPP;  break;
        default: args->fb_fmt = P3D_FB_FMT_8BPP;  break;
    }
}