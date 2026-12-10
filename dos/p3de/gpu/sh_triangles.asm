; ============================================================================
; sh_triangles.asm — Shader ID 14: Batch Filled 2D Triangle Rasterizer
; Отсечение по ориентации -> сортировка по Y -> заливка строк.
;
; Регистры, которые НЕЛЬЗЯ портить (приходят из setup_viewport_ch1):
;   R10=min_x  R11=max_x  R12=min_y  R13=max_y
; Камера копируется в R30/R31 только ПОСЛЕ чтения таблицы (R31 нужен
; seek_table_desc как страница таблиц).
; ============================================================================
sh_triangles:
        CALL    prologue_args
        CALL    setup_viewport_ch1

        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; kind
        MOV     ZERO, DATA0             ; flags
        MOV     ZERO, DATA0             ; count
        MOV     R24, DATA0              ; src_bank
        MOV     R25, DATA0              ; src_offset

        SHR     R25, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0                  ; first * 8 слов (16 байт на треугольник)
        ADD     R25, R0

        MOV     BANK, #4
        MOV     MODE_PAGE0, R24
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0
        MOV     PITCH0, #0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0

        MOV     R30, R14                ; cam_x
        MOV     R31, R15                ; cam_y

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
        MOV     ZERO, DATA0

        LDI     R0, #0x8000
        TST     R7, R0
        JMP.NE  tri_next

        SUB     R1, R30
        SUB     R2, R31
        SUB     R3, R30
        SUB     R4, R31
        SUB     R5, R30
        SUB     R6, R31

        ; --- ОТСЕЧЕНИЕ ПО ОРИЕНТАЦИИ ---
        ; A = (x1-x0)*(y2-y0)   B = (y1-y0)*(x2-x0)
        ; cross = A - B. Рисуем только если cross < 0 (A < B).
        ; Произведения считаются как знак + 32-битная величина (hi:lo).
        MOV     R8, R3
        SUB     R8, R1                  ; a = x1-x0
        MOV     R9, R6
        SUB     R9, R2                  ; b = y2-y0
        MOV     R16, R4
        SUB     R16, R2                 ; c = y1-y0
        MOV     R17, R5
        SUB     R17, R1                 ; d = x2-x0

        CALL    tri_smul                ; A -> R18 знак, R19 hi, R20 lo
        MOV     R21, R18
        MOV     R22, R19
        MOV     R24, R20
        MOV     R8, R16
        MOV     R9, R17
        CALL    tri_smul                ; B -> R18 знак, R19 hi, R20 lo

        CMP     R21, R18
        JMP.EQ  tri_same_sign
        ; знаки разные: A < B  <=>  A отрицательно
        CMP     R21, #0
        JMP.EQ  tri_next                ; A>=0, B<0 -> cross>0 -> пропуск
        JMP     tri_cull_ok
tri_same_sign:
        CMP     R22, R19
        JMP.LT  tri_mag_lt
        CMP     R22, R19
        JMP.GT  tri_mag_gt
        LDI     R0, #0x8000             ; беззнаковое сравнение lo: сдвиг на 0x8000
        ADD     R24, R0
        ADD     R20, R0
        CMP     R24, R20
        JMP.LT  tri_mag_lt
        CMP     R24, R20
        JMP.GT  tri_mag_gt
        JMP     tri_next                ; cross == 0 -> пропуск
tri_mag_lt:                             ; |A| < |B|
        CMP     R21, #0
        JMP.EQ  tri_cull_ok             ; оба >=0: A < B -> рисуем
        JMP     tri_next                ; оба <0 : A > B -> пропуск
tri_mag_gt:                             ; |A| > |B|
        CMP     R21, #0
        JMP.EQ  tri_next                ; оба >=0: A > B -> пропуск
