; ============================================================================
; sh_layers.asm — Shader ID 4: Walker over LAYERS slice (first=R22, count=R23)
; ============================================================================
sh_layers:
        CALL    prologue_args
        ; Read LAYERS TableDesc[R21] at word 0x0010 + (R21 << 3)
        MOV     BANK, #4
        MOV     MODE_PAGE0, R31
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R0, R21
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, #0x0010
        MOV     XI0, R0

        MOV     ZERO, DATA0             ; skip kind, flags
        MOV     ZERO, DATA0             ; skip total count
        MOV     R2, DATA0               ; Layer[] byte offset
        MOV     R3, DATA0               ; [unused:8 | bank:8]
        AND     R3, #0x00FF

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

        ; Read Layer header (first 8 words = 16 bytes; kparam[16] stays in RAM at R2+8)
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

        ; Check Active (bit 0) and shader != 0
        TST     R4, #0x0001
        JMP.EQ  layers_next
        MOV     R16, R4
        SHR     R16, #8                 ; R16 = Layer.shader ID (16..31)
        CMP     R16, #0
        JMP.EQ  layers_next

        ; Setup Viewport (vp = low byte of R5) -> R20
        MOV     R20, R5
        AND     R20, #0x00FF

        ; Save walker state (R2=ptr, R3=bank, R23=count) before nested calls
        MOV     R18, SHADOW
        MOV     R26, R2
        MOV     R27, R3
        MOV     R28, R23

        CALL    setup_viewport_ch1

        ; Call Layer.shader via vec_table[R16]
        ; Passes: R4=flags|shader, R5=map|vp, R6=remap|shift, R7=pal|blend, R8=scroll_x, R9=scroll_y
        AND     R16, #0x001F
        CALL    layer_trampoline

        ; Restore walker state
        MOV     R23, R28
        MOV     R3, R27
        MOV     R2, R26
        MOV     SHADOW, R18

layers_next:
        ADD     R2, #16                 ; advance 32 bytes (16 words) to next Layer
        SUB     R23, #1
        JMP     layers_loop

layers_exit:
        RET

layer_trampoline:
        JMP     epilogue_done

        JMP     R16
