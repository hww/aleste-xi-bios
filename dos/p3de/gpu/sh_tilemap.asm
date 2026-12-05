; ============================================================================
; sh_tilemap.asm — Shader ID 16: Full Tilemap Layer Renderer
; Features:
;   - Dynamic tile dimensions from k0 (8x8, 16x16, 32x32)
;   - Zero-math tile address: off = w & mask (skip if 0)
;   - FLIP_X (bit 0) and FLIP_Y (bit 1)
;   - Priority pass filter (PRIO bit 2 vs GpuArgs.param)
;   - Per-tile and per-layer OPAQUE fast path
;   - Per-scanline horizontal scroll via SHIFTS table (Layer.shift_tbl)
; ============================================================================
sh_tilemap:
        CALL    prologue_args
        ; Extract map directory index (high byte of R5) -> R0
        MOV     R0, R5
        SHR     R0, #8

        ; Read TILEMAP TableDesc at word 0x0010 + (R0 << 3)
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
        MOV     R19, DATA0              ; map byte offset
        MOV     R25, DATA0              ; [data_bank:8 | map_bank:8]
        MOV     R26, DATA0              ; [k0 (log2_h:4 | log2_w:4) | aux:8]
        MOV     R27, DATA0              ; map_w (tiles)
        MOV     R28, DATA0              ; map_h (tiles)
        MOV     R29, DATA0              ; tile_mask

        ; Unpack banks and word offset
        MOV     R30, R25
        SHR     R30, #8                 ; R30 = data_bank (tile pixel bank)
        AND     R25, #0x00FF            ; R25 = map_bank
        SHR     R19, #1                 ; R19 = map word offset

        ; Decode tile_w = 1 << log2_w (bits 11..8 of R26) -> R18
        ; Decode tile_h = 1 << log2_h (bits 15..12 of R26) -> R20
        MOV     R1, R26
        SHR     R1, #8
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

        ; Read SHIFTS TableDesc at word 0x0010 + (R0 << 3)
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, #0x0010
        MOV     XI0, R0
        MOV     ZERO, DATA0             ; skip kind, flags
        MOV     ZERO, DATA0             ; skip count
        MOV     R21, DATA0              ; shifts byte offset
        MOV     R22, DATA0              ; [unused:8 | shifts_bank:8]
        AND     R22, #0x00FF
        SHR     R21, #1                 ; R21 = shifts word base
        JMP     tm_shifts_ok
tm_no_shifts:
        LDI     R22, #0xFFFF            ; marker: no shifts table
tm_shifts_ok:

        ; Configure CH2 (Tile Pixels): 8 bpp (0x0100 | data_bank), PITCH2 = tile_w
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R30
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, R18

        ; Configure CH1 STEP (+1 pixel X)
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        ; Prepare pass filter mask in R24: 0x0000 for pass 0, 0x0004 (PRIO) for pass 1
        TST     R24, #1
        JMP.EQ  tm_pass0
        LDI     R24, #0x0004
        JMP     tm_start_y
tm_pass0:
        LDI     R24, #0x0000

tm_start_y:
        ; Compute initial tile_row and fine_y from scroll_y (R9) and tile_h (R20)
        MOV     R0, R20
        SUB     R0, #1                  ; mask_th = tile_h - 1
        MOV     R6, R9
        AND     R6, R0                  ; fine_y = scroll_y & (tile_h - 1)
        MOV     R7, R12
        SUB     R7, R6                  ; initial screen Y = min_y - fine_y

        ; tile_row0 = scroll_y / tile_h (via right shifts using log2_h)
        MOV     R3, R9
        MOV     R1, R26
        SHR     R1, #12
        AND     R1, #0x000F
        CMP     R1, #0
        JMP.EQ  tm_row_loop
tm_sy_shift:
        SAR     R3, #1
        SUB     R1, #1
        JMP.NE  tm_sy_shift

