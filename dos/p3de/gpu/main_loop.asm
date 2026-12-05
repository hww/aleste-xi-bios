; ============================================================================
; main_loop.asm — Common Prologue & Epilogue for Direct Vector Calls {0, id}
; ============================================================================
prologue_args:
        LDI     R31, #0x00FD            ; active Table Bank (SBANK 1)

        ; Setup CH1 (Back-Buffer Output): 8 bpp (0x0100 | 0xC5), PITCH1 = 320
        MOV     BANK, #4
        LDI     R0, #0x01C5
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        ; Setup CH0 to read GpuArgs at offset 0x0010 (word 0x0008)
        MOV     MODE_PAGE0, R31         ; FMT=0 (16bpp), PAGE=R31
        MOV     PITCH0, #0

        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, #0x0008            ; word 8 = byte offset 0x0010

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
