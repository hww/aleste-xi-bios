; ============================================================================
; sh_bitmap.asm — Shader ID 17: Flat Bitmap / Texture Layer Renderer
; Inputs from sh_layers:
;   R4 = [shader:8 | layer_flags:8], R5 = [bmp_tbl:8 | vp:8], R8 = scroll_x, R9 = scroll_y
;   R10..R13 = Viewport clip bounds
; ============================================================================
sh_bitmap:
        CALL    prologue_args
        ; Extract bitmap directory index (high byte of R5) -> R0
        MOV     R0, R5
        SHR     R0, #8

        ; Read BITMAP TableDesc at word 0x0010 + (R0 << 3)
        MOV     BANK, #4
        MOV     MODE_PAGE0, R31
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, #0x0010
        MOV     XI0, R0

        MOV     ZERO, DATA0             ; skip kind, flags
        MOV     ZERO, DATA0             ; skip count
        MOV     R19, DATA0              ; bitmap byte offset
        MOV     R25, DATA0              ; [data_bank:8 | bank:8]
        AND     R25, #0x00FF            ; R25 = bitmap bank
        MOV     ZERO, DATA0             ; skip aux, k0
        MOV     R27, DATA0              ; bmp_w (power of two for wrapping)
        MOV     R28, DATA0              ; bmp_h (power of two for wrapping)

        ; Compute Viewport width & height
        MOV     R20, R11
        SUB     R20, R10
        ADD     R20, #1                 ; vp_width
        JMP.LE  bmp_exit

        MOV     R21, R13
        SUB     R21, R12
        ADD     R21, #1                 ; vp_height
        JMP.LE  bmp_exit

        ; Configure CH1 PEN: opaque or colorkey (KEY1 = 0)
        MOV     BANK, #3
        TST     R4, #0x0002             ; Layer.flags bit 1 = Opaque
        JMP.NE  bmp_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800       ; write if A != 0
        JMP     bmp_pen_ok
bmp_opaque:
        MOV     ALU_CTL1, #0x0000       ; unconditional write
bmp_pen_ok:
        ; Configure CH2 (Bitmap source): 8 bpp (0x0100 | bank), PITCH2 = bmp_w
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R25
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, R27

        ; Configure CH1 & CH2 STEP (+1 pixel X)
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        ; Prepare wrap masks (bmp_w - 1, bmp_h - 1)
        MOV     R29, R27
        SUB     R29, #1                 ; mask_x
        MOV     R30, R28
        SUB     R30, #1                 ; mask_y

        LDI     R0, #bmp_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R6, R9                  ; src_y = scroll_y
        MOV     R7, R12                 ; dst_y = min_y

bmp_row_loop:
        MOV     R1, R6
        TST     R4, #0x0008             ; WrapY (bit 3)
        JMP.EQ  bmp_no_wrap_y
        AND     R1, R30
        JMP     bmp_y_ok
bmp_no_wrap_y:
        CMP     R1, #0
        JMP.LT  bmp_next_row
        CMP     R1, R28
        JMP.GE  bmp_next_row
bmp_y_ok:
        ; Base byte offset for row: R19 + (R1 * bmp_w)
        MOV     R2, R1
        MUL     R2, R27
        ADD     R2, R19

        MOV     R3, R8                  ; src_x = scroll_x
        TST     R4, #0x0004             ; WrapX (bit 2)
        JMP.EQ  bmp_set_pos
        AND     R3, R29

bmp_set_pos:
        ADD     R2, R3                  ; start pixel offset in bitmap page
        MOV     BANK, #0
        MOV     XI2, R2
        MOV     YI2, #0
        MOV     XI1, R10
        MOV     YI1, R7
        MOV     LOOP_CNT, R20

bmp_pix_loop:
        MOV     R0, DATA2
        L MOV   DATA1, R0

bmp_next_row:
        ADD     R6, #1
        ADD     R7, #1
        SUB     R21, #1
        JMP.NE  bmp_row_loop

bmp_exit:
        JMP     epilogue_done

        RET
