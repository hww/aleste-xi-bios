; ============================================================================
; math.inc — Internal GPU Math Subroutines for Shaders
; ============================================================================

; Квадрант синуса 0..63 (0..90 deg), масштаб Q8.8 (256 = 1.0)
; В ROM каждое слово адреса ROMA содержит пару 16-битных значений (ROML, ROMH)
math_sin_q1:
        .dw   0,   6,  13,  19,  25,  31,  38,  44
        .dw  50,  56,  62,  68,  74,  80,  86,  92
        .dw  98, 104, 109, 115, 121, 126, 132, 137
        .dw 142, 147, 152, 157, 162, 167, 172, 177
        .dw 181, 185, 190, 194, 198, 202, 206, 209
        .dw 213, 216, 220, 223, 226, 229, 231, 234
        .dw 237, 239, 241, 243, 245, 247, 248, 250
        .dw 251, 252, 253, 254, 255, 255, 256, 256
        .dw 256                         ; idx 64 = 90 deg (1.0)


; ----------------------------------------------------------------------------
; math_umul32: Unsigned 16 x 16 -> 32-bit multiply (поправка для signed MUL)
;   In:  R1 = a (u16), R2 = b (u16)
;   Out: R3 = lo (u16), R4 = hi (u16)
;   Clobbers: R0
; ----------------------------------------------------------------------------
math_umul32:
        MOV     R3, R1
        MUL     R3, R2
        MOV     R4, MHI
        LDI     R0, #0x8000
        TST     R1, R0
        JMP.EQ  m_umul_chk_b
        ADD     R4, R2          ; если a >= 32768, прибавляем b к старшему слову
m_umul_chk_b:
        TST     R2, R0
        JMP.EQ  m_umul_done
        ADD     R4, R1          ; если b >= 32768, прибавляем a к старшему слову
m_umul_done:
        RET

; ----------------------------------------------------------------------------
; math_smul32: Signed 16 x 16 -> 32-bit multiply
;   In:  R1 = a (i16), R2 = b (i16)
;   Out: R3 = lo (u16), R4 = hi (i16)
;   Clobbers: R0, R5, R6
; ----------------------------------------------------------------------------
math_smul32:
        LDI     R5, #0                  ; знак результата (0 = +, 1 = -)
        MOV     R6, R1
        LDI     R0, #0x8000
        TST     R6, R0
        JMP.EQ  m_smul_a_ok
        LDI     R1, #0
        SUB     R1, R6
        LDI     R5, #1
m_smul_a_ok:
        MOV     R6, R2
        TST     R6, R0
        JMP.EQ  m_smul_b_ok
        LDI     R2, #0
        SUB     R2, R6
        CMP     R5, #0
        JMP.EQ  m_smul_set_neg
        LDI     R5, #0
        JMP     m_smul_b_ok
m_smul_set_neg:
        LDI     R5, #1
m_smul_b_ok:
        MOV     R3, R1
        MUL     R3, R2
        MOV     R4, MHI
        CMP     R5, #0
        JMP.EQ  m_smul_done
        ; Инверсия знака 32-битного результата (R4:R3 = -R4:R3)
        LDI     R0, #0
        SUB     R0, R3
        MOV     R3, R0
        LDI     R0, #0
        SUB     R0, R4
        MOV     R4, R0
        CMP     R3, #0
        JMP.EQ  m_smul_done
        SUB     R4, #1
m_smul_done:
        RET

; ----------------------------------------------------------------------------
; math_div16: Unsigned 16 / 16 division
;   In:  R1 = dividend (u16), R2 = divisor (u16)
;   Out: R3 = quotient (u16), R4 = remainder (u16)
;   Clobbers: R0, R1, R5
; ----------------------------------------------------------------------------
math_div16:
        CMP     R2, #0
        JMP.NE  m_div16_go
        LDI     R3, #0xFFFF
        LDI     R4, #0
        RET
m_div16_go:
        LDI     R3, #0
        LDI     R4, #0
        LDI     R5, #16
m_div16_loop:
        ADD     R4, R4
        LDI     R0, #0x8000
        TST     R1, R0
        JMP.EQ  m_div16_nb
        ADD     R4, #1
m_div16_nb:
        ADD     R1, R1
        ADD     R3, R3
        CMP     R4, R2
        JMP.LT  m_div16_sk
        SUB     R4, R2
        ADD     R3, #1
m_div16_sk:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  m_div16_loop
        RET

