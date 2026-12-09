; === FILE: gpu/sh_lines.asm ===
; Оптимизированный DDA-рендерер линий (1 инструкция на пиксель):
;   - Деление вынесено в библиотеку (CALL math_fdiv16)
;   - Аппаратный клиппер CLIP_ON без программного bounding-box culling'а
;   - Единый пиксельный цикл и установка LOOP_TGT 1 раз на вызов

sh_lines:
        CALL    prologue_args
        MOV     R28, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R28

        ; Настройка кадрового буфера CH1 (8 bpp 2D + CLIP_ON)
        MOV     BANK, #4
        LDI     R0, #0x1100
        OR      R0, R30
        MOV     MODE_PAGE1, R0
        LDI     R0, #320
        MOV     PITCH1, R0

        ; Настройка пера CH1 (PASS B1, писать всегда) и цели пиксельного цикла ОДИН РАЗ
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0010
        LDI     R0, #ln_pix_loop
        MOV     LOOP_TGT, R0

        ; Читаем TableDesc списка линий
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R24, DATA0              ; [3] table_bank
        MOV     R25, DATA0              ; [4] table_offset (байты)

        ; Начальный адрес в словах: (table_offset >> 1) + first * 6
        SHR     R25, #1
        MOV     R0, R22
        MUL     R0, #6
        ADD     R25, R0

        ; Настройка CH0 для линейного чтения списка Line2D ОДИН РАЗ
        MOV     BANK, #4
        MOV     MODE_PAGE0, R24
        MOV     PITCH0, #0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R25

ln_loop:
        CMP     R23, #0
        JMP.EQ  ln_done

        ; Читаем 6 слов Line2D подряд (x0, y0, x1, y1, color, _pad)
        MOV     BANK, #0
        MOV     R1, DATA0               ; x0
        MOV     R2, DATA0               ; y0
        MOV     R3, DATA0               ; x1
        MOV     R4, DATA0               ; y1
        MOV     R5, DATA0               ; color
        MOV     ZERO, DATA0             ; _pad

        ; Бит 15 в color = скрытая линия
        LDI     R0, #0x8000
        TST     R5, R0
        JMP.NE  ln_next

        ; Смещение в пространство вьюпорта
        SUB     R1, R14
        SUB     R2, R15
        SUB     R3, R14
        SUB     R4, R15

        ; Устанавливаем цвет линии в B1
        MOV     BANK, #3
        MOV     B1, R5

        ; Сохраняем стартовую точку (x0, y0)
        MOV     R28, R1
        MOV     R29, R2

        ; dx = x1 - x0 -> |dx| в R7, знак шага sx в R8
        MOV     R6, R3
        SUB     R6, R1
        LDI     R8, #1
        MOV     R7, R6
        CMP     R6, #0
        JMP.GE  ln_dx_pos
        LDI     R8, #-1
        LDI     R7, #0
        SUB     R7, R6
ln_dx_pos:

        ; dy = y1 - y0 -> |dy| в R9, знак шага sy в R16
        MOV     R6, R4
        SUB     R6, R2
        LDI     R16, #1
        MOV     R9, R6
        CMP     R6, #0
        JMP.GE  ln_dy_pos
        LDI     R16, #-1
        LDI     R9, #0
        SUB     R9, R6
ln_dy_pos:

        CMP     R7, R9
        JMP.LT  ln_steep

        ; --- Пологая линия (|dx| >= |dy|) ---
        LDI     R3, #0
        CMP     R7, #0
        JMP.EQ  ln_flat_step
        MOV     R1, R9
        MOV     R2, R7
        CALL    math_fdiv16             ; R3 = (|dy| << 16) / |dx|
ln_flat_step:
        MOV     BANK, #1
        MOV     DXI1, R8
        MOV     DXF1, #0
        CMP     R16, #0
        JMP.LT  ln_flat_neg_y
        MOV     DYI1, #0
        MOV     DYF1, R3
        JMP     ln_draw_go
ln_flat_neg_y:
        CMP     R3, #0
        JMP.EQ  ln_flat_zero_y
        LDI     R0, #0
        SUB     R0, R3
        MOV     DYF1, R0
        LDI     R0, #-1
        MOV     DYI1, R0
        JMP     ln_draw_go
ln_flat_zero_y:
        MOV     DYI1, #0
        MOV     DYF1, #0
        JMP     ln_draw_go

        ; --- Крутая линия (|dy| > |dx|) ---
ln_steep:
        MOV     R1, R7
        MOV     R2, R9
        CALL    math_fdiv16             ; R3 = (|dx| << 16) / |dy|
        MOV     R7, R9                  ; длина цикла в пикселях = |dy|
        MOV     BANK, #1
        MOV     DYI1, R16
        MOV     DYF1, #0
        CMP     R8, #0
        JMP.LT  ln_steep_neg_x
        MOV     DXI1, #0
        MOV     DXF1, R3
        JMP     ln_draw_go
ln_steep_neg_x:
        CMP     R3, #0
        JMP.EQ  ln_steep_zero_x
        LDI     R0, #0
        SUB     R0, R3
        MOV     DXF1, R0
        LDI     R0, #-1
        MOV     DXI1, R0
        JMP     ln_draw_go
ln_steep_zero_x:
        MOV     DXI1, #0
        MOV     DXF1, #0

ln_draw_go:
        MOV     BANK, #0
        LDI     R0, #0x8000
        MOV     XF1, R0
        MOV     YF1, R0
        MOV     XI1, R28
        MOV     YI1, R29
        ADD     R7, #1
        MOV     LOOP_CNT, R7
ln_pix_loop:
      L MOV     DATA1, ZERO

ln_next:
        SUB     R23, #1
        JMP     ln_loop

ln_done:
        FLUSH   CH1
        JMP     epilogue_done
