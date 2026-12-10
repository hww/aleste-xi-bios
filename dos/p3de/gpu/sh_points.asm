; === FILE: gpu/sh_particles.asm ===
sh_particles:
        CALL    prologue_args
        MOV     R28, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R28

        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0             ; kind
        MOV     ZERO, DATA0             ; flags
        MOV     ZERO, DATA0             ; count
        MOV     R3, DATA0               ; src_bank
        MOV     R2, DATA0               ; src_offset (bytes)

        SHR     R2, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R2, R0

        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     PITCH0, #0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI1, #0
        MOV     DYI1, #0

        MOV     BANK, #3
        MOV     B1, R24
        LDI     ALU_CTL1, #0x0010

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2

        CMP     R23, #0
        JMP.EQ  part_exit

        LDI     R0, #part_loop
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R23

part_loop:
        MOV     R4, DATA0
        MOV     R5, DATA0
        SUB     R4, R14
        SUB     R5, R15
        MOV     XI1, R4
        MOV     YI1, R5
      L MOV     DATA1, ZERO

part_exit:
        MOV     BANK, #3
        LDI     ALU_CTL1, #0x0000
        JMP     epilogue_done
