; ============================================================================
; sh_tilemap.asm — Shader ID 16: Full Tilemap Layer Renderer
; ============================================================================
sh_tilemap:
        MOV     R24, SHADOW             ; сохраняем адрес возврата в sh_layers
        MOV     R0, R5
        SHR     R0, #8
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R25, DATA0              ; +6: src_bank (map_bank)
        MOV     R19, DATA0              ; +8: src_offset (map byte offset)
        MOV     R30, DATA0              ; +10: dst_bank (tile pixel bank)
        MOV     ZERO, DATA0             ; +12: dst_offset
        MOV     R27, DATA0              ; +14: w (map_w in tiles)
        MOV     R28, DATA0              ; +16: h (map_h in tiles)
        MOV     ZERO, DATA0             ; +18: aux
        MOV     R26, DATA0              ; +20: param0 (log2_h:4 | log2_w:4)
        MOV     R29, DATA0              ; +22: param1 (tile_mask)

        SHR     R19, #1                 ; R19 = map word offset

        ; Decode tile_w = 1 << log2_w (bits 3..0 of R26) -> R18
        ; Decode tile_h = 1 << log2_h (bits 7..4 of R26) -> R20
        MOV     R1, R26
        MOV     R2, R1
        AND     R2, #0x000F             ; log2_w
        LDI     R18, #1
        CMP     R2, #0
        JMP.EQ  tm_tw_ok
tm_tw_loop:
        ADD     R18, R18
        SUB     R2, #1
        JMP.NE  tm_tw_loop
tm_tw_ok:
        SHR     R1, #4
        AND     R1, #0x000F             ; log2_h
        LDI     R20, #1
        CMP     R1, #0
        JMP.EQ  tm_th_ok
tm_th_loop:
        ADD     R20, R20
        SUB     R1, #1
        JMP.NE  tm_th_loop
tm_th_ok:
        ; Check if SHIFTS table is attached (low byte of R6 != 0xFF)
        MOV     R0, R6
        AND     R0, #0x00FF
        CMP     R0, #0x00FF
        JMP.EQ  tm_no_shifts

        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R22, DATA0              ; +6: src_bank (shifts_bank)
        MOV     R21, DATA0              ; +8: src_offset (shifts byte offset)
        SHR     R21, #1                 ; R21 = shifts word base
        JMP     tm_shifts_ok
tm_no_shifts:
        LDI     R22, #0xFFFF
tm_shifts_ok:
        MOV     R31, R24                ; R31 не трогается в цикле тайлов

        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R30
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, #0

        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        ; Проверяем бит 0 в R25 (args.flags) или бите приоритета слоя R4 (0x0010),
        ; а НЕ в R24 (где лежал адрес возврата SHADOW!)
        TST     R25, #1
        JMP.EQ  tm_pass0
        LDI     R24, #0x0004
        JMP     tm_start_y
tm_pass0:
        LDI     R24, #0x0000

tm_start_y:
        MOV     R0, R20
        SUB     R0, #1
        MOV     R6, R9
        AND     R6, R0
        MOV     R7, R12
        SUB     R7, R6

        MOV     R3, R9
        MOV     R1, R26
        SHR     R1, #4
        AND     R1, #0x000F
        CMP     R1, #0
        JMP.EQ  tm_row_loop
tm_sy_shift:
        SAR     R3, #1
        SUB     R1, #1
        JMP.NE  tm_sy_shift

tm_row_loop:
        LDI     R0, #0x8000
        TST     R7, R0             ; отрицательный Y (верхний край при скролле) не отбрасываем
        JMP.NE  tm_row_in_bounds
        CMP     R7, R13
        JMP.GT  tm_exit
tm_row_in_bounds:

        MOV     R14, R3
        TST     R4, #0x0008
        JMP.EQ  tm_no_wrap_y
        MOV     R15, R28
        SUB     R15, #1
        AND     R14, R15
        JMP     tm_y_ok
