; === FILE: gpu/sh_triangles.asm ===
sh_triangles:
        CALL    prologue_args
        MOV     R28, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R28

        ; Читаем TableDesc списка треугольников
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R24, DATA0              ; [3] table_bank
        MOV     R25, DATA0              ; [4] table_offset (байты)

        ; Начальный адрес списка в словах: (table_offset >> 1) + first * 8
        SHR     R25, #1
        MOV     R0, R22
        MUL     R0, #8
        ADD     R25, R0

        ; Настраиваем страницы CH0 (таблица) и CH1 (экран 2D + CLIP_ON) ОДИН РАЗ
        MOV     BANK, #4
        MOV     MODE_PAGE0, R24
        MOV     PITCH0, #0
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        ; Настраиваем постоянные шаги CH0 и CH1 ОДИН РАЗ
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        ; Настраиваем режим пера CH1 (PASS B1, писать всегда) и LOOP_TGT ОДИН РАЗ
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0010
        LDI     R0, #tsp_pix
        MOV     LOOP_TGT, R0

        ; Ставим указатель чтения списка треугольников CH0 ОДИН РАЗ
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R25

        ; Сохраняем смещение камеры в R30, R31
        MOV     R30, R14                ; cam_x
        MOV     R31, R15                ; cam_y

tri_loop:
        CMP     R23, #0
        JMP.EQ  tri_done

        ; Читаем 8 слов Tri2D подряд (x0, y0, x1, y1, x2, y2, color, _pad)
        MOV     BANK, #0
        MOV     R1, DATA0               ; x0
        MOV     R2, DATA0               ; y0
        MOV     R3, DATA0               ; x1
        MOV     R4, DATA0               ; y1
        MOV     R5, DATA0               ; x2
        MOV     R6, DATA0               ; y2
        MOV     R7, DATA0               ; color
        MOV     ZERO, DATA0             ; _pad

        ; Бит 15 в color = скрытый треугольник
        LDI     R0, #0x8000
        TST     R7, R0
        JMP.NE  tri_next

        ; Перевод вершин в экранные координаты
        SUB     R1, R30
        SUB     R2, R31
        SUB     R3, R30
        SUB     R4, R31
        SUB     R5, R30
        SUB     R6, R31

        ; Backface culling в стиле PS1 NCLIP (3 однотактовых знаковых MUL -> 32 бит):
        ; D = x0 * (y1 - y2) + x1 * (y2 - y0) + x2 * (y0 - y1)
        MOV     R8, R4
        SUB     R8, R6                  ; y1 - y2
        MOV     R9, R1
        MUL     R9, R8
        MOV     R16, MHI

        MOV     R8, R6
        SUB     R8, R2                  ; y2 - y0
        MOV     R17, R3
        MUL     R17, R8
        MOV     R18, MHI
        ADD     R9, R17
        ADC     R16, R18

        MOV     R8, R2
        SUB     R8, R4                  ; y0 - y1
        MOV     R17, R5
        MUL     R17, R8
        MOV     R18, MHI
        ADD     R9, R17
        ADC     R16, R18

        ; Если D <= 0 — обратная сторона или вырожденный, пропускаем
        LDI     R0, #0x8000
        TST     R16, R0
        JMP.NE  tri_next
        OR      R9, R16
        CMP     R9, #0
        JMP.EQ  tri_next

        ; Устанавливаем цвет треугольника в B1 ОДИН РАЗ на весь треугольник
        MOV     BANK, #3
        MOV     B1, R7

        ; Знаковая сортировка вершин по Y (y0 <= y1 <= y2)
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

        ; Вырожденный по высоте (y0 == y2) или полностью за пределами Y вьюпорта
        CMP     R2, R6
        JMP.EQ  tri_next
        CMP     R2, R13
        JMP.GT  tri_next
        CMP     R6, R12
        JMP.LT  tri_next

        ; Переносим отсортированные вершины в безопасные от math.inc регистры:
        ;   R10 = x0, R11 = y0, R12_save не нужен — R12/R13 вьюпорта по Y уже проверены!
        ;   Используем: R10 = x0, R11 = y0, R24 = x1, R25 = y1, R28 = x2, R29 = y2
        MOV     R10, R1
        MOV     R11, R2
        MOV     R24, R3
        MOV     R25, R4
        MOV     R28, R5
        MOV     R29, R6

        ; Длинное ребро (v0 -> v2): наклон dx / dy
        MOV     R8, R29
        SUB     R8, R11                 ; y2 - y0
        MOV     R9, R28
        SUB     R9, R10                 ; x2 - x0
        CALL    tri_slope
        MOV     R16, R18                ; step_long_int
        MOV     R17, R19                ; step_long_frac
        MOV     R14, R10                ; cur_long_int = x0
        LDI     R15, #0x8000            ; cur_long_frac = 0.5

        ; Верхняя половина (v0 -> v1)
        MOV     R8, R25
        SUB     R8, R11                 ; y1 - y0
        CMP     R8, #0
        JMP.LE  tri_lower_prep
        MOV     R9, R24
        SUB     R9, R10                 ; x1 - x0
        CALL    tri_slope
        MOV     R26, R10                ; cur_short_int = x0
        LDI     R27, #0x8000            ; cur_short_frac = 0.5
        MOV     R12, R11                ; текущий Y = y0
