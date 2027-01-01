; === FILE: gpu/sh_text.asm ===
sh_text:
        CALL    prologue_args
        MOV     R28, SHADOW             ; сохраняем адрес возврата
        CALL    setup_viewport_ch1
        MOV     SHADOW, R28

        ; Вычисляем стартовые экранные координаты X (R18) и Y (R16)
        MOV     R18, R24
        AND     R18, #0x00FF
        ADD     R18, R10                ; X += VP_XMIN
        MOV     R16, R24
        SHR     R16, #8
        ADD     R16, R12                ; Y += VP_YMIN

        ; Читаем TableDesc текстового буфера (CH0)
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     R1, DATA0               ; [1] flags (bit 0: 1 = прозрачный фон, 0 = с фоном bg)
        MOV     ZERO, DATA0             ; [2] count
        MOV     R3, DATA0               ; [3] src_bank (текст)
        MOV     R2, DATA0               ; [4] src_offset
        MOV     ZERO, DATA0             ; [5] dst_bank
        MOV     ZERO, DATA0             ; [6] dst_offset
        MOV     R5, DATA0               ; [7] cols (символов в строке)
        MOV     R6, DATA0               ; [8] rows (строк)
        MOV     R4, DATA0               ; [9] aux (индекс таблицы шрифта)
        MOV     R7, DATA0               ; [10] param0 (pal_base)

        ; Читаем TableDesc шрифта (CH0)
        MOV     R0, R4
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R9, DATA0               ; [3] font_bank
        MOV     R8, DATA0               ; [4] font_offset (в байтах)
        MOV     ZERO, DATA0             ; [5] dst_bank
        MOV     ZERO, DATA0             ; [6] dst_offset
        MOV     R26, DATA0              ; [7] glyph_w (8)
        MOV     R27, DATA0              ; [8] glyph_h (8)
        MOV     ZERO, DATA0             ; [9] aux
        MOV     R28, DATA0              ; [10] first_char (0x20)

        SHR     R2, #1                  ; смещение текста в словах

        ; Настраиваем CH0 (текст) и CH2 (1 bpp шрифт: FMT=4 -> 0x0400)
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        LDI     R0, #0x0400
        OR      R0, R9
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, #0

        ; Шаги CH0, CH1, CH2 ставим ОДИН РАЗ на весь вызов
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

        ; Настраиваем KEY1 = 0 и цель цикла пикселей ОДИН РАЗ
        MOV     BANK, #3
        MOV     KEY1, #0
        LDI     R0, #glyph_x_loop
        MOV     LOOP_TGT, R0

        ; Устанавливаем начальный адрес чтения текста на CH0 ОДИН РАЗ
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2

        ; Кэш текущего цвета fg в R17 (0xFFFF = не инициализирован)
        LDI     R17, #0xFFFF

        MOV     R29, R16                ; R29 = текущий экранный Y строки символов
text_row_loop:
        MOV     R30, R18                ; R30 = текущий экранный X символа
        MOV     R19, R5                 ; R19 = счётчик символов в строке
text_col_loop:
        MOV     BANK, #0
        MOV     R0, DATA0               ; читаем пару (char | attr << 8)
        MOV     R2, R0
        AND     R2, #0x00FF             ; R2 = ASCII код
        SUB     R2, R28                 ; R2 = индекс глифа
        MOV     R3, R0
        SHR     R3, #8
        AND     R3, #0x000F             ; R3 = цвет фона bg
        SHR     R0, #12                 ; R0 = цвет текста fg
        ADD     R0, R7                  ; fg += pal_base
        ADD     R3, R7                  ; bg += pal_base

        ; Вычисляем битовый адрес глифа в шрифте: (font_offset + glyph_idx * glyph_h) * 8
        MOV     R4, R2
        MUL     R4, R27
        ADD     R4, R8
        MUL     R4, #8                  ; R4 = битовый адрес 1-й строки глифа

        ; Если фон непрозрачный (R1 & 1 == 0), заливаем фон (A == 0 -> B1 = bg)
        TST     R1, #1
        JMP.NE  txt_fg_prep
        MOV     BANK, #3
        MOV     B1, R3
        LDI     ALU_CTL1, #0x0410       ; PASS B1, запись при A == KEY1 (0)
        LDI     R16, #txt_bg_x
        MOV     LOOP_TGT, R16           ; цикл фона
        LDI     R17, #0xFFFF            ; сброс кэша fg
        MOV     BANK, #0
        MOV     R24, R27
        MOV     R25, R29
        MOV     R16, R4
txt_bg_y:
        MOV     XI2, R16
        MOV     YI2, #0
        MOV     XI1, R30
        MOV     YI1, R25
        MOV     LOOP_CNT, R26
txt_bg_x:
        MOV     R23, DATA2
      L MOV     DATA1, R23
        ADD     R16, R26
        ADD     R25, #1
        SUB     R24, #1
        JMP.NE  txt_bg_y

txt_fg_prep:
        ; Обновляем B1 и ALU_CTL1 только если цвет fg изменился
        CMP     R0, R17
        JMP.EQ  txt_draw_fg
        MOV     R17, R0
        MOV     BANK, #3
        MOV     B1, R17
        LDI     ALU_CTL1, #0x0810       ; PASS B1, запись при A != KEY1 (0)

txt_draw_fg:
        MOV     BANK, #3
        LDI     R16, #glyph_x_loop
        MOV     LOOP_TGT, R16           ; цикл глифа
        MOV     BANK, #0
        MOV     R24, R27
        MOV     R25, R29
glyph_y_loop:
        MOV     XI2, R4
        MOV     YI2, #0
        MOV     XI1, R30
        MOV     YI1, R25
        MOV     LOOP_CNT, R26
glyph_x_loop:
        MOV     R23, DATA2
      L MOV     DATA1, R23

        ADD     R4, R26
        ADD     R25, #1
        SUB     R24, #1
        JMP.NE  glyph_y_loop

        ADD     R30, R26
        SUB     R19, #1
        JMP.NE  text_col_loop

        ADD     R29, R27
        SUB     R6, #1
        JMP.NE  text_row_loop

        ; Обязательно сбрасываем ALU_CTL1 в 0x0000 (PASS A), чтобы следующие шейдеры не подменяли данные на B1!
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        JMP     epilogue_done