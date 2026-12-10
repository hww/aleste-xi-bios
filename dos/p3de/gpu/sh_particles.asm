; === FILE: gpu/sh_particles.asm ===
; Рой частиц с общим ассетом (FrameDesc) и индивидуальным arg на каждую частицу:
;   - TableDesc[args.table]: src_bank/src_offset = Particle[], dst_bank = банк пикселей, aux = frame_addr (слова)
;   - args.param: прямой адрес шейдера отрисовки (SH_SPRITES_KEY / FLASH / PAL / OPAQUE; 0 = KEY)
;   - Элемент Particle: 3 слова (x, y, arg; arg == 0xFFFF -> пропуск)

sh_particles:
        CALL    prologue_args
        MOV     R28, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R28

        ; Выбираем шейдер отрисовки (если args.param == 0 -> __SH_SPRITES_KEY)
        MOV     R16, R24
        CMP     R16, #0
        JMP.NE  part_sh_ok
        LDI     R16, #__SH_SPRITES_KEY
part_sh_ok:

        ; Читаем TableDesc роя частиц
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; [0] kind
        MOV     ZERO, DATA0             ; [1] flags
        MOV     ZERO, DATA0             ; [2] count
        MOV     R3, DATA0               ; [3] src_bank (массив Particle)
        MOV     R2, DATA0               ; [4] src_offset (байты)
        MOV     R5, DATA0               ; [5] dst_bank (банк пикселей ассета)
        MOV     ZERO, DATA0             ; [6] dst_offset
        MOV     ZERO, DATA0             ; [7] w
        MOV     ZERO, DATA0             ; [8] h
        MOV     R19, DATA0              ; [9] aux = общий frame_addr в словах

        CMP     R19, #0
        JMP.EQ  part_exit
        CMP     R23, #0
        JMP.EQ  part_exit

        ; Начальный адрес массива Particle в словах: (src_offset >> 1) + first * 3
        SHR     R2, #1
        MOV     R0, R22
        MUL     R0, #3
        ADD     R2, R0                  ; R2 = указатель чтения Particle[] в словах

        ; Настраиваем страницы CH0 (таблицы) и CH2 (8 bpp пиксели ассета) ОДИН РАЗ
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        LDI     R0, #0x0100
        OR      R0, R5
        MOV     MODE_PAGE2, R0

        ; Читаем общий FrameDesc (6 слов) ОДИН РАЗ перед циклом по частицам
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

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R19
        MOV     R10, DATA0              ; [0] base_offset (байты в dst_bank)
        MOV     R11, DATA0              ; [1] stride (байты)
        MOV     R12, DATA0              ; [2] w (ширина)
        MOV     R13, DATA0              ; [3] h (высота)
        MOV     R30, DATA0              ; [4] base_ax
        MOV     R31, DATA0              ; [5] base_ay

        MOV     BANK, #4
        MOV     PITCH2, R11

        ; Адрес возврата из спрайтового пайплайна для каждой частицы
        LDI     R21, #part_next

part_loop:
        CMP     R23, #0
        JMP.EQ  part_exit

        ; Читаем 3 слова Particle (x, y, arg)
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2
        MOV     R8,  DATA0              ; [0] x
        MOV     R9,  DATA0              ; [1] y
        MOV     R24, DATA0              ; [2] arg
        ADD     R2, #3

        ; Пропуск выключенной частицы (arg == 0xFFFF)
        CMP     R24, #-1
        JMP.EQ  part_next

        ; Восстанавливаем параметры общего кадра в рабочие регистры пайплайна
        MOV     R25, R10                ; offset
        MOV     R27, R12                ; w
        MOV     R29, R13                ; h
        MOV     R28, R30                ; ax
        MOV     R18, R31                ; ay

        ; Обработка FLIP_X (0x4000)
        LDI     R17, #1
        LDI     R0, #0x4000
        TST     R24, R0
        JMP.EQ  part_no_fx
        MOV     R0, R27
        SUB     R0, #1
        SUB     R0, R28
        MOV     R28, R0
        ADD     R25, R27
        SUB     R25, #1
        LDI     R17, #-1
part_no_fx:

        ; Обработка FLIP_Y (0x8000)
        LDI     R19, #0
        LDI     R20, #1
        LDI     R0, #0x8000
        TST     R24, R0
        JMP.EQ  part_coords
        MOV     R0, R29
        SUB     R0, #1
        SUB     R0, R18
        MOV     R18, R0
        MOV     R19, R29
        SUB     R19, #1
        LDI     R20, #-1

part_coords:
        SUB     R8, R14
        SUB     R8, R28
        SUB     R9, R15
        SUB     R9, R18

        MOV     BANK, #1
        MOV     DXI2, R17

        ; Прямой переход в общий спрайтовый пайплайн (вернётся по JMP R21 в part_next)
        JMP     R16

part_next:
        SUB     R23, #1
        JMP     part_loop

part_exit:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        JMP     epilogue_done
