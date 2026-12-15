; === FILE: gpu/sh_floor.asm ===
; Построчный рендер пола / дороги по таблице строк (как HDMA Mode 7 на SNES)
; с аппаратно-скоростным сегментным зацикливанием (X-wrap) по ширине текстуры tex_w = 2^N:
;   На каждую строку экрана из таблицы (Layer.shift_tbl) читаются 3 слова:
;     [0] u_left : начальный сдвиг по X в формате Q8.8
;     [1] v_row  : номер строки текстуры
;     [2] du_dx  : масштаб по X в формате Q8.8

sh_floor:
        MOV     R29, SHADOW             ; сохраняем возврат в sh_layers

        ; Читаем TableDesc текстуры пола (индекс в старшем байте R5)
        MOV     R0, R5
        SHR     R0, #8
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R24, DATA0              ; [3] tex_bank
        MOV     R30, DATA0              ; [4] tex_offset (байты)
        MOV     ZERO, DATA0             ; [5] dst_bank
        MOV     ZERO, DATA0             ; [6] dst_offset
        MOV     R25, DATA0              ; [7] tex_w (PITCH2, степень двойки)

        ; Читаем TableDesc таблицы строк (индекс в младшем байте R6)
        MOV     R0, R6
        AND     R0, #0x00FF
        CMP     R0, #0x00FF
        JMP.EQ  floor_exit              ; без таблицы строк не рисуем
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R22, DATA0              ; [3] tbl_bank
        MOV     R23, DATA0              ; [4] tbl_offset (байты)
        SHR     R23, #1                 ; смещение таблицы в словах

        ; Ширина и высота вьюпорта
        MOV     R6, R11
        SUB     R6, R10
        ADD     R6, #1
        JMP.LE  floor_exit

        MOV     R7, R13
        SUB     R7, R12
        ADD     R7, #1
        JMP.LE  floor_exit

        ; Базовая строка текстуры base_y = tex_offset / tex_w
        MOV     R0, R25
        SUB     R0, #1
flr_calc_by:
        CMP     R0, #0
        JMP.EQ  flr_by_ok
        SHR     R30, #1
        SHR     R0, #1
        JMP     flr_calc_by
flr_by_ok:

        ; R28 = tex_w << 8 (ширина текстуры в Q8.8), R27 = R28 - 1 (маска X-wrap в Q8.8)
        MOV     R28, R25
        LDI     R0, #256
        MUL     R28, R0
        MOV     R27, R28
        SUB     R27, #1

        ; Настраиваем CH0 (таблица строк) и CH2 (текстура пола) ОДИН РАЗ
        MOV     BANK, #4
        MOV     MODE_PAGE0, R22
        MOV     PITCH0, #0
        LDI     R0, #0x0100
        OR      R0, R24
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, R25

        ; Настраиваем прозрачность / непрозрачность ОДИН РАЗ
        MOV     BANK, #3
        TST     R4, #0x0002
        JMP.NE  floor_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     floor_pen_ok
floor_opaque:
        LDI     ALU_CTL1, #0x0000
floor_pen_ok:

        ; Шаги CH0, CH1 и вертикальный шаг CH2 ставим ОДИН РАЗ
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     DYI2, #0
        MOV     DYF2, #0

        ; Устанавливаем указатель чтения таблицы строк CH0 ОДИН РАЗ
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R23

        LDI     R0, #floor_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R24, R12                ; текущий экранный Y

floor_row_loop:
        MOV     BANK, #0
        MOV     R1, DATA0               ; [0] u_left в формате Q8.8
        MOV     R2, DATA0               ; [1] v_row
        MOV     R3, DATA0               ; [2] du_dx (Q8.8)

        ; Распаковываем Q8.8 масштаб в DXI2 (hi) и DXF2 (lo << 8)
        MOV     R16, R3
        SHR     R16, #8
        MOV     R18, R3
        LDI     R0, #256
        MUL     R18, R0

        MOV     BANK, #1
        MOV     DXI2, R16
        MOV     DXF2, R18

        ADD     R2, R30                 ; YI2 = base_y + v_row
        AND     R1, R27                 ; u_cur = u_left & ((tex_w << 8) - 1)
        MOV     R14, R6                 ; осталось экранных пикселей в строке (320)
        MOV     R15, R10                ; текущий экранный X (0)

floor_seg_loop:
        ; Сколько экранных пикселей R17 до правого края текстуры R28:
        ; rem_q8 = R28 - u_cur; pixels = (rem_q8 + du_dx - 1) / du_dx
        CMP     R3, #0
        JMP.EQ  floor_seg_full

        ; Сохраняем R1, R2, R3, R4, R6, R7 (math_div16 использует R1..R5)
        MOV     R19, R1                 ; R19 = u_cur
        MOV     R20, R2                 ; R20 = YI2
        MOV     R21, R3                 ; R21 = du_dx
        MOV     R26, R4                 ; R26 = Layer flags
        MOV     R31, R6                 ; R31 = ширина вьюпорта (320)

        MOV     R1, R28
        SUB     R1, R19                 ; R1 = rem_q8
        ADD     R1, R21
        SUB     R1, #1
        MOV     R2, R21                 ; R2 = du_dx
        CALL    math_div16              ; R3 = quotient
        MOV     R17, R3

        ; Восстанавливаем регистры
        MOV     R1, R19
        MOV     R2, R20
        MOV     R3, R21
        MOV     R4, R26
        MOV     R6, R31

        CMP     R17, #0
        JMP.GT  floor_seg_chk
        LDI     R17, #1
floor_seg_chk:
        CMP     R17, R14
        JMP.LE  floor_seg_go
floor_seg_full:
        MOV     R17, R14                ; весь остаток строки помещается до конца текстуры

floor_seg_go:
        ; Распаковываем Q8.8 u_cur (R1) в XI2 и XF2
        MOV     R16, R1
        SHR     R16, #8                 ; XI2 = целая часть u_cur
        MOV     R18, R1
        LDI     R0, #256
        MUL     R18, R0                 ; XF2 = дробная часть u_cur << 8

        MOV     BANK, #0
        MOV     XF2, R18
        MOV     XI2, R16
        MOV     YF2, #0
        MOV     YI2, R2

        MOV     XI1, R15
        MOV     YI1, R24
        MOV     LOOP_CNT, R17

floor_pix_loop:
        MOV     R0, DATA2
      L MOV     DATA1, R0

        ; Сдвигаем экранный X и зацикливаем u_cur по ширине текстуры
        ADD     R15, R17
        MOV     R18, R17
        MUL     R18, R3
        ADD     R1, R18
        AND     R1, R27                 ; u_cur = (u_cur + R17 * du_dx) & mask_q8
        SUB     R14, R17
        JMP.GT  floor_seg_loop

        ADD     R24, #1
        SUB     R7, #1
        JMP.NE  floor_row_loop

floor_exit:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        MOV     SHADOW, R29
        RET
