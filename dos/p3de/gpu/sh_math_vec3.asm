; ============================================================================
; sh_math_vec3.asm — Direct 3D Vector & Trigonometry Shader (0x0FE0 -> CH0/CH2)
;
; Args at 0x0FE0 (Vec3MathArgs, 16 bytes):
;   word 0 (ROML): op         (0..7)
;   word 1 (ROMH): count      (number of vectors, 0 or 1 = single)
;   word 2 (ROML): src_bank   (input vectors bank)
;   word 3 (ROMH): src_offset (input byte offset)
;   word 4 (ROML): dst_bank   (output vectors bank; if 0 -> src_bank)
;   word 5 (ROMH): dst_offset (output byte offset)
;
; Input record per item (8 words = 16 bytes):
;   +0: ax, +2: ay, +4: az, +6: aw
;   +8: bx, +10: by, +12: bz, +14: bw
;
; Output record per item (4 words = 8 bytes):
;   +0: rx, +2: ry, +4: rz, +6: rw
; ============================================================================

sh_math_vec3:
        LDI     R0, #0x0FE0
        MOV     ROMA, R0
        MOV     R24, ROML               ; word 0: op
        MOV     R23, ROMH               ; word 1: count
        MOV     R10, ROML               ; word 2: src_bank
        MOV     R11, ROMH               ; word 3: src_offset
        MOV     R12, ROML               ; word 4: dst_bank
        MOV     R13, ROMH               ; word 5: dst_offset

        CMP     R23, #0
        JMP.NE  smv_cnt_ok
        LDI     R23, #1
smv_cnt_ok:
        CMP     R12, #0
        JMP.NE  smv_dst_ok
        MOV     R12, R10
smv_dst_ok:
        MOV     BANK, #4
        MOV     MODE_PAGE0, R10
        MOV     PITCH0, #0
        MOV     MODE_PAGE2, R12
        MOV     PITCH2, #0

        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     BANK, #3
        MOV     ALU_CTL2, #0x0000

        SHR     R11, #1
        SHR     R13, #1
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R11
        MOV     YI2, #0
        MOV     XI2, R13

smv_loop:
        CMP     R23, #0
        JMP.EQ  smv_done

        MOV     R8,  DATA0              ; ax
        MOV     R9,  DATA0              ; ay
        MOV     R10, DATA0              ; az
        MOV     R11, DATA0              ; aw
        MOV     R12, DATA0              ; bx
        MOV     R13, DATA0              ; by
        MOV     R14, DATA0              ; bz
        MOV     R15, DATA0              ; bw

        LDI     R16, #0
        LDI     R17, #0
        LDI     R18, #0
        LDI     R19, #0

        CMP     R24, #0                 ; 0: VEC_ADD3
        JMP.EQ  smv_op_add
        CMP     R24, #1                 ; 1: VEC_SUB3
        JMP.EQ  smv_op_sub
        CMP     R24, #2                 ; 2: VEC_SCALE3 (A * bx >> 8)
        JMP.EQ  smv_op_scale
        CMP     R24, #3                 ; 3: VEC_DOT3 (A . B -> i32)
        JMP.EQ  smv_op_dot
        CMP     R24, #4                 ; 4: VEC_CROSS3 (A x B >> 8)
        JMP.EQ  smv_op_cross
        CMP     R24, #5                 ; 5: VEC_LEN2 (|A|^2 -> u32)
        JMP.EQ  smv_op_len2
        CMP     R24, #6                 ; 6: VEC_SINCOS (ax -> sin, cos, -sin, 0)
        JMP.EQ  smv_op_sincos
        CMP     R24, #7                 ; 7: VEC_ROT3 (rotate A by angles B=(ax,ay,az))
        JMP.EQ  smv_op_rot3
        JMP     smv_write

smv_op_add:
        MOV     R16, R8
        ADD     R16, R12
        MOV     R17, R9
        ADD     R17, R13
        MOV     R18, R10
        ADD     R18, R14
        MOV     R19, R11
        ADD     R19, R15
        JMP     smv_write

smv_op_sub:
        MOV     R16, R8
        SUB     R16, R12
        MOV     R17, R9
        SUB     R17, R13
        MOV     R18, R10
        SUB     R18, R14
        MOV     R19, R11
        SUB     R19, R15
        JMP     smv_write

smv_op_scale:
        MOV     R1, R8
        MOV     R2, R12
        CALL    math_fix8
        MOV     R16, R3

        MOV     R1, R9
        MOV     R2, R12
        CALL    math_fix8
        MOV     R17, R3

        MOV     R1, R10
        MOV     R2, R12
        CALL    math_fix8
        MOV     R18, R3
        JMP     smv_write

