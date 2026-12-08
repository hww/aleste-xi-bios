; ============================================================================
; sh_triangles.asm — Shader ID 14 (0x002E): Batch Filled 2D Triangle Rasterizer
; ============================================================================
sh_triangles:
        CALL    prologue_args
        CALL    setup_viewport_ch1

        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0010

        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: total count
        MOV     R24, DATA0              ; +6: src_bank
        MOV     R25, DATA0              ; +8: src_offset (bytes)

        SHR     R25, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R25, R0

        MOV     BANK, #4
        MOV     MODE_PAGE0, R24
        MOV     PITCH0, #0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0

tri_loop:
        CMP     R23, #0
        JMP.EQ  tri_done

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R25
        MOV     R1, DATA0               ; x0
        MOV     R2, DATA0               ; y0
        MOV     R3, DATA0               ; x1
        MOV     R4, DATA0               ; y1
        MOV     R5, DATA0               ; x2
        MOV     R6, DATA0               ; y2
        MOV     R7, DATA0               ; color
        MOV     ZERO, DATA0             ; pad

        LDI     R0, #0x8000
        TST     R7, R0
        JMP.NE  tri_next

        SUB     R1, R14
        SUB     R2, R15
        SUB     R3, R14
        SUB     R4, R15
        SUB     R5, R14
        SUB     R6, R15

        ; Bias Y by +1024 for unsigned-safe sort & bounds check
        LDI     R0, #1024
        ADD     R2, R0
        ADD     R4, R0
        ADD     R6, R0

        ; Sort vertices by Y: y0(R2) <= y1(R4) <= y2(R6)
        CMP     R2, R4
        JMP.LE  tri_s01_ok
        MOV     R0, R1
        MOV     R1, R3
        MOV     R3, R0
        MOV     R0, R2
        MOV     R2, R4
        MOV     R4, R0
tri_s01_ok:
        CMP     R4, R6
        JMP.LE  tri_s12_ok
        MOV     R0, R3
        MOV     R3, R5
        MOV     R5, R0
        MOV     R0, R4
        MOV     R4, R6
        MOV     R6, R0
tri_s12_ok:
        CMP     R2, R4
        JMP.LE  tri_sort_done
        MOV     R0, R1
        MOV     R1, R3
        MOV     R3, R0
        MOV     R0, R2
        MOV     R2, R4
        MOV     R4, R0
tri_sort_done:

        LDI     R0, #1024
        SUB     R2, R0
        SUB     R4, R0
        SUB     R6, R0
        CMP     R2, R6
        JMP.EQ  tri_next

        MOV     BANK, #3
        MOV     B1, R7

        ; --- Long edge slope P0 -> P2 (R9 = x2-x0, R8 = y2-y0 > 0) ---
        MOV     R8, R6
        SUB     R8, R2
        MOV     R9, R5
        SUB     R9, R1
        LDI     R0, #0
        CMP     R9, #0
        JMP.GE  t02_pos
        LDI     R0, #1
        LDI     R16, #0
        SUB     R16, R9
        MOV     R9, R16
t02_pos:
        LDI     R16, #0
t02_int:
        CMP     R9, R8
        JMP.LT  t02_int_ok
        SUB     R9, R8
        ADD     R16, #1
        JMP     t02_int
t02_int_ok:
        LDI     R17, #0
        LDI     R20, #16
t02_frac:
        ADD     R17, R17
        ADD     R9, R9
        CMP     R9, R8
        JMP.LT  t02_frac_sk
        SUB     R9, R8
        ADD     R17, #1
t02_frac_sk:
        SUB     R20, #1
        CMP     R20, #0
        JMP.NE  t02_frac

        CMP     R0, #0
        JMP.EQ  t02_done
        CMP     R17, #0
        JMP.EQ  t02_neg_ex
        LDI     R0, #0
        SUB     R0, R17
        MOV     R17, R0
        LDI     R0, #-1
        SUB     R0, R16
        MOV     R16, R0
        JMP     t02_done
t02_neg_ex:
        LDI     R0, #0
        SUB     R0, R16
        MOV     R16, R0
t02_done:

        MOV     R14, R1
        LDI     R15, #0x8000

        ; --- UPPER HALF: y0 .. y1 ---
        MOV     R8, R4
        SUB     R8, R2
        CMP     R8, #0
        JMP.LE  tri_lower_prep

        MOV     R9, R3
        SUB     R9, R1
        LDI     R0, #0
        CMP     R9, #0
        JMP.GE  t01_pos
        LDI     R0, #1
        LDI     R18, #0
        SUB     R18, R9
        MOV     R9, R18
t01_pos:
        LDI     R18, #0
t01_int:
        CMP     R9, R8
        JMP.LT  t01_int_ok
        SUB     R9, R8
        ADD     R18, #1
        JMP     t01_int
t01_int_ok:
        LDI     R19, #0
        LDI     R20, #16
t01_frac:
        ADD     R19, R19
        ADD     R9, R9
        CMP     R9, R8
        JMP.LT  t01_frac_sk
        SUB     R9, R8
        ADD     R19, #1
