; ============================================================================
; sh_triangles.asm — Shader ID 14 (0x002E): Batch Filled 2D Triangle Rasterizer
; Buffer format: 8 words (16 bytes) per triangle: [x0, y0, x1, y1, x2, y2, color, pad]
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
        ADD     R0, R0                  ; first * 8 words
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

        ; Read 8 words: x0(R1), y0(R2), x1(R3), y1(R4), x2(R5), y2(R6), color(R7), pad
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R25
        MOV     R1, DATA0
        MOV     R2, DATA0
        MOV     R3, DATA0
        MOV     R4, DATA0
        MOV     R5, DATA0
        MOV     R6, DATA0
        MOV     R7, DATA0
        MOV     ZERO, DATA0

        LDI     R0, #0x8000
        TST     R7, R0
        JMP.NE  tri_next

        ; Subtract viewport camera (R14, R15)
        SUB     R1, R14
        SUB     R2, R15
        SUB     R3, R14
        SUB     R4, R15
        SUB     R5, R14
        SUB     R6, R15

        ; Sort vertices by Y: ensure y0(R2) <= y1(R4) <= y2(R6)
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

        ; Reject degenerate or offscreen Y
        CMP     R2, R6
        JMP.EQ  tri_next
        CMP     R6, R12
        JMP.LT  tri_next
        CMP     R2, R13
        JMP.GT  tri_next

        ; Set fill color B1
        MOV     BANK, #3
        MOV     B1, R7

        ; Compute long edge step (P0 -> P2): dy_02 = R6 - R2 > 0
        ; Store 16.16 step in R16 (int), R17 (frac)
        MOV     R8, R6
        SUB     R8, R2                  ; R8 = dy_02
        MOV     R9, R5
        SUB     R9, R1                  ; R9 = dx_02
        CALL    tri_calc_slope          ; in: R9=dx, R8=dy -> out: R18=step_i, R19=step_f
        MOV     R16, R18
        MOV     R17, R19

        ; Initialize long edge accumulator: cur_x0_i (R20) = x0 (R1), cur_x0_f (R21) = 0x8000
        ; Note: save R20/R21/R22/R23/R24/R25? Wait: R20=vp, R21=tbl, R22=first, R23=count, R24=bank, R25=off!
        ; Let's use R26..R31 or scratch! Wait: R31 is table_page. Let's save R20..R22 in scratch or reuse R14/R15 (camera already subtracted!)
        ; Free registers right now: R14, R15, R26, R27, R28, R29, R0, R8, R9!
        ; Keep: R10..R13 (vp bounds), R23 (count), R24 (src_bank), R25 (src_off), R30 (fb_page), R31 (table_page)

        ; Long edge state: R14 = x_long_i, R15 = x_long_f, R16 = step_long_i, R17 = step_long_f
        MOV     R14, R1
        LDI     R15, #0x8000

        ; --- UPPER HALF: y from y0 (R2) to y1 (R4) ---
        MOV     R8, R4
        SUB     R8, R2                  ; dy_01 = y1 - y0
        CMP     R8, #0
        JMP.LE  tri_lower_prep

        MOV     R9, R3
        SUB     R9, R1                  ; dx_01 = x1 - x0
        CALL    tri_calc_slope          ; out: R18 = step_short_i, R19 = step_short_f

        ; Short edge state: R26 = x_short_i, R27 = x_short_f
        MOV     R26, R1
        LDI     R27, #0x8000
        MOV     R28, R2                 ; cur_y = y0
        MOV     R29, R4                 ; end_y = y1

tri_upper_row:
        CMP     R28, R29
        JMP.GE  tri_lower_prep
        CALL    tri_draw_span
        ADD     R15, R17
        ADC     R14, R16
        ADD     R27, R19
        ADC     R26, R18
        ADD     R28, #1
        JMP     tri_upper_row

        ; --- LOWER HALF: y from y1 (R4) to y2 (R6) ---
