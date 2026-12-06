; ============================================================================
; sh_dbg.asm — Shader ID 8: Draw a solid white horizontal bar (no tables!)
; Verifies CRTC mode, palette, CH1 setup, and GPU execution.
; ============================================================================
sh_dbg_line:
        ; Setup CH1: 8 bpp on page 0xC5, PITCH1 = 320
        MOV     BANK, #4
        LDI     R0, #0x01C5
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        ; Setup CH1 PEN: fill with color 15 (white)
        MOV     BANK, #3
        MOV     B1, #15
        MOV     ALU_CTL1, #0x0010       ; OP=PASS, SX=B, REL=always

        ; Setup CH1 STEP: +1 pixel X
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        ; Draw 200 pixels starting at (60, 100)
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
