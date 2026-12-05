; ============================================================================
; sh_blend_lut.asm — Shader ID 3: Generate 64 KB 2D Blend LUT [fg][bg]
; TableDesc[R21].bank = target 64 KB bank
; GpuArgs.param (R24): 0 = 50% ramp blend, 1 = additive ramp clamp (0..15)
; ============================================================================
sh_blend_lut:
        CALL    prologue_args
        ; Read BLEND TableDesc[R21] at word 0x0010 + (R21 << 3)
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
        MOV     ZERO, DATA0             ; skip count
        MOV     ZERO, DATA0             ; skip offset (always 0x0000 for 64 KB LUT)
        MOV     R1, DATA0               ; [unused:8 | lut_bank:8]
        AND     R1, #0x00FF

        ; Configure CH2 (8 bpp write to lut_bank, linear mode, step +1 byte)
        MOV     BANK, #4
        LDI     R0, #0x0100
        OR      R0, R1
        MOV     MODE_PAGE2, R0
        MOV     PITCH2, #0

        MOV     BANK, #1
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     BANK, #3
        MOV     ALU_CTL2, #0x0000

        MOV     BANK, #0
        MOV     XI2, #0
        MOV     YI2, #0

        LDI     R2, #0                  ; fg = 0..255
blend_fg_loop:
        LDI     R3, #0                  ; bg = 0..255
blend_bg_loop:
        ; If fg == 0 (transparent), output = bg
        CMP     R2, #0
        JMP.NE  blend_non_zero
        MOV     R6, R3
        JMP     blend_write

blend_non_zero:
        ; Split into ramp base (high nibble) and shade (low nibble 0..15)
        MOV     R4, R2
        AND     R4, #0x000F             ; fg_shade
        MOV     R5, R3
        AND     R5, #0x000F             ; bg_shade
        MOV     R7, R2
        AND     R7, #0x00F0             ; fg_ramp

        TST     R24, #1
        JMP.NE  blend_add

        ; Mode 0: 50% average (fg_shade + bg_shade) >> 1
        ADD     R4, R5
        SHR     R4, #1
        OR      R4, R7
        MOV     R6, R4
        JMP     blend_write

blend_add:
        ; Mode 1: additive clamp min(15, fg_shade + bg_shade)
        ADD     R4, R5
        CMP     R4, #15
        JMP.LE  blend_add_ok
        LDI     R4, #15
blend_add_ok:
        OR      R4, R7
        MOV     R6, R4

blend_write:
        MOV     DATA2, R6
        ADD     R3, #1
        CMP     R3, #256
        JMP.NE  blend_bg_loop

        ADD     R2, #1
        CMP     R2, #256
        JMP.NE  blend_fg_loop
        JMP     epilogue_done
        JMP     epilogue_done
