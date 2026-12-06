; ============================================================================
; sh_bitmap.asm — Shader ID 17: Flat Bitmap / Texture Layer Renderer
; ============================================================================
sh_bitmap:
        CALL    prologue_args
        MOV     R0, R5
        SHR     R0, #8
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R25, DATA0              ; +6: src_bank (bitmap bank)
        MOV     R19, DATA0              ; +8: src_offset (bitmap byte offset)
        MOV     ZERO, DATA0             ; +10: dst_bank
        MOV     ZERO, DATA0             ; +12: dst_offset
        MOV     R27, DATA0              ; +14: w (bmp_w)
        MOV     R28, DATA0              ; +16: h (bmp_h)

        MOV     R20, R11
        SUB     R20, R10
        ADD     R20, #1
        JMP.LE  bmp_exit

        MOV     R21, R13
        SUB     R21, R12
        ADD     R21, #1
        JMP.LE  bmp_exit

        MOV     BANK, #3
        TST     R4, #0x0002
        JMP.NE  bmp_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     bmp_pen_ok
bmp_opaque:
        MOV     ALU_CTL1, #0x0000
bmp_pen_ok:
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R25
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, R27

        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     R29, R27
        SUB     R29, #1
        MOV     R30, R28
        SUB     R30, #1

        LDI     R0, #bmp_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R6, R9
        MOV     R7, R12

bmp_row_loop:
        MOV     R1, R6
        TST     R4, #0x0008
        JMP.EQ  bmp_no_wrap_y
        AND     R1, R30
        JMP     bmp_y_ok
bmp_no_wrap_y:
        CMP     R1, #0
        JMP.LT  bmp_next_row
        CMP     R1, R28
        JMP.GE  bmp_next_row
bmp_y_ok:
        MOV     R2, R1
        MUL     R2, R27
        ADD     R2, R19

        MOV     R3, R8
        TST     R4, #0x0004
        JMP.EQ  bmp_set_pos
        AND     R3, R29

bmp_set_pos:
        ADD     R2, R3
        MOV     BANK, #0
        MOV     XI2, R2
        MOV     YI2, #0
        MOV     XI1, R10
        MOV     YI1, R7
        MOV     LOOP_CNT, R20

bmp_pix_loop:
        MOV     R0, DATA2
        L MOV   DATA1, R0

bmp_next_row:
        ADD     R6, #1
        ADD     R7, #1
        SUB     R21, #1
        JMP.NE  bmp_row_loop

bmp_exit:
        RET
