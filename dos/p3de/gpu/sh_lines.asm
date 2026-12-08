; ============================================================================
; sh_lines.asm — Shader ID 12 (0x002C): Batch 2D Line Renderer (DDA)
; ============================================================================
sh_lines:
        CALL    prologue_args
        CALL    setup_viewport_ch1

        MOV     BANK, #4
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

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
        MOV     R1, R0
        ADD     R0, R0
        ADD     R0, R1
        ADD     R25, R0

        MOV     BANK, #4
        MOV     MODE_PAGE0, R24
        MOV     PITCH0, #0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0

ln_loop:
        CMP     R23, #0
        JMP.EQ  ln_done

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R25
        MOV     R1, DATA0               ; x0
        MOV     R2, DATA0               ; y0
        MOV     R3, DATA0               ; x1
        MOV     R4, DATA0               ; y1
        MOV     R5, DATA0               ; color
        MOV     ZERO, DATA0             ; pad

        LDI     R0, #0x8000
        TST     R5, R0
        JMP.NE  ln_next

        SUB     R1, R14
        SUB     R2, R15
        SUB     R3, R14
        SUB     R4, R15

        ; Bounding-box clipping to viewport R10..R13
        MOV     R6, R1
        CMP     R6, R3
        JMP.LE  ln_bx0
        MOV     R6, R3
ln_bx0:
        CMP     R6, R11
        JMP.GT  ln_next

        MOV     R6, R1
        CMP     R6, R3
        JMP.GE  ln_bx1
        MOV     R6, R3
ln_bx1:
        CMP     R6, R10
        JMP.LT  ln_next

        MOV     R6, R2
        CMP     R6, R4
        JMP.LE  ln_by0
        MOV     R6, R4
ln_by0:
        CMP     R6, R13
        JMP.GT  ln_next

        MOV     R6, R2
        CMP     R6, R4
        JMP.GE  ln_by1
        MOV     R6, R4
ln_by1:
        CMP     R6, R12
        JMP.LT  ln_next

        MOV     BANK, #3
        MOV     B1, R5

        ; Save x0, y0 in R28, R29
        MOV     R28, R1
        MOV     R29, R2

        ; dx = x1 - x0 -> adx (R7), sx (R8)
        MOV     R6, R3
        SUB     R6, R1
        LDI     R8, #1
        MOV     R7, R6
        CMP     R6, #0
        JMP.GE  ln_dx_pos
        LDI     R8, #-1
        LDI     R7, #0
        SUB     R7, R6
ln_dx_pos:

        ; dy = y1 - y0 -> ady (R9), sy (R16)
        MOV     R6, R4
        SUB     R6, R2
        LDI     R16, #1
        MOV     R9, R6
        CMP     R6, #0
        JMP.GE  ln_dy_pos
        LDI     R16, #-1
        LDI     R9, #0
        SUB     R9, R6
ln_dy_pos:

        CMP     R7, R9
        JMP.LT  ln_steep

        ; --- Flat line (adx >= ady): frac = (ady << 16) / adx ---
        LDI     R3, #0
        CMP     R7, #0
        JMP.EQ  ln_flat_div_ok
        MOV     R4, R9
        LDI     R5, #16
ln_div_f:
        ADD     R3, R3
        ADD     R4, R4
        CMP     R4, R7
        JMP.LT  ln_div_f_sk
        SUB     R4, R7
        ADD     R3, #1
ln_div_f_sk:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  ln_div_f
ln_flat_div_ok:

        MOV     BANK, #1
        MOV     DXI1, R8
        MOV     DXF1, #0
        CMP     R16, #0
        JMP.LT  ln_flat_neg_y
        MOV     DYI1, #0
        MOV     DYF1, R3
        JMP     ln_flat_draw
ln_flat_neg_y:
        CMP     R3, #0
        JMP.EQ  ln_flat_neg_y0
        LDI     R0, #0
        SUB     R0, R3
        MOV     DYF1, R0
        LDI     R0, #-1
        MOV     DYI1, R0
        JMP     ln_flat_draw
ln_flat_neg_y0:
        MOV     DYI1, #0
        MOV     DYF1, #0

ln_flat_draw:
        MOV     BANK, #0
        LDI     R0, #0x8000
        MOV     XF1, R0
        MOV     YF1, R0
        MOV     XI1, R28
        MOV     YI1, R29

        ADD     R7, #1
        LDI     R0, #ln_pix_flat
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R7
ln_pix_flat:
      L MOV     DATA1, ZERO
        NOP
        JMP     ln_next

        ; --- Steep line (ady > adx): frac = (adx << 16) / ady ---
ln_steep:
        LDI     R3, #0
        MOV     R4, R7
        LDI     R5, #16
ln_div_s:
        ADD     R3, R3
        ADD     R4, R4
        CMP     R4, R9
        JMP.LT  ln_div_s_sk
        SUB     R4, R9
        ADD     R3, #1
ln_div_s_sk:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  ln_div_s

        MOV     BANK, #1
        MOV     DYI1, R16
        MOV     DYF1, #0
        CMP     R8, #0
        JMP.LT  ln_steep_neg_x
        MOV     DXI1, #0
        MOV     DXF1, R3
        JMP     ln_steep_draw
ln_steep_neg_x:
        CMP     R3, #0
        JMP.EQ  ln_steep_neg_x0
        LDI     R0, #0
        SUB     R0, R3
        MOV     DXF1, R0
        LDI     R0, #-1
        MOV     DXI1, R0
        JMP     ln_steep_draw
ln_steep_neg_x0:
        MOV     DXI1, #0
        MOV     DXF1, #0

ln_steep_draw:
        MOV     BANK, #0
        LDI     R0, #0x8000
        MOV     XF1, R0
        MOV     YF1, R0
        MOV     XI1, R28
        MOV     YI1, R29

        ADD     R9, #1
        LDI     R0, #ln_pix_steep
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R9
ln_pix_steep:
      L MOV     DATA1, ZERO

ln_next:
        ADD     R25, #6
        SUB     R23, #1
        JMP     ln_loop

ln_done:
        FLUSH   1
        JMP     epilogue_done
