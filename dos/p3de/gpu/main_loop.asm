; ============================================================================
; main_loop.asm — Common Prologue (reads GpuArgs from ROM 0x0FE0) & Epilogue
; ============================================================================
prologue_args:
        LDI     R0, #0x0FE0
        MOV     ROMA, R0
        MOV     R20, ROML               ; word 0: [viewport:8 | table:8]
        MOV     R22, ROMH               ; word 1: first
        MOV     R23, ROML               ; word 2: count
        MOV     R24, ROMH               ; word 3: param
        MOV     R25, ROML               ; word 4: [fb_page:8 | flags:8]
        MOV     R31, ROMH               ; word 5: table_page (16-bit)

        MOV     R30, R25
        SHR     R30, #8                 ; R30 = fb_page
        AND     R25, #0x00FF            ; R25 = flags

        MOV     R21, R20
        AND     R21, #0x00FF            ; R21 = table
        SHR     R20, #8                 ; R20 = viewport

        ; Setup CH1 (Back-Buffer Output): CLIP_ON (0x1000) | 8 bpp (0x0100) | R30
        MOV     BANK, #4
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0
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
        IRQ     0
        HALT    0
