; ============================================================================
; sh_dbg.asm — Shader ID 19: Draw a solid white horizontal bar (uses R30 = FB_PAGE)
; ============================================================================
sh_dbg_line:
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R30                 ; 8 bpp на странице R30 (FB_PAGE)
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        MOV     BANK, #3
        MOV     B1, #15                 ; цвет 15 (белый)
        MOV     ALU_CTL1, #0x0010

        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        MOV     BANK, #0
        MOV     XI1, #60
        MOV     YI1, #100
        LDI     R0, #dbg_pix
        MOV     LOOP_TGT, R0
        LDI     R1, #200
        MOV     LOOP_CNT, R1

dbg_pix:
        L MOV   DATA1, ZERO

        JMP     epilogue_done
