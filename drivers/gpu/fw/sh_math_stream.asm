; ============================================================================
; sh_math_stream.asm — Mass Array & Strided Stream Math Shader (4-Channel SIMD)
;
; Args at 0x0FE0 (StreamMathArgs, 16 bytes):
;   word 0 (ROML): job_bank   (bank containing 32-byte MathJob struct)
;   word 1 (ROMH): job_offset (byte offset of MathJob, word-aligned)
; ============================================================================

sh_math_stream:
        LDI     R0, #0x0FE0
        MOV     ROMA, R0
        MOV     R10, ROML               ; word 0: job_bank
        MOV     R11, ROMH               ; word 1: job_offset

        ; Читаем 32-байтный MathJob (16 слов) по CH0
        MOV     BANK, #4
        MOV     MODE_PAGE0, R10
        MOV     PITCH0, #0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        SHR     R11, #1
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R11

        MOV     R24, DATA0              ; +0:  op
        MOV     R23, DATA0              ; +2:  count (N элементов)

        MOV     R8,  DATA0              ; +4:  a_bank
        MOV     R9,  DATA0              ; +6:  a_offset (bytes)
        MOV     R10, DATA0              ; +8:  a_stride (bytes)

        MOV     R11, DATA0              ; +10: b_bank
        MOV     R12, DATA0              ; +12: b_offset (bytes)
        MOV     R13, DATA0              ; +14: b_stride (bytes)

        MOV     R14, DATA0              ; +16: c_bank
        MOV     R15, DATA0              ; +18: c_offset (bytes)
        MOV     R16, DATA0              ; +20: c_stride (bytes)

        MOV     R17, DATA0              ; +22: dst_bank
        MOV     R18, DATA0              ; +24: dst_offset (bytes)
        MOV     R19, DATA0              ; +26: dst_stride (bytes)

        MOV     R20, DATA0              ; +28: scalar
        MOV     R21, DATA0              ; +30: scalar2

        CMP     R23, #0
        JMP.EQ  strm_done

        MOV     BANK, #4
        MOV     MODE_PAGE0, R8          ; CH0 = src_a
        MOV     PITCH0, #0
        MOV     MODE_PAGE1, R11         ; CH1 = src_b
        MOV     PITCH1, #0
        MOV     MODE_PAGE3, R14         ; CH3 = src_c
        MOV     PITCH3, #0
        MOV     MODE_PAGE2, R17         ; CH2 = dst
        MOV     PITCH2, #0

        SHR     R9, #1
        SHR     R12, #1
        SHR     R15, #1
        SHR     R18, #1

        MOV     R1, R10
        CALL    strm_asr1
        MOV     R10, R1

        MOV     R1, R13
        CALL    strm_asr1
        MOV     R13, R1

        MOV     R1, R16
        CALL    strm_asr1
        MOV     R16, R1

        MOV     R1, R19
        CALL    strm_asr1
        MOV     R19, R1

        MOV     BANK, #1
        MOV     DXI0, R10
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0

        MOV     DXI1, R13
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        MOV     DXI3, R16
        MOV     DYI3, #0
        MOV     DXF3, #0
        MOV     DYF3, #0

        MOV     DXI2, R19
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     BANK, #3
        MOV     ALU_CTL2, #0x0000

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R9
        MOV     YI1, #0
        MOV     XI1, R12
        MOV     YI3, #0
        MOV     XI3, R15
        MOV     YI2, #0
        MOV     XI2, R18

        LDI     R26, #0
        LDI     R27, #0

        CMP     R24, #0                 ; 0: VEC_ADD
        JMP.EQ  strm_vec_add
        CMP     R24, #1                 ; 1: VEC_SUB
        JMP.EQ  strm_vec_sub
        CMP     R24, #2                 ; 2: VEC_MUL (Q8.8)
        JMP.EQ  strm_vec_mul_q8
        CMP     R24, #3                 ; 3: VEC_MUL_LO (i16)
        JMP.EQ  strm_vec_mul_lo
        CMP     R24, #4                 ; 4: VEC_DIV (i16)
        JMP.EQ  strm_vec_div
        CMP     R24, #5                 ; 5: VEC_SCALE (Q8.8)
        JMP.EQ  strm_vec_scale
        CMP     R24, #6                 ; 6: VEC_MAC (Q8.8 + c)
        JMP.EQ  strm_vec_mac
        CMP     R24, #7                 ; 7: VEC_ABS
        JMP.EQ  strm_vec_abs
        CMP     R24, #8                 ; 8: VEC_CLAMP
        JMP.EQ  strm_vec_clamp
        CMP     R24, #9                 ; 9: VEC_DOT (-> i32)
        JMP.EQ  strm_vec_dot
        CMP     R24, #10                ; 10: VEC_DIST2 (-> u32)
        JMP.EQ  strm_vec_dist2
        JMP     strm_done