tm_row_loop:
        CMP     R7, R13                 ; screen_y > max_y ?
        JMP.GT  tm_exit

        ; Wrap Y if WrapY (bit 3 of R4) is set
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
        ; Map row word base = R19 + (R14 * map_w)
        MOV     R15, R14
        MUL     R15, R27
        ADD     R15, R19

        ; Compute effective scroll_x = R8 + shift_tbl[screen_y - min_y] (if SHIFTS active)
        MOV     R23, R8
        MOV     R23, R8
        CMP     R22, #-1
        JMP.EQ  tm_calc_x0
        MOV     R0, R7
        SUB     R0, R12                 ; row index in viewport
        JMP.LT  tm_calc_x0
        ADD     R0, R21
        MOV     BANK, #4
        MOV     MODE_PAGE0, R22
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R0
        ADD     R23, DATA0              ; add per-scanline shift!

tm_calc_x0:
        ; tile_col0 = eff_scroll_x / tile_w, fine_x = eff_scroll_x & (tile_w - 1)
        MOV     R0, R18
        SUB     R0, #1
        MOV     R1, R23
        AND     R1, R0                  ; fine_x
        MOV     R17, R10
        SUB     R17, R1                 ; current screen X = min_x - fine_x

        MOV     R16, R23
        MOV     R1, R26
        SHR     R1, #8
        AND     R1, #0x000F
        CMP     R1, #0
        JMP.EQ  tm_col_loop
tm_sx_shift:
        SAR     R16, #1
        SUB     R1, #1
        JMP.NE  tm_sx_shift

tm_col_loop:
        CMP     R17, R11                ; screen_x > max_x ?
        JMP.GT  tm_next_row

        ; Wrap X if WrapX (bit 2 of R4) is set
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
        ; Read 16-bit tile word from map_bank : (R15 + R6)
        MOV     BANK, #4
        MOV     MODE_PAGE0, R25
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R1, R15
        ADD     R1, R6
        MOV     XI0, R1
        MOV     R1, DATA0               ; w = map[row][col]

        ; Hot path: pixel offset = w & mask; skip if 0 (empty tile)
        MOV     R6, R1
        AND     R6, R29
        CMP     R6, #0
        JMP.EQ  tm_next_col

        ; Priority filter: check (w & 0x0004) == R24
        MOV     R14, R1
        AND     R14, #0x0004
        CMP     R14, R24
        JMP.NE  tm_next_col

        ; Configure CH1 PEN: OPAQUE if bit 3 of w (0x0008) or bit 1 of Layer.flags (0x0002)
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
        ; Configure CH2 STEP for FLIP_X (bit 0 of w)
        MOV     BANK, #1
        LDI     R14, #1
        TST     R1, #0x0001
        JMP.EQ  tm_stepx_ok
        LDI     R14, #-1
        ADD     R6, R18
        SUB     R6, #1                  ; start at right edge of tile
tm_stepx_ok:
        MOV     DXI2, R14
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        ; Handle FLIP_Y (bit 1 of w): row step = +tile_w or -tile_w
        MOV     R2, R18                 ; row_stride = +tile_w
        TST     R1, #0x0002
        JMP.EQ  tm_stepy_ok
        ; Start at last row of tile: R6 += (tile_h - 1) * tile_w, row_stride = -tile_w
        MOV     R14, R20
        SUB     R14, #1
        MUL     R14, R18
        ADD     R6, R14
        LDI     R2, #0
        SUB     R2, R18                 ; row_stride = -tile_w
tm_stepy_ok:
        ; Draw tile_w x tile_h block
        LDI     R14, #tm_pix_loop
        MOV     LOOP_TGT, R14
        MOV     R1, R20                 ; rows = tile_h
        MOV     R14, R7                 ; dst_y = screen_y

tm_tile_y:
        MOV     BANK, #0
        MOV     XI2, R6
        MOV     YI2, #0
        MOV     XI1, R17
        MOV     YI1, R14
        MOV     LOOP_CNT, R18           ; width = tile_w

tm_pix_loop:
        MOV     R0, DATA2
        L MOV   DATA1, R0

        ADD     R6, R2                  ; advance source row (+tile_w or -tile_w)
        ADD     R14, #1                 ; next screen Y
        SUB     R1, #1
        JMP.NE  tm_tile_y

tm_next_col:
        ADD     R16, #1                 ; map_col++
        ADD     R17, R18                ; screen_x += tile_w
        JMP     tm_col_loop

tm_next_row:
        ADD     R3, #1                  ; map_row++
        ADD     R7, R20                 ; screen_y += tile_h
        JMP     tm_row_loop

tm_exit:
        JMP     epilogue_done
        RET
