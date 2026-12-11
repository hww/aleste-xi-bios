; ============================================================================
; sh_math_scalar.asm — Direct Scalar Math Co-Processor (0x0FE0 -> CH2)
;
; Args at 0x0FE0 (ScalarMathArgs, 16 bytes):
;   word 0 (ROML): op         (0..11)
;   word 1 (ROMH): arg0       (i16 / u16 / angle)
;   word 2 (ROML): arg1       (i16 / u16 / min)
;   word 3 (ROMH): arg2       (i16 / u16 / max)
;   word 4 (ROML): dst_bank   (64 KB page)
;   word 5 (ROMH): dst_offset (byte offset in dst_bank, word-aligned)
;
; Output at dst_bank:dst_offset (2 words = 4 bytes):
;   +0: res_lo (result / quotient / sin)
;   +2: res_hi (high word / remainder / cos)
; ============================================================================

sh_math_scalar:
        LDI     R0, #0x0FE0
        MOV     ROMA, R0
        MOV     R24, ROML               ; word 0: op
        MOV     R1,  ROMH               ; word 1: arg0
        MOV     R2,  ROML               ; word 2: arg1
        MOV     R5,  ROMH               ; word 3: arg2
        MOV     R10, ROML               ; word 4: dst_bank
        MOV     R11, ROMH               ; word 5: dst_offset (bytes)

        LDI     R3, #0
        LDI     R4, #0

        CMP     R24, #0                 ; 0: ADD16 (a + b)
        JMP.EQ  sms_add
        CMP     R24, #1                 ; 1: SUB16 (a - b)
        JMP.EQ  sms_sub
        CMP     R24, #2                 ; 2: SMUL32 (a * b -> i32)
        JMP.EQ  sms_smul
        CMP     R24, #3                 ; 3: UMUL32 (a * b -> u32)
        JMP.EQ  sms_umul
        CMP     R24, #4                 ; 4: SDIV16 (a / b -> q, rem)
        JMP.EQ  sms_sdiv
        CMP     R24, #5                 ; 5: UDIV16 (a / b -> q, rem)
        JMP.EQ  sms_udiv
        CMP     R24, #6                 ; 6: FDIV16 ((a << 16) / b -> frac, rem)
        JMP.EQ  sms_fdiv
        CMP     R24, #7                 ; 7: FIX8_MUL ((a * b) >> 8)
        JMP.EQ  sms_fix8
        CMP     R24, #8                 ; 8: SMAC32 (a * b + c -> i32)
        JMP.EQ  sms_smac
        CMP     R24, #9                 ; 9: ABS16 (|a|)
        JMP.EQ  sms_abs
        CMP     R24, #10                ; 10: CLAMP16 (clamp(a, b, c))
        JMP.EQ  sms_clamp
        CMP     R24, #11                ; 11: SINCOS256 (arg0 -> sin, cos in Q8.8)
        JMP.EQ  sms_sincos
        JMP     sms_write

sms_add:
        MOV     R3, R1
        ADD     R3, R2
        JMP     sms_write

sms_sub:
        MOV     R3, R1
        SUB     R3, R2
        JMP     sms_write

sms_smul:
        CALL    math_smul32
        JMP     sms_write

sms_umul:
        CALL    math_umul32
        JMP     sms_write

sms_sdiv:
        CALL    math_sdiv16
        JMP     sms_write

sms_udiv:
        CALL    math_div16
        JMP     sms_write

sms_fdiv:
        CALL    math_fdiv16
        JMP     sms_write

sms_fix8:
        CALL    math_fix8
        LDI     R4, #0
        JMP     sms_write

sms_smac:
        MOV     R7, R5                  ; сохраняем arg2 в R7 (math_smul32 использует R5)
        CALL    math_smul32
        LDI     R6, #0
        LDI     R0, #0x8000
        TST     R7, R0
        JMP.EQ  sms_mac_add
        LDI     R6, #0xFFFF
sms_mac_add:
        ADD     R3, R7
        ADC     R4, R6
        JMP     sms_write

sms_abs:
        CALL    math_abs16
        JMP     sms_write

sms_clamp:
        CALL    math_clamp16
        JMP     sms_write

sms_sincos:
        CALL    math_sincos256
        JMP     sms_write

sms_write:
        ; Настройка CH2 на прямую запись 16-битных слов в dst_bank:dst_offset
        MOV     BANK, #4
        MOV     MODE_PAGE2, R10
        MOV     PITCH2, #0

        MOV     BANK, #1
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     BANK, #3
        MOV     ALU_CTL2, #0x0000

        SHR     R11, #1
        MOV     BANK, #0
        MOV     YI2, #0
        MOV     XI2, R11

        MOV     DATA2, R3
        MOV     DATA2, R4
        JMP     epilogue_done