tm_no_wrap_y:
        CMP     R14, #0
        JMP.LT  tm_next_row
        CMP     R14, R28
        JMP.GE  tm_next_row
tm_y_ok:
        MOV     R15, R14
        MUL     R15, R27
        ADD     R15, R19

        MOV     R23, R8
        CMP     R22, #-1
        JMP.EQ  tm_calc_x0
        MOV     R0, R7
        SUB     R0, R12
        JMP.LT  tm_calc_x0
        ADD     R0, R21
        MOV     BANK, #4
        MOV     MODE_PAGE0, R22
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R0
        ADD     R23, DATA0

tm_calc_x0:
        MOV     R0, R18
        SUB     R0, #1
        MOV     R1, R23
        AND     R1, R0
        MOV     R17, R10
        SUB     R17, R1

        MOV     R16, R23
        MOV     R1, R26
        AND     R1, #0x000F
        CMP     R1, #0
        JMP.EQ  tm_col_loop
tm_sx_shift:
        SAR     R16, #1
        SUB     R1, #1
        JMP.NE  tm_sx_shift

tm_col_loop:
        LDI     R0, #0x8000
        TST     R17, R0
        JMP.NE  tm_col_in_bounds
        CMP     R17, R11
        JMP.GT  tm_next_row
tm_col_in_bounds:

        MOV     R6, R16
        TST     R4, #0x0004
        JMP.EQ  tm_no_wrap_x
        MOV     R1, R27
        SUB     R1, #1
        AND     R6, R1
        JMP     tm_x_ok
tm_no_wrap_x:
        CMP     R6, #0
        JMP.LT  tm_next_col
        CMP     R6, R27
        JMP.GE  tm_next_col
tm_x_ok:
        MOV     BANK, #4
        MOV     MODE_PAGE0, R25
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R1, R15
        ADD     R1, R6
        MOV     XI0, R1
        MOV     R1, DATA0

        MOV     R6, R1
        AND     R6, R29
        CMP     R6, #0
        JMP.EQ  tm_next_col

        MOV     R14, R1
        AND     R14, #0x0004
        CMP     R14, R24
        JMP.NE  tm_next_col

        MOV     BANK, #3
        TST     R1, #0x0008
        JMP.NE  tm_opaque
        TST     R4, #0x0002
        JMP.NE  tm_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     tm_pen_ok
tm_opaque:
        MOV     ALU_CTL1, #0x0000
tm_pen_ok:
        MOV     BANK, #1
        LDI     R14, #1
        TST     R1, #0x0001
        JMP.EQ  tm_stepx_ok
        LDI     R14, #-1
        ADD     R6, R18
        SUB     R6, #1
tm_stepx_ok:
        MOV     DXI2, R14
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     R2, R18
        TST     R1, #0x0002
        JMP.EQ  tm_stepy_ok
        MOV     R14, R20
        SUB     R14, #1
        MUL     R14, R18
        ADD     R6, R14
        LDI     R2, #0
        SUB     R2, R18
tm_stepy_ok:
        LDI     R14, #tm_pix_loop
        MOV     LOOP_TGT, R14
        MOV     R1, R20
        MOV     R14, R7

tm_tile_y:
        MOV     BANK, #0
        MOV     XI2, R6
        MOV     YI2, #0
        MOV     XI1, R17
        MOV     YI1, R14
        MOV     LOOP_CNT, R18

tm_pix_loop:
        MOV     R0, DATA2
        L MOV   DATA1, R0

        ADD     R6, R2
        ADD     R14, #1
        SUB     R1, #1
        JMP.NE  tm_tile_y

tm_next_col:
        ADD     R16, #1
        ADD     R17, R18
        JMP     tm_col_loop

tm_next_row:
        ADD     R3, #1
        ADD     R7, R20
        JMP     tm_row_loop

tm_exit:
        MOV     SHADOW, R31
        RET
