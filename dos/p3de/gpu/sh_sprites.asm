; === FILE: gpu/sh_sprites.asm ===
; Диспетчер и специализированные пиксельные конвейеры спрайтов
; Ожидает:
;   Sprite (5 слов): x, y, frame_addr (в словах), shader, arg
;   FrameDesc (6 слов): offset, stride, w, h, ax, ay

sh_sprites:
        CALL    prologue_args
        MOV     R18, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R18

        ; Читаем TableDesc списка спрайтов
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; kind
        MOV     ZERO, DATA0             ; flags
        MOV     ZERO, DATA0             ; count
        MOV     R3, DATA0               ; src_bank (таблица спрайтов и FrameDesc)
        MOV     R2, DATA0               ; src_offset (в байтах)
        MOV     R5, DATA0               ; dst_bank (общий банк пикселей спрайтов)

        ; Вычисляем начальный адрес списка спрайтов в словах: (src_offset >> 1) + first * 5
        SHR     R2, #1
        LDI     R0, #5
        MUL     R0, R22
        ADD     R2, R0                  ; R2 = текущий адрес Sprite в словах (XI0)

        ; Настраиваем страницы каналов 0 и 2 ОДИН РАЗ на всю таблицу
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        LDI     R0, #0x0100             ; 8 bpp линейный режим
        OR      R0, R5
        MOV     MODE_PAGE2, R0

        ; Настраиваем постоянные шаги каналов 0, 1, 2 ОДИН РАЗ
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

        ; Прямое чтение 6 слов FrameDesc по frame_addr (без смены MODE_PAGE0!)
        MOV     XI0, R19
        MOV     R25, DATA0              ; [0] offset (байты в dst_bank)
        MOV     R26, DATA0              ; [1] stride (байты)
        MOV     R27, DATA0              ; [2] w (ширина)
        MOV     R29, DATA0              ; [3] h (высота)
        MOV     R28, DATA0              ; [4] ax (anchor X)
        MOV     R30, DATA0              ; [5] ay (anchor Y)

        ; Обработка FLIP_X (бит 14 = 0x4000)
        LDI     R17, #1                 ; R17 = шаг источника DXI2 (+1)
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
        LDI     R0, #0x8000
        TST     R24, R0
        JMP.EQ  spr_no_flip_y
        MOV     R0, R29
        SUB     R0, #1
        SUB     R0, R30
        MOV     R30, R0                 ; ay = h - 1 - ay
spr_no_flip_y:

        ; Экранные координаты с учетом камеры и anchor
        SUB     R8, R14
        SUB     R8, R28                 ; x = x - cam_x - ax
        SUB     R9, R15
        SUB     R9, R30                 ; y = y - cam_y - ay

        ; Грубый culling по границам вьюпорта (R10=XMIN, R11=XMAX, R12=YMIN, R13=YMAX)
        CMP     R8, R11
        JMP.GT  spr_next
        CMP     R9, R13
        JMP.GT  spr_next
        MOV     R0, R8
        ADD     R0, R27
        CMP     R0, R10
        JMP.LE  spr_next
        MOV     R0, R9
        ADD     R0, R29
        CMP     R0, R12
        JMP.LE  spr_next

        ; Подготовка начальной строки текстуры R19 и шага по Y (R20: +1 или -1)
        LDI     R0, #0x8000
        TST     R24, R0
        JMP.NE  spr_init_y_flip
        LDI     R19, #0                 ; сверху вниз: старт с 0
        LDI     R20, #1                 ; шаг +1
        JMP     spr_clip_top
spr_init_y_flip:
        MOV     R19, R29
        SUB     R19, #1                 ; снизу вверх: старт с h - 1
        LDI     R20, #-1                ; шаг -1

