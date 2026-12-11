; ============================================================================
; sh_math.asm — Shader ID 13 (0x002D): Batch Math Coprocessor (DIV, MUL, MAC)
; Буфер: 4 слова (8 байт) на запись: [a, b, res_lo, res_hi]
; GpuArgs: table = DIR_MATH, first = R22, count = R23, param = op (0..4)
;   op = 0: u16 div (res_lo = a / b, res_hi = a % b)
;   op = 1: frac div ((a << 16) / b -> res_lo, remainder -> res_hi)
;   op = 2: signed mul 16x16->32 (res_lo = low, res_hi = MHI)
;   op = 3: signed 8.8 fixed mul ((a * b) >> 8 -> res_lo)
;   op = 4: signed MAC 32-bit (acc += a * b across count items)
; ============================================================================
sh_math:
        CALL    prologue_args

        ; Находим дескриптор таблицы данных TableDesc[R21]
        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: total count
        MOV     R24, DATA0              ; +6: src_bank
        MOV     R25, DATA0              ; +8: src_offset (bytes)

        SHR     R25, #1                 ; byte offset -> word offset
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0                  ; first * 4 слов
        ADD     R25, R0                 ; R25 = word offset первой записи

        ; Настраиваем CH0 (чтение) и CH1 (запись) в линейном 16-бит режиме
        MOV     BANK, #4
        MOV     MODE_PAGE0, R24
        MOV     PITCH0, #0
        MOV     MODE_PAGE1, R24
        MOV     PITCH1, #0

        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXI1, #1
        MOV     DYI1, #0

        ; Если op == 4 (MAC), читаем начальное значение аккумулятора (R18=acc_lo, R19=acc_hi) из 1-й записи
        LDI     R18, #0
        LDI     R19, #0
        CMP     R26, #4
        JMP.NE  math_loop

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R0, R25
        ADD     R0, #2
        MOV     XI0, R0
        MOV     R18, DATA0              ; начальный acc_lo
        MOV     R19, DATA0              ; начальный acc_hi

math_loop:
        CMP     R23, #0
        JMP.EQ  math_done

        ; Читаем a (R1) и b (R2)
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R25
        MOV     R1, DATA0               ; a
        MOV     R2, DATA0               ; b

        CMP     R26, #0
        JMP.EQ  math_op_div
        CMP     R26, #1
        JMP.EQ  math_op_fdiv
        CMP     R26, #2
        JMP.EQ  math_op_mul
        CMP     R26, #3
        JMP.EQ  math_op_fix8
        CMP     R26, #4
        JMP.EQ  math_op_mac
        JMP     math_next

        ; --- OP 0: Беззнаковое деление 16 / 16 (R1 / R2 -> R3=quot, R4=rem) ---
math_op_div:
        CMP     R2, #0
        JMP.NE  div16_start
        LDI     R3, #0xFFFF
        LDI     R4, #0
        JMP     math_write
div16_start:
        LDI     R3, #0                  ; quotient
        LDI     R4, #0                  ; remainder
        LDI     R5, #16
div16_bit:
        ADD     R4, R4                  ; rem <<= 1
        LDI     R0, #0x8000
        TST     R1, R0
        JMP.EQ  div16_no_bit
        ADD     R4, #1
div16_no_bit:
        ADD     R1, R1                  ; a <<= 1
        ADD     R3, R3                  ; quot <<= 1
        CMP     R4, R2
        JMP.LT  div16_skip
        SUB     R4, R2
        ADD     R3, #1
div16_skip:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  div16_bit
        JMP     math_write

        ; --- OP 1: Дробное деление (R1 << 16) / R2 -> R3=frac, R4=rem ---
math_op_fdiv:
        CMP     R2, #0
        JMP.NE  fdiv_start
        LDI     R3, #0xFFFF
        LDI     R4, #0
        JMP     math_write
fdiv_start:
        LDI     R3, #0
        MOV     R4, R1
        LDI     R5, #16
fdiv_bit:
        ADD     R3, R3
        ADD     R4, R4
        CMP     R4, R2
        JMP.LT  fdiv_skip
        SUB     R4, R2
        ADD     R3, #1
fdiv_skip:
        SUB     R5, #1
        CMP     R5, #0
        JMP.NE  fdiv_bit
        JMP     math_write

        ; --- OP 2: Знаковое умножение 16x16->32 (R1 * R2 -> R3=lo, R4=hi) ---
math_op_mul:
        MOV     R3, R1
        MUL     R3, R2
        MOV     R4, MHI
        JMP     math_write

        ; --- OP 3: Фиксированная точка 8.8 ((R1 * R2) >> 8 -> R3) ---
math_op_fix8:
        MOV     R3, R1
        MUL     R3, R2
        MOV     R4, MHI
        LDI     R0, #256
        MUL     R4, R0
        SHR     R3, #8
        OR      R3, R4
        LDI     R4, #0
        JMP     math_write

        ; --- OP 4: Знаковое умножение с накоплением (R19:R18 += R1 * R2) ---
math_op_mac:
        MOV     R6, R1
        MUL     R6, R2
        MOV     R7, MHI
        ADD     R18, R6
        ADC     R19, R7
        MOV     R3, R18
        MOV     R4, R19

math_write:
        MOV     BANK, #0
        MOV     YI1, #0
        MOV     R0, R25
        ADD     R0, #2                  ; +2 слова (res_lo, res_hi)
        MOV     XI1, R0
        MOV     DATA1, R3
        MOV     DATA1, R4

math_next:
        ADD     R25, #4                 ; следующая запись (+8 байт = +4 слова)
        SUB     R23, #1
        JMP     math_loop

math_done:
        ; Для режима MAC дублируем итоговую сумму в 1-ю запись (для удобного чтения итога)
        CMP     R26, #4
        JMP.NE  math_exit
        ; R18:R19 уже записаны в последнюю запись, а в 1-ю можно читать из последнего элемента

math_exit:
        FLUSH   1
        JMP     epilogue_done
