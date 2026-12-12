; ============================================================================
; main_loop.asm — Common Prologue (reads 16B Client + 8B SysArgs at 0x0FE0..0x0FEB)
; ============================================================================
prologue_args:
        LDI     R0, #0x0FE0
        MOV     ROMA, R0
        MOV     R20, ROML               ; word 0: [viewport:8 | table:8]
        MOV     R22, ROMH               ; word 1: first
        MOV     R23, ROML               ; word 2: count
        MOV     R24, ROMH               ; word 3: param
        MOV     R25, ROML               ; word 4: [_r0:8 | flags:8]
        MOV     ZERO, ROMH              ; word 5: _r1 (reserved)
        MOV     R16, ROML               ; word 6: fb_pitch (0 = 320 default)
        MOV     R0,  ROMH               ; word 7: fb_fmt (0 = 8bpp, 1 = 16bpp, 2..4 = 4/2/1bpp)
        ; --- Системный блок SysArgs (words 8..11, ROM 0x0FE8..0x0FEB) ---
        MOV     R31, ROML               ; word 8: [table_page:8 | fb_page:8]
        MOV     ZERO, ROMH              ; word 9: [sys_flags:8 | screen:8]
        MOV     ZERO, ROML              ; word 10: org_x (читается в setup_viewport_ch1)
        MOV     ZERO, ROMH              ; word 11: org_y (читается в setup_viewport_ch1)

        MOV     R30, R31
        AND     R30, #0x00FF            ; R30 = fb_page
        SHR     R31, #8                 ; R31 = table_page
        AND     R25, #0x00FF            ; R25 = flags

        MOV     R21, R20
        AND     R21, #0x00FF            ; R21 = table
        SHR     R20, #8                 ; R20 = viewport

        ; Вычисляем биты формата MODE_PAGE1 из fb_fmt (R0 & 7):
        AND     R0, #0x0007
        CMP     R0, #0
        JMP.NE  pa_chk_16bpp
        LDI     R0, #0x0100             ; 0 -> 8 bpp по умолчанию
        JMP     pa_fmt_ok
pa_chk_16bpp:
        CMP     R0, #1
        JMP.NE  pa_shift_fmt
        LDI     R0, #0x0000             ; 1 -> 16 bpp
        JMP     pa_fmt_ok
pa_shift_fmt:
        SHL     R0, #8                  ; 2..4 -> 4/2/1 bpp
pa_fmt_ok:
        ; Setup CH1 (Back-Buffer Output): CLIP_ON (0x1000) | fmt | R30
        OR      R0, R30
        LDI     R2, #0x1000
        OR      R0, R2
        MOV     BANK, #4
        MOV     MODE_PAGE1, R0

        ; PITCH1 = fb_pitch (R16; если 0 -> 320)
        CMP     R16, #0
        JMP.NE  pa_pitch_ok
        LDI     R16, #320
pa_pitch_ok:
        MOV     PITCH1, R16
        RET

; Seek CH0 to 32-byte (16-word) TableDesc[R0] at word 0x0010 + (R0 << 4) in R31
seek_table_desc:
        MOV     BANK, #4
        MOV     MODE_PAGE0, R31
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        ADD     R0, R0                  ; * 2
        ADD     R0, R0                  ; * 4
        ADD     R0, R0                  ; * 8
        ADD     R0, R0                  ; * 16 words (32 bytes)
        ADD     R0, #0x0010
        MOV     XI0, R0
        RET

epilogue_done:
        FLUSH   CH0
        FLUSH   CH1
        FLUSH   CH2
        FLUSH   CH3
        IRQ     21
        HALT    1