spr_clip_top:
        ; Вертикальный клиппинг сверху (если y < YMIN1)
        CMP     R9, R12
        JMP.GE  spr_clip_bot
        MOV     R0, R12
        SUB     R0, R9                  ; сколько строк обрезать сверху
        SUB     R29, R0                 ; уменьшаем высоту h
        MOV     R9, R12                 ; y = YMIN1
        CMP     R20, #0
        JMP.LT  spr_clip_top_fy
        ADD     R19, R0
        JMP     spr_clip_bot
spr_clip_top_fy:
        SUB     R19, R0

spr_clip_bot:
        ; Вертикальный клиппинг снизу (если y + h - 1 > YMAX1)
        MOV     R0, R9
        ADD     R0, R29
        SUB     R0, #1
        CMP     R0, R13
        JMP.LE  spr_dispatch
        SUB     R0, R13
        SUB     R29, R0

spr_dispatch:
        CMP     R29, #0
        JMP.LE  spr_next

        ; Общая установка PITCH2 и DXI2 перед прыжком в шейдер
        MOV     BANK, #4
        MOV     PITCH2, R26
        MOV     BANK, #1
        MOV     DXI2, R17

        ; Если указан общий вход __SH_SPRITES, направляем в базовый прозрачный конвейер
        LDI     R0, #__SH_SPRITES
        CMP     R16, R0
        JMP.EQ  spr_pipe_key

        ; Прямой 1-тактовый переход в выбранный шейдер экземпляра
        JMP     R16

spr_next:
        SUB     R23, #1
        JMP     spr_loop

spr_exit:
        JMP     epilogue_done

; -------------------------------------------------------------------------
; 1. Базовый прозрачный шейдер (KEY1 = 0, копирование пикселей)
; -------------------------------------------------------------------------
spr_pipe_key:
        MOV     BANK, #3
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        LDI     R0, #spr_key_pix
        MOV     LOOP_TGT, R0
spr_key_row:
        MOV     BANK, #0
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
        JMP     spr_next

; -------------------------------------------------------------------------
; 2. Непрозрачный шейдер (ALU_CTL1 = 0, без проверки прозрачности)
; -------------------------------------------------------------------------
spr_pipe_opaque:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        LDI     R0, #spr_opq_pix
        MOV     LOOP_TGT, R0
spr_opq_row:
        MOV     BANK, #0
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
        JMP     spr_next

; -------------------------------------------------------------------------
; 3. Шейдер вспышки силуэта при попадании (arg & 0xFF = цвет заливки, KEY1 = 0)
; -------------------------------------------------------------------------
spr_pipe_flash:
        MOV     R21, R24
        AND     R21, #0x00FF            ; R21 = цвет вспышки
        MOV     BANK, #3
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        LDI     R0, #spr_fls_pix
        MOV     LOOP_TGT, R0
spr_fls_row:
        MOV     BANK, #0
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27
spr_fls_pix:
        MOV     R0, DATA2
        CMP     R0, #0
        JMP.EQ  spr_fls_skip
        MOV     DATA1, R21
        JMP     spr_fls_cont
spr_fls_skip:
        MOV     DATA1, ZERO             ; прозрачный пиксель отбрасывается по KEY1=0
spr_fls_cont:
        NOP
        L NOP
        ADD     R19, R20
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_fls_row
        JMP     spr_next

; -------------------------------------------------------------------------
; 4. Шейдер сдвига палитры (arg & 0xFF = смещение палитры для ненулевых пикселей)
; -------------------------------------------------------------------------
spr_pipe_pal:
        MOV     R21, R24
        AND     R21, #0x00FF            ; R21 = смещение палитры
        MOV     BANK, #3
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        LDI     R0, #spr_pal_pix
        MOV     LOOP_TGT, R0
spr_pal_row:
        MOV     BANK, #0
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27
spr_pal_pix:
        MOV     R0, DATA2
        CMP     R0, #0
        JMP.EQ  spr_pal_zero
        ADD     R0, R21
spr_pal_zero:
      L MOV     DATA1, R0
        ADD     R19, R20
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_pal_row
        JMP     spr_next