t01_frac_sk:
        SUB     R20, #1
        CMP     R20, #0
        JMP.NE  t01_frac

        CMP     R0, #0
        JMP.EQ  t01_done
        CMP     R19, #0
        JMP.EQ  t01_neg_ex
        LDI     R0, #0
        SUB     R0, R19
        MOV     R19, R0
        LDI     R0, #-1
        SUB     R0, R18
        MOV     R18, R0
        JMP     t01_done
t01_neg_ex:
        LDI     R0, #0
        SUB     R0, R18
        MOV     R18, R0
t01_done:

        MOV     R26, R1
        LDI     R27, #0x8000
        MOV     R28, R2
        MOV     R29, R4

tri_upper_row:
        CMP     R28, R29
        JMP.GE  tri_lower_prep

        LDI     R0, #0x8000
        TST     R28, R0
        JMP.NE  tu_step
        CMP     R28, R12
        JMP.LT  tu_step
        CMP     R28, R13
        JMP.GT  tu_step

        LDI     R0, #1024
        MOV     R8, R14
        ADD     R8, R0
        MOV     R9, R26
        ADD     R9, R0
        CMP     R8, R9
        JMP.LE  tu_ord
        MOV     R20, R8
        MOV     R8, R9
        MOV     R9, R20
tu_ord:
        MOV     R20, R10
        ADD     R20, R0
        CMP     R8, R20
        JMP.GE  tu_min_ok
        MOV     R8, R20
tu_min_ok:
        MOV     R20, R11
        ADD     R20, R0
        CMP     R9, R20
        JMP.LE  tu_max_ok
        MOV     R9, R20
tu_max_ok:
        SUB     R9, R8
        ADD     R9, #1 !f
        JMP.LE  tu_step
        SUB     R8, R0

        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     BANK, #0
        MOV     XI1, R8
        MOV     YI1, R28
        LDI     R0, #tu_pix
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R9
tu_pix:
      L MOV     DATA1, ZERO
        NOP

tu_step:
        ADD     R15, R17 !f
        ADC     R14, R16
        ADD     R27, R19 !f
        ADC     R26, R18
        ADD     R28, #1
        JMP     tri_upper_row

        ; --- LOWER HALF: y1 .. y2 ---
tri_lower_prep:
        MOV     R8, R6
        SUB     R8, R4
        CMP     R8, #0
        JMP.LE  tri_next

        MOV     R9, R5
        SUB     R9, R3
        LDI     R0, #0
        CMP     R9, #0
        JMP.GE  t12_pos
        LDI     R0, #1
        LDI     R18, #0
        SUB     R18, R9
        MOV     R9, R18
t12_pos:
        LDI     R18, #0
t12_int:
        CMP     R9, R8
        JMP.LT  t12_int_ok
        SUB     R9, R8
        ADD     R18, #1
        JMP     t12_int
t12_int_ok:
        LDI     R19, #0
        LDI     R20, #16
t12_frac:
        ADD     R19, R19
        ADD     R9, R9
        CMP     R9, R8
        JMP.LT  t12_frac_sk
        SUB     R9, R8
        ADD     R19, #1
t12_frac_sk:
        SUB     R20, #1
        CMP     R20, #0
        JMP.NE  t12_frac

        CMP     R0, #0
        JMP.EQ  t12_done
        CMP     R19, #0
        JMP.EQ  t12_neg_ex
        LDI     R0, #0
        SUB     R0, R19
        MOV     R19, R0
        LDI     R0, #-1
        SUB     R0, R18
        MOV     R18, R0
        JMP     t12_done
t12_neg_ex:
        LDI     R0, #0
        SUB     R0, R18
        MOV     R18, R0
t12_done:

        MOV     R26, R3
        LDI     R27, #0x8000
        MOV     R28, R4
        MOV     R29, R6

tri_lower_row:
        CMP     R28, R29
        JMP.GE  tri_next

        LDI     R0, #0x8000
        TST     R28, R0
        JMP.NE  tl_step
        CMP     R28, R12
        JMP.LT  tl_step
        CMP     R28, R13
        JMP.GT  tl_step

        LDI     R0, #1024
        MOV     R8, R14
        ADD     R8, R0
        MOV     R9, R26
        ADD     R9, R0
        CMP     R8, R9
        JMP.LE  tl_ord
        MOV     R20, R8
        MOV     R8, R9
        MOV     R9, R20
tl_ord:
        MOV     R20, R10
        ADD     R20, R0
        CMP     R8, R20
        JMP.GE  tl_min_ok
        MOV     R8, R20
tl_min_ok:
        MOV     R20, R11
        ADD     R20, R0
        CMP     R9, R20
        JMP.LE  tl_max_ok
        MOV     R9, R20
tl_max_ok:
        SUB     R9, R8
        ADD     R9, #1 !f
        JMP.LE  tl_step
        SUB     R8, R0

        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     BANK, #0
        MOV     XI1, R8
        MOV     YI1, R28
        LDI     R0, #tl_pix
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R9
tl_pix:
      L MOV     DATA1, ZERO
        NOP

tl_step:
        ADD     R15, R17 !f
        ADC     R14, R16
        ADD     R27, R19 !f
        ADC     R26, R18
        ADD     R28, #1
        JMP     tri_lower_row

tri_next:
        ADD     R25, #8
        SUB     R23, #1
        JMP     tri_loop

tri_done:
        FLUSH   1
        JMP     epilogue_done
