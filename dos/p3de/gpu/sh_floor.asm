; ============================================================================
; sh_floor.asm — Shader ID 18: Mode 7 Affine / Perspective Floor Layer
; ============================================================================
sh_floor:
        CALL    prologue_args
        MOV     BANK, #4
        MOV     MODE_PAGE0, R27
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R0, R26
        ADD     R0, #8
        MOV     XI0, R0

        MOV     R16, DATA0              ; u0_frac
        MOV     R17, DATA0              ; u0_int
        MOV     R18, DATA0              ; v0_frac
        MOV     R19, DATA0              ; v0_int
        MOV     R20, DATA0              ; du_dx_frac
        MOV     R21, DATA0              ; du_dx_int
        MOV     R22, DATA0              ; dv_dx_frac
        MOV     R23, DATA0              ; dv_dx_int

        MOV     R0, R5
        SHR     R0, #8
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R24, DATA0              ; +6: src_bank (texture bank)
        MOV     ZERO, DATA0             ; +8: src_offset
        MOV     ZERO, DATA0             ; +10: dst_bank
        MOV     ZERO, DATA0             ; +12: dst_offset
        MOV     R25, DATA0              ; +14: w (tex_w = PITCH2)

        MOV     R6, R11
        SUB     R6, R10
        ADD     R6, #1
        JMP.LE  floor_exit

        MOV     R7, R13
        SUB     R7, R12
        ADD     R7, #1
        JMP.LE  floor_exit

        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R24
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, R25

        MOV     BANK, #3
        TST     R4, #0x0002
        JMP.NE  floor_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     floor_pen_ok
floor_opaque:
        MOV     ALU_CTL1, #0x0000
floor_pen_ok:
        LDI     R28, #1
        TST     R4, #0x0040
        JMP.EQ  floor_step_ok
        LDI     R28, #2
        SHR     R6, #1
        ADD     R20, R20
        ADC     R21, R21
        ADD     R22, R22
        ADC     R23, R23

floor_step_ok:
        MOV     BANK, #1
        MOV     DXI1, R28
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        MOV     DXF2, R20
        MOV     DXI2, R21
        MOV     DYF2, R22
        MOV     DYI2, R23

        LDI     R0, #floor_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R29, R12

floor_row_loop:
        MOV     BANK, #0
        MOV     XF2, R16
        MOV     XI2, R17
        MOV     YF2, R18
        MOV     YI2, R19

        MOV     XI1, R10
        MOV     YI1, R29
        MOV     LOOP_CNT, R6

floor_pix_loop:
        MOV     R0, DATA2
        L MOV   DATA1, R0

        ADD     R17, R8
        ADD     R19, R9
        ADD     R29, #1
        SUB     R7, #1
        JMP.NE  floor_row_loop

floor_exit:
        RET
