; ============================================================================
; sh_text.asm — Shader ID 6: Render TEXT table (R21) into Viewport (R20)
; ============================================================================
sh_text:
        CALL    prologue_args
        MOV     R18, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R18

        ; Сохраняем координаты X и Y из R24 (param = [Y:8 | X:8]) в свободные R18 и R16
        MOV     R18, R24
        AND     R18, #0x00FF            ; R18 = start_x
        ADD     R18, R10                ; + viewport.min_x
        MOV     R16, R24
        SHR     R16, #8                 ; R16 = start_y
        ADD     R16, R12                ; + viewport.min_y

        ; Read TEXT TableDesc[R21]
        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     R1, DATA0               ; +2: flags (b0 = transparent bg)
        MOV     ZERO, DATA0             ; +4: count
        MOV     R3, DATA0               ; +6: src_bank (text buffer bank)
        MOV     R2, DATA0               ; +8: src_offset (text buffer byte offset)
        MOV     ZERO, DATA0             ; +10: dst_bank
        MOV     ZERO, DATA0             ; +12: dst_offset
        MOV     R5, DATA0               ; +14: w (cols)
        MOV     R6, DATA0               ; +16: h (rows)
        MOV     R4, DATA0               ; +18: aux (FONT directory index)
        MOV     R7, DATA0               ; +20: param0 (pal_base)

        ; Read FONT TableDesc[R4]
        MOV     R0, R4
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R9, DATA0               ; +6: src_bank (font bank)
        MOV     R8, DATA0               ; +8: src_offset (font byte offset)
        MOV     ZERO, DATA0             ; +10: dst_bank
        MOV     ZERO, DATA0             ; +12: dst_offset
        MOV     R26, DATA0              ; +14: w (glyph_w = 8)
        MOV     R27, DATA0              ; +16: h (glyph_h = 8)
        MOV     ZERO, DATA0             ; +18: aux
        MOV     R28, DATA0              ; +20: param0 (first_char)

        ; Setup CH0 to read Character[] (16 bpp)
        SHR     R2, #1
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2

        ; Setup CH2 for 1 bpp FONT reading (FMT = 4 -> 0x0400)
        MOV     BANK, #4
        LDI     R0, #0x0400
        OR      R0, R9
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, #0
        MOV     BANK, #1
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        ; Setup CH1 STEP (+1 pixel X) and PEN (direct pixel write)
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     BANK, #3
        MOV     ALU_CTL1, #0x0000

        MOV     R29, R16                ; screen_y = start_y
text_row_loop:
        MOV     R30, R18                ; screen_x = start_x
        MOV     R19, R5                 ; col_counter = cols

text_col_loop:
        MOV     R0, DATA0               ; read 16-bit Character: [fg:4 | bg:4 | ch:8]
        MOV     R2, R0
        AND     R2, #0x00FF             ; R2 = ch
        SUB     R2, R28                 ; glyph_index = ch - first_char

        MOV     R3, R0
        SHR     R3, #8
        AND     R3, #0x000F             ; R3 = bg (4-bit)
        SHR     R0, #12                 ; R0 = fg (4-bit)
        ADD     R0, R7                  ; fg_color = pal_base + fg
        ADD     R3, R7                  ; bg_color = pal_base + bg

        MOV     R4, R2
        MUL     R4, R27                 ; glyph_index * glyph_h (bytes)
        ADD     R4, R8                  ; + font_byte_offset
        ADD     R4, R4
        ADD     R4, R4
        ADD     R4, R4                  ; *8 -> bit index in 1bpp page

        MOV     R24, R27
        MOV     R25, R29
glyph_y_loop:
        MOV     BANK, #0
        MOV     XI2, R4
        MOV     YI2, #0
        MOV     XI1, R30
        MOV     YI1, R25

        LDI     R22, #8
glyph_x_loop:
        MOV     R23, DATA2
        TST     R23, #1
        JMP.NE  draw_fg

        TST     R1, #1
        JMP.NE  skip_glyph_px

draw_bg:
        MOV     DATA1, R3
        JMP     next_glyph_px
draw_fg:
        MOV     DATA1, R0
        JMP     next_glyph_px
skip_glyph_px:
        MOV     ZERO, DATA1             ; сдвигаем XI1 на +1 без записи в память!
next_glyph_px:
        SUB     R22, #1
        JMP.NE  glyph_x_loop

        ADD     R4, #8
        ADD     R25, #1
        SUB     R24, #1
        JMP.NE  glyph_y_loop

        ADD     R30, R26
        SUB     R19, #1
        JMP.NE  text_col_loop

        ADD     R29, R27
        SUB     R6, #1
        JMP.NE  text_row_loop
        JMP     epilogue_done
