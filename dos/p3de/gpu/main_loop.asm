; ============================================================================
; main_loop.asm — Common Prologue, 32B Table Lookup & Epilogue
; Expects from Z80 Call Packet:
;   R20 = table (low byte), R21 = viewport (low byte)
;   R22 = first, R23 = count, R24 = param, R25 = flags
;   R30 = Back-Buffer page, R31 = Table Bank page
; ============================================================================
prologue_args:
        ; Setup CH1 (Back-Buffer Output): CLIP_ON (0x1000) | 8 bpp (0x0100) | R30
        MOV     BANK, #4
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        ; Переносим table из R20 в R21, а viewport из R21 в R20 (как ждут все шейдеры)
        MOV     R0, R20
        MOV     R20, R21                ; R20 = viewport
        MOV     R21, R0                 ; R21 = table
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