tri_cull_ok:

        ; --- СОРТИРОВКА ПО Y ---
        LDI     R0, #1024
        ADD     R2, R0
        ADD     R4, R0
        ADD     R6, R0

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
        JMP.EQ  tri_next                ; нулевая высота
        CMP     R2, R13
        JMP.GT  tri_next                ; целиком ниже вьюпорта
        CMP     R6, R12
        JMP.LT  tri_next                ; целиком выше вьюпорта

        ; --- ЗАЛИВКА (целочисленный DDA Брезенхема, без 16.16 и без ADC) ---
        ; Состояние ребра: x (целое), err, q = |dx|/dy, r = |dx| mod dy, dy, знак.
        ; Длинное ребро P0->P2: x=R14 err=R15 q=R16 r=R17 dy=R21 знак=R24
        ; Короткое ребро:       x=R26 err=R27 q=R18 r=R19 dy=R22 знак=R1
        MOV     R8, R6
        SUB     R8, R2                  ; dy
        MOV     R9, R5
        SUB     R9, R1                  ; dx
        MOV     R21, R8
        CALL    tri_slope
        MOV     R16, R18
        MOV     R17, R19
        MOV     R24, R20
        MOV     R14, R1
        MOV     R15, R21
        SHR     R15, #1                 ; err0 = dy/2 (округление к ближайшему)

        ; Верхняя половина P0->P1
        MOV     R8, R4
        SUB     R8, R2
        CMP     R8, #0
        JMP.LE  tri_lower_prep
        MOV     R22, R8
        MOV     R9, R3
        SUB     R9, R1
        MOV     R28, R2                 ; y старт (R2 больше не нужен)
        MOV     R29, R4
        MOV     R2, R1                  ; сохранить x0 (R1 будет знаком)
        CALL    tri_slope
        MOV     R1, R20                 ; знак короткого ребра
        MOV     R26, R2                 ; x = x0
        MOV     R27, R22
        SHR     R27, #1
tri_upper_row:
        CMP     R28, R29
        JMP.GE  tri_lower_prep
        CALL    tri_span
        CALL    tri_stepL
        CALL    tri_stepS
        ADD     R28, #1
        JMP     tri_upper_row

        ; Нижняя половина P1->P2
tri_lower_prep:
        MOV     R8, R6
        SUB     R8, R4
        CMP     R8, #0
        JMP.LE  tri_next
        MOV     R22, R8
        MOV     R9, R5
        SUB     R9, R3
        CALL    tri_slope
        MOV     R1, R20
        MOV     R26, R3
        MOV     R27, R22
        SHR     R27, #1
        MOV     R28, R4
        MOV     R29, R6
tri_lower_row:
        CMP     R28, R29
        JMP.GE  tri_next
        CALL    tri_span
        CALL    tri_stepL
        CALL    tri_stepS
        ADD     R28, #1
        JMP     tri_lower_row

tri_next:
        ADD     R25, #8
        SUB     R23, #1
        JMP     tri_loop

tri_done:
        FLUSH   1
        JMP     epilogue_done

; ----------------------------------------------------------------------------
; tri_smul: знаковое произведение R8*R9 как знак + модуль 32 бита.
; Вход: R8, R9 (знаковые, портятся). Выход: R18 = 1 если <0, R19 = hi, R20 = lo.
; ----------------------------------------------------------------------------
tri_smul:
        LDI     R18, #0
        CMP     R8, #0
        JMP.GE  tsm_a_ok
        LDI     R0, #0
        SUB     R0, R8
        MOV     R8, R0
        LDI     R18, #1
tsm_a_ok:
        CMP     R9, #0
        JMP.GE  tsm_b_ok
        LDI     R0, #0
        SUB     R0, R9
        MOV     R9, R0
        CMP     R18, #0
        JMP.EQ  tsm_set1
        LDI     R18, #0
        JMP     tsm_b_ok
tsm_set1:
        LDI     R18, #1
