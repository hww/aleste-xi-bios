; ============================================================================
; sh_copy.asm — Shader ID 2: Unrolled (8x) 16-bit Block Memory Copy (CH0 -> CH2)
; ============================================================================
sh_copy:
        CALL    prologue_args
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
        MOV     R1, DATA0               ; count (16-bit words)
        MOV     R2, DATA0               ; src byte offset
        MOV     R3, DATA0               ; [dst_bank:8 | src_bank:8]
        MOV     ZERO, DATA0             ; skip aux, k0
        MOV     ZERO, DATA0             ; skip w
        MOV     ZERO, DATA0             ; skip h
        MOV     R4, DATA0               ; dst byte offset (p)

        CMP     R1, #0
        JMP.EQ  copy_exit

        MOV     R5, R3
        SHR     R5, #8                  ; dst_bank
        AND     R3, #0x00FF             ; src_bank

        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        MOV     MODE_PAGE2, R5
        MOV     PITCH2, #0

        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     BANK, #3
        MOV     ALU_CTL2, #0x0000

        SHR     R2, #1
        SHR     R4, #1
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2
        MOV     YI2, #0
        MOV     XI2, R4

        MOV     R6, R1
        SHR     R6, #3                  ; blocks of 8 words
        MOV     R7, R1
        AND     R7, #0x0007             ; remainder 0..7

        CMP     R6, #0
        JMP.EQ  copy_tail_check
        LDI     R0, #copy_loop8
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R6

copy_loop8:
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        MOV     DATA2, R0
        MOV     R0, DATA0
        L MOV   DATA2, R0

copy_tail_check:
        CMP     R7, #0
        JMP.EQ  copy_exit
        LDI     R0, #copy_loop1
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R7

copy_loop1:
        MOV     R0, DATA0
        L MOV   DATA2, R0

copy_exit:
        JMP     epilogue_done
        JMP     epilogue_done
