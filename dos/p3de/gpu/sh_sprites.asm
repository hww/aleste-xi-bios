; ============================================================================
; sh_sprites.asm — Shader ID 5: Render SPRITES slice (first=R22, count=R23)
; ============================================================================
sh_sprites:
        CALL    prologue_args
        MOV     R18, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R18

        ; Read SPRITES TableDesc[R21]
        MOV     R0, R21
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     R1, DATA0               ; +4: total sprite count
        MOV     R3, DATA0               ; +6: src_bank (sprite table bank)
        MOV     R2, DATA0               ; +8: src_offset (sprite array byte offset)
        MOV     R5, DATA0               ; +10: dst_bank (pixel data bank)
        MOV     ZERO, DATA0             ; +12: dst_offset
        MOV     ZERO, DATA0             ; +14: w
        MOV     ZERO, DATA0             ; +16: h
        MOV     R4, DATA0               ; +18: aux (FRAMES directory index)

        ; Read FRAMES TableDesc[R4]
        MOV     R0, R4
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R7, DATA0               ; +6: src_bank (frames bank)
        MOV     R6, DATA0               ; +8: src_offset (frames byte offset)
        SHR     R6, #1                  ; R6 = frames word base

        ; Compute start word of Sprite[first]: (R2 >> 1) + (R22 << 2)
        SHR     R2, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R2, R0                  ; R2 = current Sprite word offset

        ; Configure CH1 PEN: colorkey transparency (KEY1 = 0, write if A != K)
        MOV     BANK, #3
        MOV     KEY1, #0
        LDI     ALU_CTL1, #0x0800

        ; Configure CH2 SURF: 8 bpp (FMT=1 -> 0x0100), PAGE = dst_bank (R5)
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R5
        MOV     MODE_PAGE2, R0

spr_loop:
        CMP     R23, #0
        JMP.EQ  spr_exit

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     MODE_PAGE0, R3
        MOV     XI0, R2
        MOV     R8, DATA0               ; sprite.x (i16)
        MOV     R9, DATA0               ; sprite.y (i16)
        MOV     R19, DATA0              ; sprite.frame (u16)
        MOV     R24, DATA0              ; [arg:8 | shader_flips:8]
        ADD     R2, #4                  ; advance to next Sprite

        TST     R24, #0x003F
        JMP.EQ  spr_next
        CMP     R19, #0
        JMP.EQ  spr_next

        ; Read FrameDesc[R19] at R7 : (R6 + (R19 << 2))
        MOV     R0, R19
        ADD     R0, R0
        ADD     R0, R0
        ADD     R0, R6
        MOV     MODE_PAGE0, R7
        MOV     XI0, R0
        MOV     R25, DATA0              ; frame.offset (bytes)
        MOV     R26, DATA0              ; frame.stride (bytes)
        MOV     R27, DATA0              ; [h:8 | w:8]
        MOV     R28, DATA0              ; [ay:8 | ax:8]

        MOV     R29, R27
        SHR     R29, #8                 ; R29 = h
        AND     R27, #0x00FF            ; R27 = w
        MOV     R30, R28
        SHR     R30, #8                 ; R30 = ay
        AND     R28, #0x00FF            ; R28 = ax

        TST     R24, #0x0040
        JMP.EQ  no_flip_x
        MOV     R0, R27
        SUB     R0, #1
        SUB     R0, R28
        MOV     R28, R0
no_flip_x:
        TST     R24, #0x0080
        JMP.EQ  no_flip_y
        MOV     R0, R29
        SUB     R0, #1
        SUB     R0, R30
        MOV     R30, R0
no_flip_y:
        SUB     R8, R14
        SUB     R8, R28                 ; R8 = screen X
        SUB     R9, R15
        SUB     R9, R30                 ; R9 = screen Y

        CMP     R8, R11
        JMP.GT  spr_next
        CMP     R9, R13
        JMP.GT  spr_next
        MOV     R0, R8
        ADD     R0, R27
        CMP     R0, R10
        JMP.LE  spr_next
        MOV     R0, R9
        ADD     R0, R29
        CMP     R0, R12
        JMP.LE  spr_next

        MOV     BANK, #4
        MOV     PITCH2, R26
        MOV     BANK, #1
        LDI     R0, #1
        TST     R24, #0x0040
        JMP.EQ  step_x_ok
        LDI     R0, #-1
        ADD     R25, R27
        SUB     R25, #1
step_x_ok:
        MOV     DXI2, R0
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     DXI1, #1
        MOV     DYI1, #0

        LDI     R0, #spr_pix_loop
        MOV     LOOP_TGT, R0
        MOV     R19, #0

spr_row_loop:
        MOV     BANK, #0
        MOV     XI2, R25
        MOV     YI2, R19
        MOV     XI1, R8
        MOV     YI1, R9
        MOV     LOOP_CNT, R27

spr_pix_loop:
        MOV     R0, DATA2
        L MOV   DATA1, R0

        ADD     R19, #1
        ADD     R9, #1
        SUB     R29, #1
        JMP.NE  spr_row_loop

spr_next:
        SUB     R23, #1
        JMP     spr_loop

spr_exit:
        JMP     epilogue_done
