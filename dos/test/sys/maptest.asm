; maptest.asm - MAPTEST.COM: verification of instruction fetch map after RET exit
BDOS    equ 5
T       equ 7F10h

        org 100h
        ld de, m_hello
        ld c, 9
        call BDOS

        di
        in a, (0E9h)
        ld (sv_e9), a
        in a, (0FBh)
        ld (sv_fb), a
        in a, (0F0h)
        ld (sv_f0), a

        ld a, 41h              ; user page 1: slot 2, bank 41h
        out (0E9h), a
        ld a, 0FBh             ; view via supervisor page 1
        out (0FAh), a
        ld hl, ucode
        ld de, T
        ld bc, ucode_end - ucode
        ldir

        ld a, 0FFh
        out (0FAh), a
        ld hl, scode           ; supervisor copy (TPA)
        ld de, T
        ld bc, scode_end - scode
        ldir

        ld a, 0FBh             ; user: page 1 in slot 2, rest slot 3
        out (0FBh), a
        ld (ksp), sp
        ld b, 0
        ld c, 0
        ld d, 0
        ld hl, T + 3           ; return address for RET
        push hl
        ld a, 06h              ; native + traps; bit 0 = 0: exit on RET
        jp T

back:   ld sp, (ksp)           ; back in supervisor
        ld (rb), bc
        ld a, d
        ld (rd), a
        ld a, (sv_f0)
        out (0F0h), a
        ld a, (sv_fb)
        out (0FBh), a
        ld a, (sv_e9)
        out (0E9h), a
        ei

        ld de, m_b
        ld a, (rb + 1)
        call check_instr

        ld de, m_c
        ld a, (rb)
        call check_instr

        ld de, m_d
        ld a, (rd)
        call check_instr

        ld de, m_end
        ld c, 9
        jp BDOS

check_instr:
        push af
        ld c, 9
        call BDOS
        pop af
        cp 2
        jr z, ci_ok
        cp 1
        jr z, ci_sup
        ld de, m_unk
        ld c, 9
        jp BDOS
ci_sup:
        ld de, m_sup
        ld c, 9
        jp BDOS
ci_ok:
        ld de, m_ok
        ld c, 9
        jp BDOS

scode:  out (0F0h), a          ; 7F10h
        ret                    ; 7F12h: exit happens here
        ld b, 1                ; 7F13h
        ld c, 1                ; 7F15h
        ld d, 1                ; 7F17h
        nop                    ; 7F19h
        nop                    ; 7F1Ah
        jp back                ; 7F1Bh (after user OUT (F2h),A)
scode_end:

ucode:  nop                    ; 7F10h
        nop                    ; 7F11h
        nop                    ; 7F12h
        ld b, 2                ; 7F13h
        ld c, 2                ; 7F15h
        ld d, 2                ; 7F17h
        out (0F2h), a          ; 7F19h: trap to supervisor
        nop                    ; 7F1Bh
        nop
        nop
ucode_end:

m_hello: db "=== MAPTEST: INSTRUCTION FETCH AFTER RET ===", 13, 10, "$"
m_b:     db "  1st instruction after RET: $"
m_c:     db "  2nd instruction after RET: $"
m_d:     db "  3rd instruction after RET: $"
m_ok:    db "[OK]   User map active", 13, 10, "$"
m_sup:   db "[FAIL] Still in Supervisor map!", 13, 10, "$"
m_unk:   db "[FAIL] Unexpected value!", 13, 10, "$"
m_end:   db "=== DONE ===", 13, 10, "$"

ksp:     dw 0
rb:      dw 0
rd:      db 0
sv_e9:   db 0
sv_fb:   db 0
sv_f0:   db 0
