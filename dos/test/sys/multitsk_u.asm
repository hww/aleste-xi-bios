; multitsk_u.asm - User-mode task payload for MULTITSK.COM
defc __env_syscall = 0xFFFB
defc STATE_ADDR    = 0x3000     ; [0]=env_id, [1]=scr_id, [2..3]=cnt, [4]=rst20_ok

EXTERN __scr_info

org 0x0100
start:
    ld a, 0x32                  ; ENV_CUR
    call __env_syscall
    ld (STATE_ADDR + 0), a

    ld d, 0xFF                  ; __scr_info(0xFF) -> active screen id via RST 20h
    call __scr_info
    ld a, 1
    ld (STATE_ADDR + 4), a

    ld hl, 0
    ld (STATE_ADDR + 2), hl
spin_loop:
    ld hl, (STATE_ADDR + 2)
    inc hl
    ld (STATE_ADDR + 2), hl
    jr spin_loop