tsm_b_ok:
        MOV     R20, R8
        MUL     R20, R9
        MOV     R19, MHI
        MOV     R0, R20
        OR      R0, R19
        CMP     R0, #0
        JMP.NE  tsm_ret
        LDI     R18, #0                 ; произведение 0 -> знак "+"
tsm_ret:
        RET

; ----------------------------------------------------------------------------
; tri_slope: наклон ребра для DDA Брезенхема.
; Вход: R8 = dy (>0), R9 = dx (знаковый).
; Выход: R18 = |dx| / dy, R19 = |dx| mod dy, R20 = 1 если dx < 0.
; Портит R0, R9.
; ----------------------------------------------------------------------------
tri_slope:
        LDI     R20, #0
        CMP     R9, #0
        JMP.GE  tsl_pos
        LDI     R20, #1
        LDI     R0, #0
        SUB     R0, R9
        MOV     R9, R0
tsl_pos:
        LDI     R18, #0
tsl_int:
        CMP     R9, R8
        JMP.LT  tsl_done
        SUB     R9, R8
        ADD     R18, #1
        JMP     tsl_int
tsl_done:
        MOV     R19, R9
        RET

; ----------------------------------------------------------------------------
; tri_stepL / tri_stepS: шаг ребра на одну строку вниз.
; ----------------------------------------------------------------------------
tri_stepL:
        CMP     R24, #0
        JMP.NE  tsL_neg
        ADD     R14, R16
        ADD     R15, R17
        CMP     R15, R21
        JMP.LT  tsL_ret
        SUB     R15, R21
        ADD     R14, #1
        RET
tsL_neg:
        SUB     R14, R16
        ADD     R15, R17
        CMP     R15, R21
        JMP.LT  tsL_ret
        SUB     R15, R21
        SUB     R14, #1
tsL_ret:
        RET

tri_stepS:
        CMP     R1, #0
        JMP.NE  tsS_neg
        ADD     R26, R18
        ADD     R27, R19
        CMP     R27, R22
        JMP.LT  tsS_ret
        SUB     R27, R22
        ADD     R26, #1
        RET
tsS_neg:
        SUB     R26, R18
        ADD     R27, R19
        CMP     R27, R22
        JMP.LT  tsS_ret
        SUB     R27, R22
        SUB     R26, #1
tsS_ret:
        RET

; ----------------------------------------------------------------------------
; tri_span: горизонтальная линия в строке R28 между x=R14 и x=R26 цветом R7.
; Обрезает по R10..R13. Портит R0, R8, R9, R20.
; ----------------------------------------------------------------------------
tri_span:
        LDI     R0, #0x8000
        TST     R28, R0
        JMP.NE  tsp_ret
        CMP     R28, R12
        JMP.LT  tsp_ret
        CMP     R28, R13
        JMP.GT  tsp_ret

        LDI     R0, #1024
        MOV     R8, R14
        ADD     R8, R0
        MOV     R9, R26
        ADD     R9, R0
        CMP     R8, R9
        JMP.LE  tsp_ord
        MOV     R20, R8
        MOV     R8, R9
        MOV     R9, R20
tsp_ord:
        MOV     R20, R10
        ADD     R20, R0
        CMP     R8, R20
        JMP.GE  tsp_min_ok
        MOV     R8, R20
tsp_min_ok:
        MOV     R20, R11
        ADD     R20, R0
        CMP     R9, R20
        JMP.LE  tsp_max_ok
        MOV     R9, R20
tsp_max_ok:
        SUB     R9, R8
        ADD     R9, #1
        CMP     R9, #0                  ; не полагаемся на флаги после ADD
        JMP.LE  tsp_ret
        SUB     R8, R0

        MOV     BANK, #3
        MOV     B1, R7
        MOV     ALU_CTL1, #0x0010
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     BANK, #0
        MOV     XI1, R8
        MOV     YI1, R28
        LDI     R0, #tsp_pix
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R9
tsp_pix:
      L MOV     DATA1, ZERO
        NOP
tsp_ret:
        RET