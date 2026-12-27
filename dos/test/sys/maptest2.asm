; maptest2.asm - MAPTEST2.COM: verification of stack and target code map on RET exit
; Mapper v3 (hww, 9-12-2026): the supervisor's set is EBh/ECh-EFh, the user's
; FBh/FCh-FFh; GATE stays 0000h (OUT (F2h),A from anywhere).
BDOS    equ 5
T       equ 7F10h

        org 100h
        ld de, m_hello
        ld c, 9
        call BDOS

        di
        in a, (0EDh)           ; mapper v3: the supervisor's page 1 ...
        ld (sv_e9), a
        ld hl, sv_umap         ; ... and the user's set (FBh-FFh)
        ld c, 0FBh
sv_lp:  in a, (c)
        ld (hl), a
        inc hl
        inc c
        jr nz, sv_lp
        in a, (0F0h)
        ld (sv_f0), a

        ld a, 41h              ; user page 1: slot 2, bank 41h
        out (0EDh), a
        ld a, 0FBh             ; view via supervisor page 1
        out (0EBh), a
        ld hl, ucode
        ld de, T
        ld bc, img_len
        ldir

        ld a, 0FFh
        out (0EBh), a
        ld a, (sv_e9)
        out (0EDh), a
        ld hl, scode           ; supervisor copy (TPA)
        ld de, T
        ld bc, img_len
        ldir

        ld a, 0FBh             ; user: page 1 in slot 2, rest slot 3
        out (0FBh), a
        in a, (0ECh)           ; mapper v3: its own set; pages 0, 2, 3 as ours
        out (0FCh), a
        ld a, 41h
        out (0FDh), a
        in a, (0EEh)
        out (0FEh), a
        in a, (0EFh)
        out (0FFh), a
        ld (ksp), sp
        ld sp, T + 30h         ; 7F40h
        ld b, 0
        ld a, 06h              ; native + traps
        out (0F0h), a          ; MMU v4a: the configuration first; 7F10h only arms
        out (0E8h), a          ; MMU v4b: INT_OFF, masked until the RET
        jp T

back:   ld sp, (ksp)           ; back in supervisor
        out (0E9h), a          ; MMU v4b: INT_ON (the OUT (F2h),A added 1)
        ld a, b
        ld (rb), a
        ld a, (sv_f0)
        out (0F0h), a
        ld hl, sv_umap         ; the user's set as it was
        ld c, 0FBh
rs_lp:  ld a, (hl)
        out (c), a
        inc hl
        inc c
        jr nz, rs_lp
        ei

        ld a, (rb)
        cp 2
        jr z, r_ok
        cp 4
        jr z, r_sup_stk
        cp 3
        jr z, r_sup_cod
        cp 1
        jr z, r_all_sup
        ld de, m_unk
        jr r_print

r_ok:
        ld de, m_ok
        jr r_print
r_sup_stk:
        ld de, m_sup_stk
        jr r_print
r_sup_cod:
        ld de, m_sup_cod
        jr r_print
r_all_sup:
        ld de, m_all_sup

r_print:
        ld c, 9
        call BDOS
        ld de, m_end
        ld c, 9
        jp BDOS

; Memory images for 7F10h..7F41h (offsets strictly preserved)
scode:  out (0F1h), a          ; 7F10h (MMU v4a: arms the exit)
        ret                    ; 7F12h: exit happens here
        ds 0Dh, 0
        ld b, 1                ; 7F20h
        nop
        nop
        jp back                ; 7F24h
        ds 1, 0
        ld b, 3                ; 7F28h
        nop
        nop
        jp back                ; 7F2Ch
        ds 17, 0
        dw T + 10h             ; 7F40h: supervisor return address
img_len equ $ - scode

ucode:  ds 10h, 0              ; 7F10h
        ld b, 4                ; 7F20h
        out (0F2h), a          ; 7F22h: trap to supervisor (continues at 7F24h)
        ds 4, 0
        ld b, 2                ; 7F28h
        out (0F2h), a          ; 7F2Ah: trap to supervisor (continues at 7F2Ch)
        ds 20, 0
        dw T + 18h             ; 7F40h: user return address

m_hello:   db "=== MAPTEST2: STACK & CODE MAP ON RET ===", 13, 10, "$"
m_ok:      db "  [OK]   User stack + User code active", 13, 10, "$"
m_sup_stk: db "  [FAIL] Supervisor stack + User code (B=4)", 13, 10, "$"
m_sup_cod: db "  [FAIL] User stack + Supervisor code (B=3)", 13, 10, "$"
m_all_sup: db "  [FAIL] Supervisor stack + Supervisor code (B=1)", 13, 10, "$"
m_unk:     db "  [FAIL] Unexpected state!", 13, 10, "$"
m_end:     db "=== DONE ===", 13, 10, "$"

ksp:     dw 0
rb:      db 0
sv_e9:   db 0
sv_umap: ds 5
sv_f0:   db 0