smv_op_dot:
        MOV     R1, R8
        MOV     R2, R12
        CALL    math_smul32
        MOV     R16, R3
        MOV     R17, R4

        MOV     R1, R9
        MOV     R2, R13
        CALL    math_smul32
        ADD     R16, R3
        ADC     R17, R4

        MOV     R1, R10
        MOV     R2, R14
        CALL    math_smul32
        ADD     R16, R3
        ADC     R17, R4
        JMP     smv_write

smv_op_cross:
        MOV     R1, R9
        MOV     R2, R14
        CALL    math_fix8
        MOV     R16, R3
        MOV     R1, R10
        MOV     R2, R13
        CALL    math_fix8
        SUB     R16, R3

        MOV     R1, R10
        MOV     R2, R12
        CALL    math_fix8
        MOV     R17, R3
        MOV     R1, R8
        MOV     R2, R14
        CALL    math_fix8
        SUB     R17, R3

        MOV     R1, R8
        MOV     R2, R13
        CALL    math_fix8
        MOV     R18, R3
        MOV     R1, R9
        MOV     R2, R12
        CALL    math_fix8
        SUB     R18, R3
        JMP     smv_write

smv_op_len2:
        MOV     R1, R8
        MOV     R2, R8
        CALL    math_smul32
        MOV     R16, R3
        MOV     R17, R4

        MOV     R1, R9
        MOV     R2, R9
        CALL    math_smul32
        ADD     R16, R3
        ADC     R17, R4

        MOV     R1, R10
        MOV     R2, R10
        CALL    math_smul32
        ADD     R16, R3
        ADC     R17, R4
        JMP     smv_write

smv_op_sincos:
        MOV     R1, R8
        CALL    math_sincos256
        MOV     R16, R3
        MOV     R17, R4
        LDI     R18, #0
        SUB     R18, R3
        JMP     smv_write

smv_op_rot3:
        ; 1. Вокруг Z на az (R14)
        MOV     R1, R14
        CALL    math_sincos256          ; R3=sz, R4=cz
        MOV     R20, R3
        MOV     R21, R4

        MOV     R1, R8
        MOV     R2, R21
        CALL    math_fix8
        MOV     R22, R3
        MOV     R1, R9
        MOV     R2, R20
        CALL    math_fix8
        SUB     R22, R3                 ; x1

        MOV     R1, R8
        MOV     R2, R20
        CALL    math_fix8
        MOV     R25, R3
        MOV     R1, R9
        MOV     R2, R21
        CALL    math_fix8
        ADD     R25, R3                 ; y1
        MOV     R8, R22
        MOV     R9, R25

        ; 2. Вокруг Y на ay (R13)
        MOV     R1, R13
        CALL    math_sincos256          ; R3=sy, R4=cy
        MOV     R20, R3
        MOV     R21, R4

        MOV     R1, R8
        MOV     R2, R21
        CALL    math_fix8
        MOV     R22, R3
        MOV     R1, R10
        MOV     R2, R20
        CALL    math_fix8
        SUB     R22, R3                 ; x2

        MOV     R1, R8
        MOV     R2, R20
        CALL    math_fix8
        MOV     R25, R3
        MOV     R1, R10
        MOV     R2, R21
        CALL    math_fix8
        ADD     R25, R3                 ; z2
        MOV     R8, R22
        MOV     R10, R25

        ; 3. Вокруг X на ax (R12)
        MOV     R1, R12
        CALL    math_sincos256          ; R3=sx, R4=cx
        MOV     R20, R3
        MOV     R21, R4

        MOV     R1, R9
        MOV     R2, R21
        CALL    math_fix8
        MOV     R22, R3
        MOV     R1, R10
        MOV     R2, R20
        CALL    math_fix8
        SUB     R22, R3                 ; y3

        MOV     R1, R9
        MOV     R2, R20
        CALL    math_fix8
        MOV     R25, R3
        MOV     R1, R10
        MOV     R2, R21
        CALL    math_fix8
        ADD     R25, R3                 ; z3

        MOV     R16, R8
        MOV     R17, R22
        MOV     R18, R25

smv_write:
        MOV     DATA2, R16
        MOV     DATA2, R17
        MOV     DATA2, R18
        MOV     DATA2, R19

        SUB     R23, #1
        JMP     smv_loop

smv_done:
        JMP     epilogue_done
