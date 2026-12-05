; ============================================================================
; sh_floor.asm — Shader ID 18: Mode 7 Affine / Perspective Floor Layer
; Leverages Channels v2.1 16.16 hardware fractional stepping on CH2!
; Inputs from sh_layers:
;   R4 = [shader:8 | layer_flags:8], R5 = [tex_tbl:8 | vp:8], R8 = scroll_x (du_dy), R9 = scroll_y (dv_dy)
;   R10..R13 = Viewport clip bounds, R26 = Layer word base, R27 = Layer bank
; ============================================================================
sh_floor:
        CALL    prologue_args
        ; Read kparam[0..15] (words R26+8 .. R26+15) from Layer structure
        MOV     BANK, #4
        MOV     MODE_PAGE0, R27
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R0, R26
        ADD     R0, #8
        MOV     XI0, R0

        MOV     R16, DATA0              ; u0_frac
        MOV     R17, DATA0              ; u0_int
        MOV     R18, DATA0              ; v0_frac
        MOV     R19, DATA0              ; v0_int
        MOV     R20, DATA0              ; du_dx_frac
        MOV     R21, DATA0              ; du_dx_int
        MOV     R22, DATA0              ; dv_dx_frac
        MOV     R23, DATA0              ; dv_dx_int

        ; Read texture BITMAP TableDesc (high byte of R5) -> R0
        MOV     R0, R5
        SHR     R0, #8
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, #0x0010
        MOV     MODE_PAGE0, R31
        MOV     XI0, R0

        MOV     ZERO, DATA0             ; skip kind, flags
        MOV     ZERO, DATA0             ; skip count
        MOV     ZERO, DATA0             ; offset (assumed 0-aligned texture page)
        MOV     R24, DATA0              ; [data_bank:8 | bank:8]
        AND     R24, #0x00FF            ; R24 = texture bank
        MOV     ZERO, DATA0             ; skip aux, k0
        MOV     R25, DATA0              ; tex_w (PITCH2)

        ; Compute Viewport width & height
        MOV     R6, R11
        SUB     R6, R10
        ADD     R6, #1                  ; width
        JMP.LE  floor_exit

        MOV     R7, R13
        SUB     R7, R12
        ADD     R7, #1                  ; height
        JMP.LE  floor_exit

        ; Configure CH2 (Texture): 8 bpp (0x0100 | R24), PITCH2 = tex_w
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R24
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, R25

        ; Configure CH1 PEN: opaque or colorkey
        MOV     BANK, #3
        TST     R4, #0x0002             ; Opaque
        JMP.NE  floor_opaque
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800
        JMP     floor_pen_ok
floor_opaque:
        MOV     ALU_CTL1, #0x0000
floor_pen_ok:
        ; Check HalfRes (bit 6 of R4 = 0x0040): step X by 2 if enabled
        LDI     R28, #1                 ; CH1 DXI1 = 1
        TST     R4, #0x0040
        JMP.EQ  floor_step_ok
        LDI     R28, #2                 ; HalfRes: step X by 2
        SHR     R6, #1                  ; half iterations per scanline
        ADD     R20, R20                ; double du_dx (32-bit add)
        ADC     R21, R21
        ADD     R22, R22                ; double dv_dx (32-bit add)
        ADC     R23, R23

floor_step_ok:
        ; Program CH1 & CH2 hardware 16.16 step registers (Bank 1: STEP)
        MOV     BANK, #1
        MOV     DXI1, R28
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0

        MOV     DXF2, R20
        MOV     DXI2, R21
        MOV     DYF2, R22
        MOV     DYI2, R23

        LDI     R0, #floor_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R29, R12                ; screen Y = min_y

floor_row_loop:
        ; Load start 16.16 texture coords (u0, v0) into CH2 POS (Bank 0)
        MOV     BANK, #0
        MOV     XF2, R16
        MOV     XI2, R17
        MOV     YF2, R18
        MOV     YI2, R19

        MOV     XI1, R10
        MOV     YI1, R29
        MOV     LOOP_CNT, R6

floor_pix_loop:
        MOV     R0, DATA2               ; CH2 steps 16.16 (u, v) in hardware!
        L MOV   DATA1, R0               ; CH1 writes pixel & steps X!

        ; Advance (u0, v0) to next scanline using scroll_x (du_dy=R8) and scroll_y (dv_dy=R9)
        ADD     R17, R8
        ADD     R19, R9
        ADD     R29, #1
        SUB     R7, #1
        JMP.NE  floor_row_loop

floor_exit:
        JMP     epilogue_done

        RET
