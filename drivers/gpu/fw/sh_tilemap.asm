; === FILE: gpu/sh_tilemap.asm ===
; Два входа:
;   sh_tilemap        — быстрый рендер без таблицы сдвигов (0 проверок в горячем цикле)
;   sh_tilemap_scroll — рендер с H-Scroll (построчным/полосовым) и Column V-Scroll (флаг 0x20)

sh_tilemap:
        MOV     R24, SHADOW             ; сохраняем адрес возврата
        LDI     R22, #0xFFFF            ; режим без таблицы сдвигов
        JMP     tm_common_init

sh_tilemap_scroll:
        MOV     R24, SHADOW             ; сохраняем адрес возврата
        LDI     R22, #0                 ; флаг: нужно прочитать таблицу сдвигов

tm_common_init:
        ; Читаем TableDesc тайлмапа (индекс в старшем байте R5)
        MOV     R0, R5
        SHR     R0, #8
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R25, DATA0              ; [3] src_bank (банк карты)
        MOV     R19, DATA0              ; [4] src_offset (байты)
        MOV     R30, DATA0              ; [5] dst_bank (банк пикселей тайлов)
        MOV     ZERO, DATA0             ; [6] dst_offset
        MOV     R27, DATA0              ; [7] map_w
        MOV     R28, DATA0              ; [8] map_h
        MOV     ZERO, DATA0             ; [9] aux
        MOV     R26, DATA0              ; [10] param0 = (l2h << 4) | l2w
        MOV     R29, DATA0              ; [11] param1 = маска адреса тайла (0xFFC0)

        SHR     R19, #1                 ; R19 = смещение карты в словах

        ; Вычисляем tile_w (R18) и tile_h (R20) из param0 (R26)
        MOV     R1, R26
        MOV     R2, R1
        AND     R2, #0x000F
        LDI     R18, #1
        CMP     R2, #0
        JMP.EQ  tm_tw_ok
tm_tw_loop:
        ADD     R18, R18
        SUB     R2, #1
        JMP.NE  tm_tw_loop
tm_tw_ok:
        SHR     R1, #4
        AND     R1, #0x000F
        LDI     R20, #1
        CMP     R1, #0
        JMP.EQ  tm_th_ok
tm_th_loop:
        ADD     R20, R20
        SUB     R1, #1
        JMP.NE  tm_th_loop
tm_th_ok:

        ; Читаем TableDesc таблицы сдвигов только если зашли через sh_tilemap_scroll (R22 == 0)
        CMP     R22, #-1
        JMP.EQ  tm_shifts_ok
        MOV     R0, R6
        AND     R0, #0x00FF
        CMP     R0, #0x00FF
        JMP.EQ  tm_no_shifts
        CALL    seek_table_desc
        MOV     ZERO, DATA0
        MOV     ZERO, DATA0
        MOV     ZERO, DATA0
        MOV     R22, DATA0              ; R22 = shift_bank
        MOV     R21, DATA0              ; R21 = shift_offset
        SHR     R21, #1
        JMP     tm_shifts_ok
tm_no_shifts:
        LDI     R22, #0xFFFF
tm_shifts_ok:
        ; Все seek_table_desc завершены — теперь можно переложить адрес возврата в R31
        MOV     R31, R24

        ; Настраиваем канал 2 (пиксели тайлов) и шаги каналов ОДИН РАЗ на слой
        MOV     BANK, #4
        LDI     R0, #0x0100             ; 8 bpp линейный режим
        OR      R0, R30
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, #0
        MOV     MODE_PAGE0, R25         ; ставим канал 0 на банк карты
        MOV     PITCH0, #0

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

        ; Кэш режима прозрачности в R2 (0xFFFF = не инициализирован)
        LDI     R2, #0xFFFF

        ; Фильтр приоритета (0x0000 = основной проход)
        TST     R4, #0x0080
        JMP.EQ  tm_pass0
        LDI     R24, #0x0004
        JMP     tm_start_y
tm_pass0:
        LDI     R24, #0x0000

tm_start_y:
        MOV     R0, R20
        SUB     R0, #1
        MOV     R6, R9
        AND     R6, R0
        MOV     R7, R12
        SUB     R7, R6
        MOV     R3, R9
        MOV     R1, R26
        SHR     R1, #4
        AND     R1, #0x000F
        CMP     R1, #0
        JMP.EQ  tm_row_loop
tm_sy_shift:
        SAR     R3, #1
        SUB     R1, #1
        JMP.NE  tm_sy_shift

tm_row_loop:
        LDI     R0, #0x8000
        TST     R7, R0
        JMP.NE  tm_row_in_bounds
        CMP     R7, R13
        JMP.GT  tm_exit

tm_row_in_bounds:
        MOV     R14, R3
        TST     R4, #0x0008
        JMP.EQ  tm_no_wrap_y
        MOV     R15, R28
        SUB     R15, #1
        AND     R14, R15
        JMP     tm_y_ok
tm_no_wrap_y:
        CMP     R14, #0
        JMP.LT  tm_next_row
        CMP     R14, R28
        JMP.GE  tm_next_row

tm_y_ok:
        MOV     R15, R14
        MUL     R15, R27
        ADD     R15, R19

        ; Начальный X колонки и экранный X полосы (из базового scroll_x в R8)
        MOV     R0, R18
        SUB     R0, #1
        MOV     R1, R8
        AND     R1, R0
        MOV     R17, R10
        SUB     R17, R1
        MOV     R16, R8
        MOV     R1, R26
        AND     R1, #0x000F
        CMP     R1, #0
        JMP.EQ  tm_col_init
