; ============================================================================
; sh_layers.asm — Shader ID 4: Walker over LAYERS slice (first=R22, count=R23)
; ============================================================================
sh_layers:
        CALL    prologue_args
        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: total count
        MOV     R3, DATA0               ; +6: src_bank (layers table bank)
        MOV     R2, DATA0               ; +8: src_offset (Layer[] byte offset)

        ; Start word offset = (R2 >> 1) + (R22 << 4)  [32 bytes = 16 words per Layer]
        SHR     R2, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R2, R0                  ; R2 = current Layer word offset

layers_loop:
        CMP     R23, #0
        JMP.EQ  layers_exit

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
        SHR     R16, #8                 ; R16 = Layer.shader ID (16..31)
        CMP     R16, #0
        JMP.EQ  layers_next

        MOV     R20, R5
        AND     R20, #0x00FF

        MOV     R18, SHADOW
        MOV     R26, R2
        MOV     R27, R3
        MOV     R28, R23

        CALL    setup_viewport_ch1

        AND     R16, #0x001F
        CALL    layer_trampoline

        MOV     R23, R28
        MOV     R3, R27
        MOV     R2, R26
        MOV     SHADOW, R18

layers_next:
        ADD     R2, #16                 ; advance 32 bytes (16 words) to next Layer
        SUB     R23, #1
        JMP     layers_loop

layers_exit:
        JMP     epilogue_done

layer_trampoline:
        JMP     R16
