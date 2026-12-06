; ============================================================================
; main_loop.asm — Common Prologue & Epilogue (Zero hardcoded memory pages!)
; Expects:
;   R31 = Table Bank page (passed by Z80)
;   R30 = Back-Buffer page (passed by Z80, e.g. 0xC5 or 0xC6)
; ============================================================================
prologue_args:
        ; Setup CH1 (Back-Buffer Output): CLIP_ON (0x1000) | 8 bpp (0x0100) | R30
        MOV     BANK, #4
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        ; Setup CH0 to read GpuArgs at offset 0x0010 (word 0x0008) in R31
        MOV     MODE_PAGE0, R31         ; FMT=0 (16bpp), PAGE=R31
        MOV     PITCH0, #0

        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R0, R29
        ADD     R0, #0x0010
        SHR     R0, #1
        MOV     XI0, R0

        MOV     R20, DATA0              ; [viewport:8 | table:8]
        MOV     R22, DATA0              ; first
        MOV     R23, DATA0              ; count
        MOV     R24, DATA0              ; param
        MOV     R25, DATA0              ; [_r:8 | flags:8]

        MOV     R21, R20
        AND     R21, #0x00FF            ; R21 = table
        SHR     R20, #8                 ; R20 = viewport
        AND     R25, #0x00FF            ; R25 = flags
        RET

epilogue_done:
        FLUSH   CH0
        FLUSH   CH1
        FLUSH   CH2
        FLUSH   CH3
        IRQ     0
        HALT    0