; ----------------------------------------------------------------------------
; math_sdiv16: Signed 16 / 16 division
;   In:  R1 = dividend (i16), R2 = divisor (i16)
;   Out: R3 = quotient (i16), R4 = remainder (i16)
;   Clobbers: R0, R1, R2, R5, R6, R7
; ----------------------------------------------------------------------------
math_sdiv16:
        CMP     R2, #0
        JMP.NE  m_sdiv_chk
        LDI     R3, #0x7FFF
        LDI     R4, #0
        RET
m_sdiv_chk:
        LDI     R6, #0                  ; знак частного
        LDI     R7, #0                  ; знак остатка
        LDI     R0, #0x8000
        TST     R1, R0
        JMP.EQ  m_sdiv_a_ok
        MOV     R5, R1
        LDI     R1, #0
        SUB     R1, R5
        LDI     R6, #1
        LDI     R7, #1
m_sdiv_a_ok:
        TST     R2, R0
        JMP.EQ  m_sdiv_b_ok
        MOV     R5, R2
        LDI     R2, #0
        SUB     R2, R5
        CMP     R6, #0
        JMP.EQ  m_sdiv_q_neg
        LDI     R6, #0
        JMP     m_sdiv_b_ok
m_sdiv_q_neg:
        LDI     R6, #1
m_sdiv_b_ok:
        ; Встроенный цикл беззнакового деления |R1| / |R2| (без CALL!)
        LDI     R3, #0
        LDI     R4, #0
        LDI     R5, #16
m_sdiv_loop:
        ADD     R4, R4
        LDI     R0, #0x8000
        TST     R1, R0
        JMP.EQ  m_sdiv_nb
        ADD     R4, #1
m_sdiv_nb:
        ADD     R1, R1
        ADD     R3, R3
        CMP     R4, R2
        JMP.LT  m_sdiv_sk
        SUB     R4, R2
        ADD     R3, #1
m_sdiv_sk:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  m_sdiv_loop

        ; Восстанавливаем знаки частного и остатка
        CMP     R6, #0
        JMP.EQ  m_sdiv_q_ok
        MOV     R5, R3
        LDI     R3, #0
        SUB     R3, R5
m_sdiv_q_ok:
        CMP     R7, #0
        JMP.EQ  m_sdiv_done
        MOV     R5, R4
        LDI     R4, #0
        SUB     R4, R5
m_sdiv_done:
        RET

; ----------------------------------------------------------------------------
; math_fdiv16: Fractional 16-bit DDA step ((R1 << 16) / R2)
;   In:  R1 = numerator (0 <= R1 <= R2), R2 = denominator (u16 > 0)
;   Out: R3 = 16-bit fraction (0..65535), R4 = remainder
;   Clobbers: R5
; ----------------------------------------------------------------------------
math_fdiv16:
        CMP     R2, #0
        JMP.NE  m_fdiv_go
        LDI     R3, #0
        LDI     R4, #0
        RET
m_fdiv_go:
        LDI     R3, #0
        MOV     R4, R1
        LDI     R5, #16
m_fdiv_loop:
        ADD     R3, R3
        ADD     R4, R4
        CMP     R4, R2
        JMP.LT  m_fdiv_sk
        SUB     R4, R2
        ADD     R3, #1
m_fdiv_sk:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  m_fdiv_loop
        RET

; ----------------------------------------------------------------------------
; math_fix8: Signed 8.8 fixed-point multiply ((R1 * R2) >> 8)
;   In:  R1 = i16, R2 = i16
;   Out: R3 = (R1 * R2) >> 8 (i16)
;   Clobbers: R0, R4
; ----------------------------------------------------------------------------
math_fix8:
        MOV     R3, R1
        MUL     R3, R2
        MOV     R4, MHI
        LDI     R0, #256
        MUL     R4, R0
        SHR     R3, #8
        OR      R3, R4
        RET

; ----------------------------------------------------------------------------
; math_abs16: Signed 16-bit absolute value
;   In:  R1 = i16
;   Out: R3 = |R1| (u16)
;   Clobbers: R0
; ----------------------------------------------------------------------------
math_abs16:
        MOV     R3, R1
        LDI     R0, #0x8000
        TST     R3, R0
        JMP.EQ  m_abs_done
        LDI     R3, #0
        SUB     R3, R1
m_abs_done:
        RET

