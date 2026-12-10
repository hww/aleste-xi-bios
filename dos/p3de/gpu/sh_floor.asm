; === FILE: gpu/sh_floor.asm ===
; Простой построчный рендер пола / дороги по таблице строк (как HDMA Mode 7 на SNES):
;   На каждую строку экрана из таблицы (Layer.shift_tbl) читаются 3 слова:
;     [0] u_left : начальный сдвиг по X (XI2)
;     [1] v_row  : номер строки текстуры (YI2)
;     [2] du_dx  : масштаб по X в формате Q8.8 (hi = DXI2, lo = DXF2 >> 8)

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
        MOV     R25, DATA0              ; [7] tex_w (PITCH2)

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
        MOV     R1, DATA0               ; [0] u_left в формате Q8.8 (hi = XI2, lo = XF2 >> 8)
        MOV     R2, DATA0               ; [1] v_row
        MOV     R3, DATA0               ; [2] du_dx (Q8.8)

        ; Распаковываем Q8.8 масштаб в DXI2 (hi) и DXF2 (lo << 8)
        MOV     R16, R3
        SHR     R16, #8
        LDI     R0, #256
        MUL     R3, R0

        MOV     BANK, #1
        MOV     DXI2, R16
        MOV     DXF2, R3

        ; Распаковываем Q8.8 начальный сдвиг u_left в XI2 (hi) и XF2 (lo << 8)
        MOV     R16, R1
        SHR     R16, #8                 ; XI2 = целая часть u_left
        MUL     R1, R0                  ; R1 = дробная часть u_left << 8 (в 16.16)

        ADD     R2, R30                 ; YI2 = base_y + v_row
        MOV     BANK, #0
        MOV     XF2, R1
        MOV     XI2, R16
        MOV     YF2, #0
        MOV     YI2, R2

        MOV     XI1, R10
        MOV     YI1, R24
        MOV     LOOP_CNT, R6

floor_pix_loop:
        MOV     R0, DATA2
      L MOV     DATA1, R0

        ADD     R24, #1
        SUB     R7, #1
        JMP.NE  floor_row_loop

floor_exit:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        MOV     SHADOW, R29
        RET
