; ============================================================================
; sh_text.asm — Shader ID 6: Render TEXT table (R21) into Viewport (R20)
; Uses CH0 for Character[] (16bpp), CH2 for 1bpp FONT (FMT=4), CH1 for FB
; ============================================================================
sh_text:
        CALL    prologue_args
        MOV     R18, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R18

        ; Read TEXT TableDesc at 0x0020 + (R21 << 4) -> word 0x0010 + (R21 << 3)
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

        MOV     R1, DATA0               ; [flags:8 | kind:8]
        SHR     R1, #8                  ; R1 = TEXT flags (b0 = transparent bg)
        MOV     ZERO, DATA0             ; skip count
        MOV     R2, DATA0               ; text buffer byte offset
        MOV     R3, DATA0               ; [data_bank:8 | bank:8]
        AND     R3, #0x00FF             ; R3 = text buffer bank
        MOV     R4, DATA0               ; [k0:8 | aux:8]
        AND     R4, #0x00FF             ; R4 = FONT directory index
        MOV     R5, DATA0               ; cols (w)
        MOV     R6, DATA0               ; rows (h)
        MOV     R7, DATA0               ; pal_base (p)

        ; Read FONT TableDesc at word 0x0010 + (R4 << 3)
        MOV     R0, R4
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, #0x0010
        MOV     XI0, R0

        MOV     ZERO, DATA0             ; skip kind, flags
        MOV     ZERO, DATA0             ; skip count
        MOV     R8, DATA0               ; font byte offset
        MOV     R9, DATA0               ; [data_bank:8 | bank:8]
        AND     R9, #0x00FF             ; R9 = font bank
        MOV     ZERO, DATA0             ; skip aux, k0
        MOV     R26, DATA0              ; glyph_w (assumed 8)
        MOV     R27, DATA0              ; glyph_h (e.g. 8)
        MOV     R28, DATA0              ; first_char (p)

        ; Setup CH0 to read Character[] (16 bpp)
        SHR     R2, #1                  ; byte offset -> word offset
        MOV     MODE_PAGE0, R3
        MOV     XI0, R2

        ; Setup CH2 for 1 bpp FONT reading (FMT = 4 -> bits [10:8] = 0x0400)
        MOV     BANK, #4
        LDI     R0, #0x0400
        OR      R0, R9                  ; FMT=4 (1bpp), PAGE=R9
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
        MOV     ALU_CTL1, #0x0000       ; PASS A, always write

        MOV     R29, R12                ; screen_y = viewport.min_y
text_row_loop:
        MOV     R30, R10                ; screen_x = viewport.min_x
        MOV     R19, R5                 ; col_counter = cols

text_col_loop:
        MOV     R0, DATA0               ; read 16-bit Character: [fg:4 | bg:4 | ch:8]
        MOV     R2, R0
        AND     R2, #0x00FF             ; R2 = ch
        SUB     R2, R28                 ; glyph_index = ch - first_char

        ; Extract fg and bg colors + pal_base
        MOV     R3, R0
        SHR     R3, #8
        AND     R3, #0x000F             ; R3 = bg (4-bit)
        SHR     R0, #12                 ; R0 = fg (4-bit)
        ADD     R0, R7                  ; fg_color = pal_base + fg
        ADD     R3, R7                  ; bg_color = pal_base + bg

        ; Glyph bit offset = (font_byte_offset << 3) + (glyph_index * glyph_h * 8)
        MOV     R4, R2
        MUL     R4, R27                 ; glyph_index * glyph_h (bytes)
        ADD     R4, R8                  ; + font_byte_offset
        ADD     R4, R4                  ; *2
        ADD     R4, R4                  ; *4
        ADD     R4, R4                  ; *8 -> bit index in 1bpp page

        ; Draw glyph_h rows of 8 pixels
        MOV     R24, R27                ; glyph row counter
        MOV     R25, R29                ; cur_y = screen_y
glyph_y_loop:
        MOV     BANK, #0
        MOV     XI2, R4                 ; bit index in font
        MOV     YI2, #0
        MOV     XI1, R30                ; screen X
        MOV     YI1, R25                ; screen Y

        LDI     R22, #8                 ; 8 pixels per glyph row
glyph_x_loop:
        MOV     R23, DATA2              ; hardware unpacks 1 bit -> 0 or 1!
        TST     R23, #1
        JMP.NE  draw_fg

        ; Background bit (0): skip if transparent_bg (R1 bit 0) && bg == 0
        TST     R1, #1
        JMP.EQ  draw_bg
        MOV     R23, R0
        SHR     R23, #8                 ; check raw bg nibble
        JMP     skip_glyph_px

draw_bg:
        MOV     DATA1, R3
        JMP     next_glyph_px
draw_fg:
        MOV     DATA1, R0
next_glyph_px:
skip_glyph_px:
        SUB     R22, #1
        JMP.NE  glyph_x_loop

        ADD     R4, #8                  ; next 8 bits in font
        ADD     R25, #1                 ; cur_y++
        SUB     R24, #1
        JMP.NE  glyph_y_loop

        ADD     R30, R26                ; screen_x += glyph_w
        SUB     R19, #1
        JMP.NE  text_col_loop

        ADD     R29, R27                ; screen_y += glyph_h
        SUB     R6, #1
        JMP.NE  text_row_loop
        JMP     epilogue_done
        JMP     epilogue_done
