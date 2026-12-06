; ============================================================================
; sh_copy.asm — Shader ID 2: Direct 16-bit Block Memory Copy (reads args from 0x0FE0)
; ============================================================================
sh_copy:
        LDI     R0, #0x0FE0
        MOV     ROMA, R0
        MOV     R20, ROML               ; word 0: src_bank
        MOV     R21, ROMH               ; word 1: src_offset (bytes)
        MOV     R22, ROML               ; word 2: dst_bank
        MOV     R23, ROMH               ; word 3: dst_offset (bytes)
        MOV     R24, ROML               ; word 4: word_count

        CMP     R24, #0
        JMP.EQ  copy_exit

        MOV     BANK, #4
        MOV     MODE_PAGE0, R20         ; src_bank
        MOV     PITCH0, #0
        MOV     MODE_PAGE2, R22         ; dst_bank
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

        SHR     R21, #1                 ; src_offset -> word offset
        SHR     R23, #1                 ; dst_offset -> word offset
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R21
        MOV     YI2, #0
        MOV     XI2, R23

        MOV     R6, R24
        SHR     R6, #3                  ; blocks of 8 words
        MOV     R7, R24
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
