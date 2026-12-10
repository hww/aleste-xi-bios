; === FILE: gpu/sh_sprites.asm ===
; Облегчённый диспетчер и специализированные конвейеры спрайтов:
;   - Общие пайплайны (KEY, OPAQUE, FLASH, PAL) используются и в SH_SPRITES, и в SH_PARTICLES
;   - Возврат из пайплайна выполняется по JMP R21

sh_sprites:
        CALL    prologue_args
        MOV     R28, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R28

        ; Читаем TableDesc списка спрайтов
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R3, DATA0               ; [3] src_bank (таблица спрайтов и FrameDesc)
        MOV     R2, DATA0               ; [4] src_offset (байты)
        MOV     R5, DATA0               ; [5] dst_bank (общий банк пикселей спрайтов)

        ; Начальный адрес списка спрайтов в словах: (src_offset >> 1) + first * 5
        SHR     R2, #1
        MOV     R0, R22
        MUL     R0, #5
        ADD     R2, R0                  ; R2 = текущий адрес Sprite в словах (XI0)

        ; Настраиваем страницы каналов 0 и 2 ОДИН РАЗ на всю таблицу
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        LDI     R0, #0x0100             ; 8 bpp линейный режим
        OR      R0, R5
        MOV     MODE_PAGE2, R0

        ; Постоянные шаги каналов 0, 1, 2 ОДИН РАЗ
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
        MOV     DXF2, #0
        MOV     DYF2, #0

spr_loop:
        CMP     R23, #0
        JMP.EQ  spr_exit

        ; Читаем 5 слов Sprite
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2
        MOV     R8,  DATA0              ; [0] x
        MOV     R9,  DATA0              ; [1] y
        MOV     R19, DATA0              ; [2] frame_addr (прямой адрес FrameDesc в словах)
        MOV     R16, DATA0              ; [3] shader (адрес в ROM)
        MOV     R24, DATA0              ; [4] arg (флипы + параметр шейдера)
        ADD     R2, #5                  ; сдвигаем указатель на следующий Sprite

        ; Пропуск неактивного спрайта (frame_addr == 0 или shader == 0)
        CMP     R19, #0
        JMP.EQ  spr_next
        CMP     R16, #0
        JMP.EQ  spr_next

        ; Прямое чтение 6 слов FrameDesc по frame_addr
        MOV     XI0, R19
        MOV     R25, DATA0              ; [0] offset (байты в dst_bank)
        MOV     R26, DATA0              ; [1] stride (байты)
        MOV     R27, DATA0              ; [2] w (ширина)
        MOV     R29, DATA0              ; [3] h (высота)
        MOV     R28, DATA0              ; [4] ax (anchor X)
        MOV     R30, DATA0              ; [5] ay (anchor Y)

        ; Обработка FLIP_X (бит 14 = 0x4000)
        LDI     R17, #1                 ; DXI2 = +1
        LDI     R0, #0x4000
        TST     R24, R0
        JMP.EQ  spr_no_flip_x
        MOV     R0, R27
        SUB     R0, #1
        SUB     R0, R28
        MOV     R28, R0                 ; ax = w - 1 - ax
        ADD     R25, R27
        SUB     R25, #1                 ; старт с правого края строки
        LDI     R17, #-1                ; DXI2 = -1
spr_no_flip_x:

        ; Обработка FLIP_Y (бит 15 = 0x8000)
        LDI     R19, #0                 ; начальная строка текстуры YI2 = 0
        LDI     R20, #1                 ; шаг по Y = +1
        LDI     R0, #0x8000
        TST     R24, R0
        JMP.EQ  spr_coords
        MOV     R0, R29
        SUB     R0, #1
        SUB     R0, R30
        MOV     R30, R0                 ; ay = h - 1 - ay
        MOV     R19, R29
        SUB     R19, #1                 ; YI2 = h - 1
        LDI     R20, #-1                ; шаг по Y = -1

spr_coords:
        ; Экранные координаты с учетом камеры и anchor
        SUB     R8, R14
        SUB     R8, R28                 ; x = x - cam_x - ax
        SUB     R9, R15
        SUB     R9, R30                 ; y = y - cam_y - ay

        ; Установка PITCH2 и DXI2
        MOV     BANK, #4
        MOV     PITCH2, R26
        MOV     BANK, #1
        MOV     DXI2, R17

        ; Адрес возврата после отрисовки одного спрайта
        LDI     R21, #spr_next

        ; Если указан общий вектор __SH_SPRITES, идем в прозрачный конвейер
        LDI     R0, #__SH_SPRITES
        CMP     R16, R0
        JMP.EQ  spr_pipe_key

        ; Прямой 1-тактовый переход в выбранный шейдер экземпляра
        JMP     R16

spr_next:
        SUB     R23, #1
        JMP     spr_loop

spr_exit:
        ; Возвращаем ALU_CTL1 в режим прямого копирования (0x0000) перед выходом
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        JMP     epilogue_done

; -------------------------------------------------------------------------
; 1. Прозрачный шейдер (KEY1 = 0, PASS A)
; -------------------------------------------------------------------------
spr_pipe_key:
        MOV     BANK, #3
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        LDI     R0, #spr_key_pix
        MOV     LOOP_TGT, R0
        MOV     BANK, #0
spr_key_row:
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27
spr_key_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0
        ADD     R19, R20
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_key_row
        JMP     R21

; -------------------------------------------------------------------------
; 2. Непрозрачный шейдер (ALU_CTL1 = 0x0000, PASS A)
; -------------------------------------------------------------------------
spr_pipe_opaque:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        LDI     R0, #spr_opq_pix
        MOV     LOOP_TGT, R0
        MOV     BANK, #0
spr_opq_row:
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27
spr_opq_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0
        ADD     R19, R20
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_opq_row
        JMP     R21

; -------------------------------------------------------------------------
; 3. Шейдер вспышки силуэта (arg & 0xFF = цвет B1, KEY1 = 0, ALU_CTL1 = 0x0810)
; -------------------------------------------------------------------------
spr_pipe_flash:
        MOV     R0, R24
        AND     R0, #0x00FF
        MOV     BANK, #3
        MOV     B1, R0
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0810       ; PASS B1, писать при A != KEY1
        LDI     R0, #spr_fls_pix
        MOV     LOOP_TGT, R0
        MOV     BANK, #0
spr_fls_row:
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27
spr_fls_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0
        ADD     R19, R20
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_fls_row
        JMP     R21

; -------------------------------------------------------------------------
; 4. Шейдер сдвига палитры (arg & 0xFF = смещение B1, KEY1 = 0, ALU_CTL1 = 0x0805)
; -------------------------------------------------------------------------
spr_pipe_pal:
        MOV     R0, R24
        AND     R0, #0x00FF
        MOV     BANK, #3
        MOV     B1, R0
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0805       ; ADD (X=A, Y=B1), писать при A != KEY1
        LDI     R0, #spr_pal_pix
        MOV     LOOP_TGT, R0
        MOV     BANK, #0
spr_pipe_pal_row:
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27
spr_pal_pix:
        MOV     R0, DATA2
      L MOV     DATA1, R0
        ADD     R19, R20
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_pipe_pal_row
        JMP     R21
