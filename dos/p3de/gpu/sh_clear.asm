; ============================================================================
; sh_clear.asm — Shader ID 1: Fast Unrolled (8x) Viewport Fill
; ============================================================================
sh_clear:
        CALL    prologue_args
        MOV     R18, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R18

        MOV     R2, R17
        SHR     R2, #8                  ; R2 = bg_color

        MOV     R3, R11
        SUB     R3, R10
        ADD     R3, #1                  ; width = max_x - min_x + 1
        JMP.LE  clear_exit

        MOV     R4, R13
        SUB     R4, R12
        ADD     R4, #1                  ; height = max_y - min_y + 1
        JMP.LE  clear_exit

        ; CH1 PEN: fast fill using B1 = bg_color
        MOV     BANK, #3
        MOV     B1, R2
        MOV     ALU_CTL1, #0x0010       ; OP=PASS, SX=B, REL=always

        ; CH1 STEP: +1 pixel in X
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        ; Split width into blocks of 8 (R7 = width >> 3) and remainder (R8 = width & 7)
        MOV     R7, R3
        SHR     R7, #3
        MOV     R8, R3
        AND     R8, #0x0007
        MOV     R6, R12                 ; Y = min_y

clear_row:
        MOV     BANK, #0
        MOV     XI1, R10
        MOV     YI1, R6

        CMP     R7, #0
        JMP.EQ  clear_tail_check
        LDI     R5, #clear_pix8
        MOV     LOOP_TGT, R5
        MOV     LOOP_CNT, R7

clear_pix8:
        MOV     DATA1, ZERO
        MOV     DATA1, ZERO
        MOV     DATA1, ZERO
        MOV     DATA1, ZERO
        MOV     DATA1, ZERO
        MOV     DATA1, ZERO
        MOV     DATA1, ZERO
        L MOV   DATA1, ZERO

clear_tail_check:
        CMP     R8, #0
        JMP.EQ  clear_next_row
        LDI     R5, #clear_pix1
        MOV     LOOP_TGT, R5
        MOV     LOOP_CNT, R8

clear_pix1:
        L MOV   DATA1, ZERO

clear_next_row:
        ADD     R6, #1
        SUB     R4, #1
        JMP.NE  clear_row

clear_exit:
        JMP     epilogue_done
        JMP     epilogue_done
