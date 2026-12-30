; =============================================================================
; envsys_u.asm - the user-mode half of ENVSYS.COM (dos/test/sys/envsys.c)
;
; It runs in user mode inside an environment made by __env_create_sys: its
; 64 KB are the environment's pool (handles 4..7, mapper v3). ENVSYS copies
; it to 0100h of the environment's page 0 and starts it with
; __env_enter_user.
;
; Every call goes through the real gate: CALL ENV_GATE (FFFBh, where
; enter_user has written OUT (F2h),A; the GATE register only accepts that
; one), and back with the exit on RET. After each one, `log` stores A, F, B, C, D, E,
; H, L (8 bytes) at LOG and up, and ENVSYS checks them from the outside after
; the program has finished. IX points into the log across all the calls, so
; the log is only right if the gate keeps IX.
;
;   z88dk-z80asm -b -oenvsys_u.bin envsys_u.asm ../../../build/bios_abi.asm
;
; Shaeon (Carlos Palmero), for the AlesteLX core.
; =============================================================================

defc __env_syscall = 0xFFFB    ; ENV_GATE (drivers/mmu/env.asm)

defc LOG    = 0x3000            ; the log (page 0, private)
defc MINFO  = 0x3800            ; MEM_INFO's buffer
defc NLOOP  = 50000             ; null calls with interrupts on

org 0x0100

start:
    ld ix, LOG
    ; 0: ENV_CUR -> A = id
    ld a, 0x32
    call sys
    ; 1: an unknown function -> CF, ERR_NOT_SUPPORTED
    ld a, 0x77
    call sys
    ; 2: SEG_ALLOC -> A = handle
    ld bc, 0
    ld a, 0x01
    call sys
    ld (h1), a
    ; 3: SEG_QUERY h1 -> B = S-bank + 1, C = flags, D = 0
    ld c, a
    ld a, 0x04
    call sys
    ; 4: PUT_PAGE page 1 <- h1
    ld a, (h1)
    ld b, a
    ld c, 1
    ld a, 0x05
    call sys
    ; 5: GET_PAGE 1 -> B = h1
    ld c, 1
    ld a, 0x07
    call sys
    ; a pattern in the new page 1
    ld hl, 0x4000
    ld b, 0
fill:
    ld a, l
    xor 0x5A
    ld (hl), a
    inc hl
    djnz fill
    ; 6: SEG_RANGE_COPY: 256 bytes of h1 (offset 0) to handle 7 (offset 100h)
    ld a, (h1)
    ld (desc_src), a
    ld hl, desc
    ld a, 0x15
    call sys
    ; 7: PUT_PAGE page 1 <- 7 (the pool's fourth segment, not mapped so far)
    ld bc, 0x0701
    ld a, 0x05
    call sys
    ; 8: the copy, seen through page 1: A = bytes wrong
    ld hl, 0x4100
    ld b, 0
    ld c, 0
cmp:
    ld a, l
    xor 0x5A
    cp (hl)
    jr z, cmp_ok
    inc c
cmp_ok:
    inc hl
    djnz cmp
    ld a, c
    and a
    call log
    ; 9: UNPUT_PAGE 1 -> back to the pool's handle 5
    ld c, 1
    ld a, 0x06
    call sys
    ; 10: GET_PAGE 1 -> B = 5
    ld c, 1
    ld a, 0x07
    call sys
    ; 11: PUT_PAGE page 0 -> ERR_PINNED
    ld a, (h1)
    ld b, a
    ld c, 0
    ld a, 0x05
    call sys
    ; 12: PUT_PAGE page 3 (the gate and our stack) -> ERR_PINNED
    ld a, (h1)
    ld b, a
    ld c, 3
    ld a, 0x05
    call sys
    ; 13: PUT_PAGE page 4 -> ERR_INVALID_PARAM
    ld a, (h1)
    ld b, a
    ld c, 4
    ld a, 0x05
    call sys
    ; 14: MEM_INFO -> 10 bytes at MINFO
    ld hl, MINFO
    ld a, 0x08
    call sys
    ; 15: SEG_FREE h1
    ld a, (h1)
    ld c, a
    ld a, 0x03
    call sys
    ; 16: SEG_FREE h1 again -> ERR_NOT_OWNER
    ld a, (h1)
    ld c, a
    ld a, 0x03
    call sys
    ; 17: SEG_FREE 5 (part of the pool) -> ERR_NOT_OWNER
    ld c, 5
    ld a, 0x03
    call sys
    ; 18: NLOOP null calls with interrupts on: A = calls that failed,
    ;     HL = IY afterwards (kept by the gate), D = IFF (bit 2: P/V)
    ld iy, 0xA55A
    ld hl, NLOOP
    ld (count), hl
    xor a
    ld (errs), a
loop:
    ld a, 0x32
    call __env_syscall
    jr nc, loop_ok
    ld hl, errs
    inc (hl)
loop_ok:
    ld hl, (count)
    dec hl
    ld (count), hl
    ld a, h
    or l
    jr nz, loop
    ld a, i
    push af
    pop de                      ; D = A, E = F (P/V = IFF)
    ld d, e
    push iy
    pop hl
    ld a, (errs)
    and a
    call log
    ; 19: RST 20h (MMU v4b, RST_USER_HOOK): traps into the supervisor, which
    ;     comes straight back (env_rst_hook): A, F, BC, DE and HL kept
    ld a, 0x3C
    ld bc, 0x1234
    ld de, 0x5678
    ld hl, 0x9ABC
    scf
    rst 0x20
rst_ret:
    call log
    ; 20: HL = the return address that RST_SRC (E0h-E1h) should hold
    ld hl, rst_ret
    xor a
    call log
    ; 21: Direct driver call from user mode via 1KB user trampoline (RST 20h -> VTABLE)
    EXTERN __display_mode_count, __display_mode_info
    call __display_mode_count
    call log
    ; 22: Overlay driver call + drv_to_caller from user mode (__display_mode_info(0, 0x3810))
    xor a
    ld hl, 0x3810
    call __display_mode_info
    call log
    ; 23: MMU v4c: with F0h bit 5 = 0, RST 20h goes to our own 0020h
    ;     (LD A,B5h / RET) with no entry; RST_SRC keeps the last trap
    ld hl, 0xB53E
    ld (0x0020), hl
    ld a, 0xC9
    ld (0x0022), a
    in a, (0xF0)
    and 0xDF
    out (0xF0), a
    xor a
    rst 0x20
    ld b, a
    in a, (0xF0)
    ld c, a                     ; C = F0h with the trap off
    or 0x20
    out (0xF0), a
    ld a, b
    call log
    ; 24: ENV_EXIT 5Ah: does not come back
    ld c, 0x5A
    ld a, 0x31
    call __env_syscall
    ; 25: if it did
    call log
    halt

; A = function: the call, then the log
sys:
    call __env_syscall
log:
    push hl
    push af
    pop hl                      ; H = A, L = F
    ld (ix + 0), h
    ld (ix + 1), l
    ld (ix + 2), b
    ld (ix + 3), c
    ld (ix + 4), d
    ld (ix + 5), e
    pop hl
    ld (ix + 6), h
    ld (ix + 7), l
    ld de, 8
    add ix, de
    ret

; SEG_RANGE_COPY descriptor (mmu_copy.asm, with handles)
desc:
    db 1, 1                     ; src_n, dst_n
    dw 0x0000, 0x0100, 0x0100   ; src_off, dst_off, len
    db 0                        ; flags
desc_src:
    db 0                        ; h1
    db 7

h1:     db 0
errs:   db 0
count:  dw 0