; ----------------------------------------------------------------------------
; math_clamp16: Signed 16-bit clamp(val, min, max)
;   In:  R1 = val (i16), R2 = min (i16), R5 = max (i16)
;   Out: R3 = clamped (i16)
; ----------------------------------------------------------------------------
math_clamp16:
        MOV     R3, R1
        CMP     R3, R2
        JMP.GE  m_cl_hi
        MOV     R3, R2
        RET
m_cl_hi:
        CMP     R3, R5
        JMP.LE  m_cl_done
        MOV     R3, R5
m_cl_done:
        RET

; ----------------------------------------------------------------------------
; math_sin256: Signed Q8.8 sine for angle 0..255 (-256..+256)
;   In:  R1 = angle (0..255)
;   Out: R3 = sin(angle) in Q8.8 (-256..+256)
;   Clobbers: R0, R4, R5
; ----------------------------------------------------------------------------
math_sin256:
        MOV     R4, R1
        AND     R4, #0x00FF
        LDI     R5, #0
        CMP     R4, #128
        JMP.LT  msin_q_chk
        SUB     R4, #128
        LDI     R5, #1
msin_q_chk:
        CMP     R4, #64
        JMP.LT  msin_idx_ok
        LDI     R0, #127
        SUB     R0, R4
        MOV     R4, R0
msin_idx_ok:
        MOV     R0, R4
        AND     R0, #1
        SHR     R4, #1
        LDI     R3, #math_sin_q1
        ADD     R3, R4
        MOV     ROMA, R3
        CMP     R0, #0
        JMP.NE  msin_odd
        MOV     R3, ROML
        JMP     msin_sign
msin_odd:
        MOV     R3, ROMH
msin_sign:
        CMP     R5, #0
        JMP.EQ  msin_done
        LDI     R0, #0
        SUB     R0, R3
        MOV     R3, R0
msin_done:
        RET

; ----------------------------------------------------------------------------
; math_sincos256: Signed Q8.8 sin & cos for angle 0..255
;   In:  R1 = angle (0..255)
;   Out: R3 = sin(angle), R4 = cos(angle) (Q8.8: -256..+256)
;   Clobbers: R0, R1, R5, R6
; ----------------------------------------------------------------------------
math_sincos256:
        ; --- Вычисляем SIN(R1) -> сохраняем в R6 ---
        MOV     R7, R1
        AND     R7, #0x00FF
        LDI     R5, #0
        CMP     R7, #128
        JMP.LT  msc_sin_q
        SUB     R7, #128
        LDI     R5, #1
msc_sin_q:
        CMP     R7, #64
        JMP.LT  msc_sin_idx
        LDI     R0, #127
        SUB     R0, R7
        MOV     R7, R0
msc_sin_idx:
        MOV     R0, R7
        AND     R0, #1
        SHR     R7, #1
        LDI     R6, #math_sin_q1
        ADD     R6, R7
        MOV     ROMA, R6
        CMP     R0, #0
        JMP.NE  msc_sin_odd
        MOV     R6, ROML
        JMP     msc_sin_sgn
msc_sin_odd:
        MOV     R6, ROMH
msc_sin_sgn:
        CMP     R5, #0
        JMP.EQ  msc_cos_start
        LDI     R0, #0
        SUB     R0, R6
        MOV     R6, R0

msc_cos_start:
        ; --- Вычисляем COS(R1) = SIN(R1 + 64) -> R4 ---
        MOV     R7, R1
        ADD     R7, #64
        AND     R7, #0x00FF
        LDI     R5, #0
        CMP     R7, #128
        JMP.LT  msc_cos_q
        SUB     R7, #128
        LDI     R5, #1
msc_cos_q:
        CMP     R7, #64
        JMP.LT  msc_cos_idx
        LDI     R0, #128
        SUB     R0, R7
        MOV     R7, R0
msc_cos_idx:
        MOV     R0, R7
        AND     R0, #1
        SHR     R7, #1
        LDI     R4, #math_sin_q1
        ADD     R4, R7
        MOV     ROMA, R4
        CMP     R0, #0
        JMP.NE  msc_cos_odd
        MOV     R4, ROML
        JMP     msc_cos_sgn
msc_cos_odd:
        MOV     R4, ROMH
msc_cos_sgn:
        CMP     R5, #0
        JMP.EQ  msc_done
        LDI     R0, #0
        SUB     R0, R4
        MOV     R4, R0

msc_done:
        MOV     R3, R6                  ; R3 = sin, R4 = cos
        RET