tri_lower_prep:
        MOV     R8, R6
        SUB     R8, R4                  ; dy_12 = y2 - y1
        CMP     R8, #0
        JMP.LE  tri_next

        MOV     R9, R5
        SUB     R9, R3                  ; dx_12 = x2 - x1
        CALL    tri_calc_slope          ; out: R18 = step_short_i, R19 = step_short_f

        MOV     R26, R3                 ; x_short_i = x1
        LDI     R27, #0x8000
        MOV     R28, R4                 ; cur_y = y1
        MOV     R29, R6                 ; end_y = y2

tri_lower_row:
        CMP     R28, R29
        JMP.GE  tri_next
        CALL    tri_draw_span
        ADD     R15, R17
        ADC     R14, R16
        ADD     R27, R19
        ADC     R26, R18
        ADD     R28, #1
        JMP     tri_lower_row

tri_next:
        ADD     R25, #8                 ; next triangle (+16 bytes = +8 words)
        SUB     R23, #1
        JMP     tri_loop

tri_done:
        FLUSH   1
        JMP     epilogue_done

; ----------------------------------------------------------------------------
; tri_calc_slope: signed dx (R9) / unsigned dy (R8 > 0) -> R18 (int), R19 (frac)
; Clobbers: R0, R8, R9
; ----------------------------------------------------------------------------
tri_calc_slope:
        LDI     R0, #0                  ; sign flag: 0 = pos, 1 = neg
        CMP     R9, #0
        JMP.GE  tcs_pos
        LDI     R0, #1
        LDI     R18, #0
        SUB     R18, R9
        MOV     R9, R18                 ; R9 = |dx|
tcs_pos:
        ; Integer quotient R18 = R9 / R8, remainder R9 = R9 % R8
        LDI     R18, #0
tcs_int_loop:
        CMP     R9, R8
        JMP.LT  tcs_int_done
        SUB     R9, R8
        ADD     R18, #1
        JMP     tcs_int_loop
tcs_int_done:
        ; Fractional 16-bit R19 = (R9 << 16) / R8
        LDI     R19, #0
        LDI     R26, #16
tcs_frac_loop:
        ADD     R19, R19
        ADD     R9, R9
        CMP     R9, R8
        JMP.LT  tcs_frac_sk
        SUB     R9, R8
        ADD     R19, #1
tcs_frac_sk:
        SUB     R26, #1
        CMP     R26, #0
        JMP.NE  tcs_frac_loop

        ; Apply sign if dx < 0 (exact two complement without borrow ambiguity)
        CMP     R0, #0
        JMP.EQ  tcs_ret
        CMP     R19, #0
        JMP.EQ  tcs_neg_exact
        LDI     R0, #0
        SUB     R0, R19
        MOV     R19, R0
        LDI     R0, #-1
        SUB     R0, R18
        MOV     R18, R0
        JMP     tcs_ret
tcs_neg_exact:
        LDI     R0, #0
        SUB     R0, R18
        MOV     R18, R0
tcs_ret:
        RET

; ----------------------------------------------------------------------------
; tri_draw_span: fill horizontal span at Y=R28 between R14 and R26
; Clobbers: R0, R8, R9
; ----------------------------------------------------------------------------
tri_draw_span:
        CMP     R28, R12
        JMP.LT  tds_ret
        CMP     R28, R13
        JMP.GT  tds_ret

        MOV     R8, R14
        MOV     R9, R26
        CMP     R8, R9
        JMP.LE  tds_ord
        MOV     R8, R26
        MOV     R9, R14
tds_ord:
        ; Clip X to [R10..R11]
        CMP     R8, R10
        JMP.GE  tds_min_ok
        MOV     R8, R10
tds_min_ok:
        CMP     R9, R11
        JMP.LE  tds_max_ok
        MOV     R9, R11
tds_max_ok:
        SUB     R9, R8
        ADD     R9, #1                  ; span width
        JMP.LE  tds_ret

        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        MOV     BANK, #0
        MOV     XI1, R8
        MOV     YI1, R28
        LDI     R0, #tds_pix
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R9
tds_pix:
      L MOV     DATA1, ZERO
        NOP
tds_ret:
        RET
