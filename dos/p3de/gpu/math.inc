; ============================================================================
; math.inc — Internal GPU Math Subroutines for Shaders
; ============================================================================

; math_div16: Unsigned 16 / 16 division
;   In:  R1 = dividend (u16), R2 = divisor (u16)
;   Out: R3 = quotient (u16), R4 = remainder (u16)
;   Clobbers: R0, R1, R5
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

; math_fdiv16: Fractional 16-bit DDA step ((R1 << 16) / R2)
;   In:  R1 = numerator (0 <= R1 <= R2), R2 = denominator (u16 > 0)
;   Out: R3 = 16-bit fraction (0..65535), R4 = remainder
;   Clobbers: R5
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

; math_fix8: Signed 8.8 fixed-point multiply ((R1 * R2) >> 8)
;   In:  R1 = i16, R2 = i16
;   Out: R3 = (R1 * R2) >> 8 (i16)
;   Clobbers: R0, R4
math_fix8:
        MOV     R3, R1
        MUL     R3, R2
        MOV     R4, MHI
        LDI     R0, #256
        MUL     R4, R0
        SHR     R3, #8
        OR      R3, R4
        RET
