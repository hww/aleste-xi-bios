; ============================================================================
; sh_copy_list.asm — Scatter-Gather DMA Copy
; GpuArgs:
;   table      = индекс TableDesc в директории (или 0xFF для прямого адреса)
;   first      = начальный индекс CopyEntry
;   count      = количество блоков CopyEntry[] для копирования
; ============================================================================
; === FILE: gpu/sh_copy_list.asm ===
sh_copy_list:
        CALL    prologue_args
        MOV     R0, R21
        CALL    seek_table_desc
        MOV     ZERO, DATA0
        MOV     ZERO, DATA0
        MOV     ZERO, DATA0
        MOV     R10, DATA0              ; list_bank
        MOV     R11, DATA0              ; list_offset (байты)
        SHR     R11, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R11, R0

        ; Шаги каналов 0, 1, 2 и цель цикла ставим ОДИН РАЗ на весь список
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI1, #1
        MOV     DYI1, #0
        MOV     DXF1, #0
        MOV     DYF1, #0
        MOV     DXI2, #1
        MOV     DYI2, #0
        MOV     DXF2, #0
        MOV     DYF2, #0

        MOV     BANK, #3
        MOV     ALU_CTL2, #0x0000
        MOV     ALU_CTL1, #0x0000

        LDI     R0, #scl_copy_loop
        MOV     LOOP_TGT, R0

scl_next_block:
        CMP     R23, #0
        JMP.EQ  scl_done
        MOV     BANK, #4
        MOV     MODE_PAGE0, R10
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R11
        MOV     R4, DATA0               ; src_bank (lo) | dst_bank (hi)
        MOV     R5, DATA0               ; src_offset
        MOV     R6, DATA0               ; dst_offset
        MOV     R7, DATA0               ; word_count
        CMP     R7, #0
        JMP.EQ  scl_advance
        MOV     R2, R4
        AND     R2, #0x00FF
        MOV     R3, R4
        SHR     R3, #8
        MOV     BANK, #4
        MOV     MODE_PAGE2, R2
        MOV     PITCH2, #0
        MOV     MODE_PAGE1, R3
        MOV     PITCH1, #0
        MOV     BANK, #0
        SHR     R5, #1
        SHR     R6, #1
        MOV     XI2, R5
        MOV     YI2, #0
        MOV     XI1, R6
        MOV     YI1, #0
        MOV     LOOP_CNT, R7
scl_copy_loop:
        MOV     R0, DATA2
      L MOV     DATA1, R0
scl_advance:
        ADD     R11, #4
        SUB     R23, #1
        JMP     scl_next_block
scl_done:
        JMP     epilogue_done
