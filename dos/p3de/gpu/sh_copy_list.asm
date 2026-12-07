; ============================================================================
; sh_copy_list.asm — Scatter-Gather DMA Copy
; GpuArgs:
;   table      = индекс TableDesc в директории (или 0xFF для прямого адреса)
;   first      = начальный индекс CopyEntry
;   count      = количество блоков CopyEntry[] для копирования
; ============================================================================
sh_copy_list:
        CALL    prologue_args
        MOV     R0, R21                 ; R21 = table index
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: total count
        MOV     R10, DATA0              ; +6: src_bank списка CopyEntry[]
        MOV     R11, DATA0              ; +8: src_offset списка CopyEntry[] (в байтах)

        ; R11 = начальное смещение в словах: (R11 >> 1) + (R22 << 2) [8 байт = 4 слова]
        SHR     R11, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R0, R0
        ADD     R11, R0

scl_next_block:
        CMP     R23, #0                 ; R23 = оставшееся количество блоков
        JMP.EQ  scl_done

        ; Читаем очередной CopyEntry (4 слова) через CH0
        MOV     BANK, #4
        MOV     MODE_PAGE0, R10
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R11

        MOV     R4, DATA0               ; word 0: [dst_bank:8 | src_bank:8]
        MOV     R5, DATA0               ; word 1: src_offset (bytes)
        MOV     R6, DATA0               ; word 2: dst_offset (bytes)
        MOV     R7, DATA0               ; word 3: word_count

        CMP     R7, #0
        JMP.EQ  scl_advance

        ; Извлекаем src_bank и dst_bank
        MOV     R2, R4
        AND     R2, #0x00FF             ; R2 = src_bank
        MOV     R3, R4
        SHR     R3, #8                  ; R3 = dst_bank

        ; Настраиваем CH2 (источник, 16-бит слова) и CH1 (приёмник, 16-бит слова)
        MOV     BANK, #4
        MOV     MODE_PAGE2, R2          ; 16-bit word mode (bit 8 = 0)
        MOV     PITCH2, #0
        MOV     MODE_PAGE1, R3
        MOV     PITCH1, #0

        MOV     BANK, #0
        SHR     R5, #1                  ; byte offset -> word offset
        SHR     R6, #1                  ; byte offset -> word offset
        MOV     XI2, R5
        MOV     YI2, #0
        MOV     XI1, R6
        MOV     YI1, #0

        MOV     LOOP_CNT, R7
scl_copy_loop:
        MOV     R0, DATA2
        MOV     DATA1, R0
        SUB     R7, #1
        JMP.NE  scl_copy_loop

scl_advance:
        ADD     R11, #4                 ; следующий CopyEntry (+4 слова = 8 байт)
        SUB     R23, #1
        JMP     scl_next_block

scl_done:
        JMP     epilogue_done