tm_sx_shift:
        SAR     R16, #1
        SUB     R1, #1
        JMP.NE  tm_sx_shift

tm_col_init:
        LDI     R23, #0                 ; индекс колонки на экране (для sh_tilemap_scroll)
        CMP     R22, #-1
        JMP.EQ  tm_col_loop
        ; Запас 2 тайла слева для sh_tilemap_scroll (убирает вырезы и рывки по краям)
        SUB     R17, R18
        SUB     R17, R18
        SUB     R16, #2

tm_col_loop:
        LDI     R0, #0x8000
        TST     R17, R0
        JMP.NE  tm_col_in_bounds
        MOV     R0, R11
        CMP     R22, #-1
        JMP.EQ  tm_chk_right
        ADD     R0, R18
        ADD     R0, R18                 ; запас 2 тайла справа для sh_tilemap_scroll
tm_chk_right:
        CMP     R17, R0
        JMP.GT  tm_next_row

tm_col_in_bounds:
        MOV     R6, R16
        TST     R4, #0x0004
        JMP.EQ  tm_no_wrap_x
        MOV     R1, R27
        SUB     R1, #1
        AND     R6, R1
        JMP     tm_x_ok
tm_no_wrap_x:
        CMP     R6, #0
        JMP.LT  tm_next_col
        CMP     R6, R27
        JMP.GE  tm_next_col

tm_x_ok:
        ; Читаем слово карты (MODE_PAGE0 стоит на R25)
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R1, R15
        ADD     R1, R6
        MOV     XI0, R1
        MOV     R1, DATA0

        MOV     R6, R1
        AND     R6, R29                 ; R6 = смещение пикселей тайла
        CMP     R6, #0
        JMP.EQ  tm_next_col

        MOV     R14, R1
        AND     R14, #0x0004
        CMP     R14, R24
        JMP.NE  tm_next_col

        ; Кэш режима прозрачности в R2
        MOV     R14, R1
        AND     R14, #0x0008
        TST     R4, #0x0002
        JMP.EQ  tm_chk_cache
        LDI     R14, #0x0008
tm_chk_cache:
        CMP     R14, R2
        JMP.EQ  tm_dispatch_tile
        MOV     R2, R14
        MOV     BANK, #3
        CMP     R2, #0
        JMP.NE  tm_set_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     tm_dispatch_tile
tm_set_opaque:
        LDI     ALU_CTL1, #0x0000

tm_dispatch_tile:
        ; Расходимся на быстрый рендер без проверок (R22 == -1) и рендер со скролл-таблицей
        CMP     R22, #-1
        JMP.NE  tm_draw_tile_scroll

; --- 1. Быстрый цикл отрисовки тайла (SH_TILEMAP, без проверок сдвигов) ---
tm_draw_tile_fast:
        MOV     BANK, #0
        LDI     R0, #tm_fast_pix
        MOV     LOOP_TGT, R0
        MOV     R1, R20
        MOV     R14, R7
tm_fast_y:
        MOV     XI2, R6
        MOV     YI2, #0
        MOV     XI1, R17
        MOV     YI1, R14
        MOV     LOOP_CNT, R18
tm_fast_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0

        ADD     R6, R18
        ADD     R14, #1
        SUB     R1, #1
        JMP.NE  tm_fast_y
        JMP     tm_next_col

; --- 2. Цикл отрисовки тайла со скролл-таблицей (SH_TILEMAP_SCROLL) ---
tm_draw_tile_scroll:
        MOV     BANK, #0
        LDI     R0, #tm_scr_pix
        MOV     LOOP_TGT, R0
        MOV     R1, R20
        MOV     R14, R7

        ; Если включён бит 0x20 -> Column V-Scroll по колонке R23
        TST     R4, #0x0020
        JMP.EQ  tm_scr_y
        MOV     R0, R21
        ADD     R0, R23
        MOV     BANK, #4
        MOV     MODE_PAGE0, R22
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R0
        ADD     R14, DATA0
        MOV     BANK, #4
        MOV     MODE_PAGE0, R25
        MOV     BANK, #0

tm_scr_y:
        MOV     R5, R17
        ; Если бит 0x20 == 0 -> Line H-Scroll по строке R14
        TST     R4, #0x0020
        JMP.NE  tm_scr_span
        MOV     R0, R14
        SUB     R0, R12
        JMP.LT  tm_scr_span
        TST     R4, #0x0040
        JMP.NE  tm_scr_hread
        SHR     R0, #3                  ; полосовой H-Scroll, если бит 0x40 == 0
tm_scr_hread:
        ADD     R0, R21
        MOV     BANK, #4
        MOV     MODE_PAGE0, R22
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R0
        ADD     R5, DATA0
        MOV     BANK, #4
        MOV     MODE_PAGE0, R25
        MOV     BANK, #0

tm_scr_span:
        MOV     XI2, R6
        MOV     YI2, #0
        MOV     XI1, R5
        MOV     YI1, R14
        MOV     LOOP_CNT, R18
tm_scr_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0

        ADD     R6, R18
        ADD     R14, #1
        SUB     R1, #1
        JMP.NE  tm_scr_y

tm_next_col:
        ADD     R16, #1
        ADD     R17, R18
        ADD     R23, #1
        JMP     tm_col_loop

tm_next_row:
        ADD     R3, #1
        ADD     R7, R20
        JMP     tm_row_loop

tm_exit:
        MOV     SHADOW, R31
        RET
