; ============================================================================
; sh_calc_parallax.asm — Shader ID 8 (0x0028): Parallax Scroll Calculator
; Вычисляет layer.scroll_x = (vp.cam_x * layer.par_x) >> 8
;           layer.scroll_y = (vp.cam_y * layer.par_y) >> 8
; GpuArgs: table = DIR_LAYERS, viewport = VP_MAIN, first = R22, count = R23
; ============================================================================
sh_calc_parallax:
        CALL    prologue_args

        ; 1. Читаем cam_x (R14) и cam_y (R15) из Viewport[R20]
        LDI     R0, #0                  ; Directory[0] = VIEWPORTS
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R1, DATA0               ; +6: src_bank
        MOV     R0, DATA0               ; +8: src_offset (bytes)

        SHR     R0, #1
        MOV     R2, R20
        ADD     R2, R2
        ADD     R2, R2
        ADD     R2, R2
        ADD     R0, R2

        MOV     BANK, #4
        MOV     MODE_PAGE0, R1
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R0

        MOV     ZERO, DATA0             ; +0: min_x
        MOV     ZERO, DATA0             ; +2: max_x
        MOV     ZERO, DATA0             ; +4: min_y
        MOV     ZERO, DATA0             ; +6: max_y
        MOV     R14, DATA0              ; +8: cam_x (i16)
        MOV     R15, DATA0              ; +10: cam_y (i16)

        ; 2. Находим адрес массива Layer[] в TableDesc[R21]
        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: total count
        MOV     R3, DATA0               ; +6: layers_bank
        MOV     R2, DATA0               ; +8: layers_offset (bytes)

        SHR     R2, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R2, R0                  ; R2 = word offset первого слоя

        ; Настраиваем CH0 (чтение par_x/par_y) и CH1 (запись scroll_x/scroll_y) в линейном 16-бит режиме
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        MOV     MODE_PAGE1, R3
        MOV     PITCH1, #0

        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXI1, #1
        MOV     DYI1, #0

cp_loop:
        CMP     R23, #0
        JMP.EQ  cp_done

        ; Читаем word 0 (flags) и слова 4..5 (par_x, par_y)
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2
        MOV     R4, DATA0               ; +0: flags
        TST     R4, #0x0001             ; активен ли слой?
        JMP.EQ  cp_next

        MOV     R0, R2
        ADD     R0, #4                  ; +8 байт = +4 слова (par_x)
        MOV     XI0, R0
        MOV     R5, DATA0               ; par_x (8.8 fixed-point)
        MOV     R6, DATA0               ; par_y (8.8 fixed-point)

        ; scroll_x = (cam_x * par_x) >> 8 -> (MHI << 8) | (MUL >> 8)
        MOV     R7, R14
        MUL     R7, R5
        MOV     R8, MHI
        LDI     R0, #256
        MUL     R8, R0
        SHR     R7, #8
        OR      R7, R8                  ; R7 = scroll_x

        ; scroll_y = (cam_y * par_y) >> 8 -> (MHI << 8) | (MUL >> 8)
        MOV     R9, R15
        MUL     R9, R6
        MOV     R8, MHI
        LDI     R0, #256
        MUL     R8, R0
        SHR     R9, #8
        OR      R9, R8                  ; R9 = scroll_y

        ; Записываем scroll_x (+6 слов) и scroll_y (+7 слов) в Layer
        MOV     R0, R2
        ADD     R0, #6
        MOV     XI1, R0
        MOV     YI1, #0
        MOV     DATA1, R7
        MOV     DATA1, R9

cp_next:
        ADD     R2, #16                 ; следующий Layer (+32 байта = +16 слов)
        SUB     R23, #1
        JMP     cp_loop

cp_done:
        JMP     epilogue_done
