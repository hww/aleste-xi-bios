; ============================================================================
; sh_layers.asm — Shader ID 4: Walker over LAYERS slice (first=R22, count=R23)
; ============================================================================
sh_layers:
        CALL    prologue_args

layers_loop:
        CMP     R23, #0
        JMP.EQ  layers_exit

        ; Перечитываем TableDesc[R21] на каждой итерации, чтобы не зависеть от регистров дочернего шейдера
        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: total count
        MOV     R3, DATA0               ; +6: src_bank (layers table bank)
        MOV     R2, DATA0               ; +8: src_offset (Layer[] byte offset)

        ; Word offset текущего слоя = (R2 >> 1) + (R22 << 4)
        SHR     R2, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R2, R0

        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2

        MOV     R4, DATA0               ; [shader:8 | flags:8]
        MOV     R5, DATA0               ; [map:8 | vp:8]
        MOV     R6, DATA0               ; [remap:8 | shift_tbl:8]
        MOV     R7, DATA0               ; [pal_base:8 | blend:8]
        MOV     ZERO, DATA0             ; skip par_x
        MOV     ZERO, DATA0             ; skip par_y
        MOV     R8, DATA0               ; scroll_x (i16)
        MOV     R9, DATA0               ; scroll_y (i16)

        TST     R4, #0x0001
        JMP.EQ  layers_next
        MOV     R16, R4
        SHR     R16, #8                 ; R16 = Layer.shader адрес (например 0x0030)
        CMP     R16, #0
        JMP.EQ  layers_next

        MOV     R20, R5
        AND     R20, #0x00FF

        CALL    setup_viewport_ch1
        MOV     R26, R2                 ; word-адрес структуры Layer (строго после setup_viewport_ch1!)
        MOV     R27, R3                 ; банк таблицы слоёв
        CALL    layer_trampoline

 ;;CLAUDE!       MOV     SHADOW, R18

        ; Восстанавливаем GpuArgs (R21, R22, R23, R31) из ROM 0x0FE0 после дочернего шейдера
        CALL    prologue_args

layers_next:
        ADD     R22, #1                 ; first++
        SUB     R23, #1                 ; count--
        ; Записываем обновлённые first и count обратно в ROM 0x0FE0 на случай нескольких слоёв
        LDI     R0, #0x0FE1
        MOV     ROMA, R0
        MOV     ROML, R22
        MOV     ROMH, R23
        JMP     layers_loop

layers_exit:
        JMP     epilogue_done

layer_trampoline:
        JMP     R16