tri_upper_row:
        CMP     R12, R25                ; while Y < y1
        JMP.GE  tri_lower_prep
        CALL    tri_span
        ADD     R15, R17
        ADC     R14, R16
        ADD     R27, R19
        ADC     R26, R18
        ADD     R12, #1
        JMP     tri_upper_row

        ; Нижняя половина (v1 -> v2)
tri_lower_prep:
        MOV     R8, R29
        SUB     R8, R25                 ; y2 - y1
        CMP     R8, #0
        JMP.LE  tri_next
        MOV     R9, R28
        SUB     R9, R24                 ; x2 - x1
        CALL    tri_slope
        MOV     R26, R24                ; cur_short_int = x1 (из безопасного R24!)
        LDI     R27, #0x8000            ; cur_short_frac = 0.5
        MOV     R12, R25                ; текущий Y = y1
tri_lower_row:
        CMP     R12, R29                ; while Y < y2
        JMP.GE  tri_next
        CALL    tri_span
        ADD     R15, R17
        ADC     R14, R16
        ADD     R27, R19
        ADC     R26, R18
        ADD     R12, #1
        JMP     tri_lower_row

tri_next:
        SUB     R23, #1
        JMP     tri_loop

tri_done:
        FLUSH   CH1
        JMP     epilogue_done

; --- Вычисление шага наклона 16.16 (R9 / R8) через math_div16 и math_fdiv16 ---
tri_slope:
        MOV     R21, SHADOW             ; сохраняем возврат в R21
        LDI     R22, #0
        CMP     R9, #0
        JMP.GE  tsl_pos
        LDI     R22, #1
        LDI     R0, #0
        SUB     R0, R9
        MOV     R9, R0
tsl_pos:
        MOV     R1, R9
        MOV     R2, R8
        CALL    math_div16              ; R3 = целая часть, R4 = остаток
        MOV     R18, R3

        MOV     R1, R4
        MOV     R2, R8
        CALL    math_fdiv16             ; R3 = дробная часть 16.16
        MOV     R19, R3

        CMP     R22, #0
        JMP.EQ  tsl_done
        CMP     R19, #0
        JMP.EQ  tsl_neg_ex
        LDI     R0, #0
        SUB     R0, R19
        MOV     R19, R0
        LDI     R0, #-1
        SUB     R0, R18
        MOV     R18, R0
        MOV     SHADOW, R21
        RET
tsl_neg_ex:
        LDI     R0, #0
        SUB     R0, R18
        MOV     R18, R0
tsl_done:
        MOV     SHADOW, R21
        RET

; --- Отрисовка горизонтального спана (клиппинг выполняет железо CLIP_ON) ---
tri_span:
        MOV     R8, R14
        MOV     R9, R26
        CMP     R8, R9
        JMP.LE  tsp_ord
        MOV     R20, R8
        MOV     R8, R9
        MOV     R9, R20
tsp_ord:
        SUB     R9, R8
        ADD     R9, #1                  ; длина спана в пикселях
        JMP.LE  tsp_ret
        MOV     BANK, #0
        MOV     XI1, R8
        MOV     YI1, R12
        MOV     LOOP_CNT, R9
tsp_pix:
      L MOV     DATA1, ZERO
tsp_ret:
        RET
