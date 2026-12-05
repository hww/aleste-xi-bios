; ============================================================================
; bootloader.asm — Packet loader in reserved top ROM area (0x0FE0..0x0FFF)
; Reads {word_count, target_addr, payload...} from CH0 and jumps to target_addr
; ============================================================================
.org 0x0FE0

bootloader:
        MOV     R0, DATA0               ; word 0: payload word count (16-bit words)
        MOV     R1, DATA0               ; word 1: target ROM address & entry point
        CMP     R0, #0                  ; if count == 0, jump directly to entry
        JMP.EQ  boot_run
        MOV     ROMA, R1

boot_loop:
        MOV     R2, DATA0               ; low 16 bits of instruction
        MOV     ROML, R2
        MOV     R3, DATA0               ; high 16 bits of instruction
        MOV     ROMH, R3                ; commits 32-bit word & increments ROMA
        SUB     R0, #2
        JMP.NE  boot_loop

boot_run:
        JMP     R1
