; === FILE: gpu/sh_bitmap.asm ===
; Рендер 2D-битмапа с построчным сдвигом (shift_tbl) и аппаратным зацикливанием (wrap) по X и Y
sh_bitmap:
        MOV     R29, SHADOW             ; сохраняем возврат в sh_layers

        MOV     R0, R5
        SHR     R0, #8
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; kind
        MOV     ZERO, DATA0             ; flags
        MOV     ZERO, DATA0             ; count
        MOV     R25, DATA0              ; src_bank (bitmap bank)
        MOV     R19, DATA0              ; src_offset (byte offset)
        MOV     ZERO, DATA0             ; dst_bank
        MOV     ZERO, DATA0             ; dst_offset
        MOV     R27, DATA0              ; w (bmp_w, степень двойки)
        MOV     R28, DATA0              ; h (bmp_h, степень двойки)

        ; Проверяем наличие таблицы построчных сдвигов shift_tbl (младший байт R6)
        MOV     R0, R6
        AND     R0, #0x00FF
        CMP     R0, #0x00FF
        JMP.EQ  bmp_no_shifts
        CALL    seek_table_desc
        MOV     ZERO, DATA0
        MOV     ZERO, DATA0
        MOV     ZERO, DATA0
        MOV     R22, DATA0              ; R22 = shift_bank
        MOV     R23, DATA0              ; R23 = shift_offset
        SHR     R23, #1                 ; смещение в словах
        JMP     bmp_shifts_ok
bmp_no_shifts:
        LDI     R22, #0xFFFF
bmp_shifts_ok:

        MOV     R20, R11
        SUB     R20, R10
        ADD     R20, #1                 ; R20 = ширина вьюпорта (320)
        JMP.LE  bmp_exit

        MOV     R21, R13
        SUB     R21, R12
        ADD     R21, #1                 ; R21 = высота вьюпорта (100)
        JMP.LE  bmp_exit

        MOV     BANK, #3
        TST     R4, #0x0002
        JMP.NE  bmp_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     bmp_pen_ok
bmp_opaque:
        LDI     ALU_CTL1, #0x0000
bmp_pen_ok:
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R25
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, #0              ; 1D линейный режим чтения строки

        CMP     R22, #-1
        JMP.EQ  bmp_steps
        MOV     MODE_PAGE0, R22
        MOV     PITCH0, #0

bmp_steps:
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     R24, R27
        SUB     R24, #1                 ; mask_w = bmp_w - 1
        MOV     R30, R28
        SUB     R30, #1                 ; mask_h = bmp_h - 1

        LDI     R0, #bmp_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R6, R9                  ; текущий Y в текстуре
        MOV     R7, R12                 ; текущий экранный Y

bmp_row_loop:
        MOV     R1, R6
        TST     R4, #0x0008
        JMP.EQ  bmp_no_wrap_y
        AND     R1, R30                 ; Y & (bmp_h - 1)
        JMP     bmp_y_ok
bmp_no_wrap_y:
        CMP     R1, #0
        JMP.LT  bmp_next_row
        CMP     R1, R28
        JMP.GE  bmp_next_row
bmp_y_ok:
        ; R2 = базовый байтовый адрес начала текущей строки текстуры (src_offset + y * bmp_w)
        MOV     R2, R1
        MUL     R2, R27
        ADD     R2, R19

        ; R3 = scroll_x + shift_tbl[row]
        MOV     R3, R8
        CMP     R22, #-1
        JMP.EQ  bmp_wrap_x_start
        MOV     R0, R7
        SUB     R0, R12
        ADD     R0, R23
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R0
        ADD     R3, DATA0

bmp_wrap_x_start:
        ; Если зацикливание по X выключено, рисуем всю строку одним куском
        TST     R4, #0x0004
        JMP.NE  bmp_tiled_row
        ADD     R2, R3
        MOV     BANK, #0
        MOV     XI2, R2
        MOV     YI2, #0
        MOV     XI1, R10
        MOV     YI1, R7
        MOV     LOOP_CNT, R20
bmp_single_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0
        JMP     bmp_next_row

        ; Зацикленная строка по ширине текстуры bmp_w (без выхода за правый край строки!)
bmp_tiled_row:
        AND     R3, R24                 ; x0_tex = (scroll_x + shift) & (bmp_w - 1)
        MOV     R14, R20                ; оставшаяся ширина вьюпорта (320)
        MOV     R15, R10                ; текущий экранный X (0)

        ; Первый кусок: от x0_tex до конца текстуры (len = bmp_w - x0_tex)
        MOV     R16, R27
        SUB     R16, R3                 ; R16 = доступно пикселей до правого края текстуры
        CMP     R16, R14
        JMP.LE  bmp_first_ok
        MOV     R16, R14
bmp_first_ok:
        MOV     R0, R2
        ADD     R0, R3                  ; адрес в текстуре = row_base + x0_tex
        MOV     BANK, #0
        MOV     XI2, R0
        MOV     YI2, #0
        MOV     XI1, R15
        MOV     YI1, R7
        MOV     LOOP_CNT, R16
bmp_pix_loop:
        MOV     R0, DATA2
      L MOV     DATA1, R0

        ADD     R15, R16
        SUB     R14, R16
        JMP.LE  bmp_next_row

        ; Последующие целые куски шириной bmp_w с начала строки текстуры (row_base)
bmp_span_loop:
        MOV     R16, R27                ; длина = bmp_w (64)
        CMP     R16, R14
        JMP.LE  bmp_span_go
        MOV     R16, R14                ; последний неполный кусок
bmp_span_go:
        MOV     XI2, R2                 ; всегда старт с левого края текущей строки текстуры!
        MOV     YI2, #0
        MOV     XI1, R15
        MOV     YI1, R7
        MOV     LOOP_CNT, R16
bmp_pix_loop2:
        MOV     R0, DATA2
      L MOV     DATA1, R0

        ADD     R15, R16
        SUB     R14, R16
        JMP.GT  bmp_span_loop

bmp_next_row:
        ADD     R6, #1
        ADD     R7, #1
        SUB     R21, #1
        JMP.NE  bmp_row_loop

bmp_exit:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        MOV     SHADOW, R29
        RET