strm_vec_add:
        LDI     R0, #sva_loop
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R23
sva_loop:
        MOV     R1, DATA0
        MOV     R2, DATA1
        ADD     R1, R2
      L MOV     DATA2, R1
        JMP     strm_done

strm_vec_sub:
        LDI     R0, #svs_loop
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R23
svs_loop:
        MOV     R1, DATA0
        MOV     R2, DATA1
        SUB     R1, R2
      L MOV     DATA2, R1
        JMP     strm_done

strm_vec_mul_q8:
        MOV     R1, DATA0
        MOV     R2, DATA1
        CALL    math_fix8
        MOV     DATA2, R3
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_mul_q8
        JMP     strm_done

strm_vec_mul_lo:
        LDI     R0, #svml_loop
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R23
svml_loop:
        MOV     R1, DATA0
        MOV     R2, DATA1
        MUL     R1, R2
      L MOV     DATA2, R1
        JMP     strm_done

strm_vec_div:
        MOV     R1, DATA0
        MOV     R2, DATA1
        CALL    math_sdiv16
        MOV     DATA2, R3
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_div
        JMP     strm_done

strm_vec_scale:
        MOV     R1, DATA0
        MOV     R2, R20
        CALL    math_fix8
        MOV     DATA2, R3
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_scale
        JMP     strm_done

strm_vec_mac:
        MOV     R1, DATA0
        MOV     R2, DATA1
        CALL    math_fix8
        MOV     R4, DATA3
        ADD     R3, R4
        MOV     DATA2, R3
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_mac
        JMP     strm_done

strm_vec_abs:
        MOV     R1, DATA0
        CALL    math_abs16
        MOV     DATA2, R3
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_abs
        JMP     strm_done

strm_vec_clamp:
        MOV     R1, DATA0
        MOV     R2, R20
        MOV     R5, R21
        CALL    math_clamp16
        MOV     DATA2, R3
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_clamp
        JMP     strm_done

strm_vec_dot:
        MOV     R1, DATA0
        MOV     R2, DATA1
        CALL    math_smul32
        ADD     R26, R3
        ADC     R27, R4
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_dot
        MOV     DATA2, R26
        MOV     DATA2, R27
        JMP     strm_done

strm_vec_dist2:
        MOV     R1, DATA0
        MOV     R2, DATA1
        SUB     R1, R2
        MOV     R2, R1
        CALL    math_smul32
        ADD     R26, R3
        ADC     R27, R4
        SUB     R23, #1
        CMP     R23, #0
        JMP.NE  strm_vec_dist2
        MOV     DATA2, R26
        MOV     DATA2, R27
        JMP     strm_done

strm_done:
        JMP     epilogue_done

strm_asr1:
        LDI     R0, #0x8000
        TST     R1, R0
        JMP.EQ  sasr_pos
        SHR     R1, #1
        OR      R1, R0
        RET
sasr_pos:
        SHR     R1, #1
        RET
