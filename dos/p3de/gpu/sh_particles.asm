; ============================================================================
; sh_particles.asm — Shader ID 7 (Extension): Lightweight 4-byte Particles
; Reads (i16 x, i16 y) pairs from PARTICLES table R21 (first=R22, count=R23)
; Particle color is passed in GpuArgs.param (R24)
; ============================================================================
sh_particles:
        CALL    prologue_args
        MOV     R18, SHADOW
        CALL    setup_viewport_ch1
        MOV     SHADOW, R18

        ; Read PARTICLES TableDesc[R21] at word 0x0010 + (R21 << 3)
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
        MOV     ZERO, DATA0             ; skip total count
        MOV     R2, DATA0               ; array byte offset
        MOV     R3, DATA0               ; [unused:8 | bank:8]
        AND     R3, #0x00FF

        ; Start word offset = (R2 >> 1) + (R22 << 1)  [4 bytes = 2 words per Particle]
        SHR     R2, #1
        MOV     R0, R22
        ADD     R0, R0
        ADD     R2, R0

        ; Configure CH0 (Particle stream) & CH1 (Framebuffer with B1 = color, hardware CLIP)
        MOV     BANK, #4
        MOV     MODE_PAGE0, R3
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, #0
        MOV     DXF0, #0
        MOV     DYF0, #0
        MOV     DXI1, #0                ; single pixel write, no auto-step needed
        MOV     DYI1, #0

        MOV     BANK, #3
        MOV     B1, R24                 ; particle color from GpuArgs.param
        MOV     ALU_CTL1, #0x0010       ; OP=PASS, SX=B, REL=always (hardware CLIP active!)

        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, R2

        CMP     R23, #0
        JMP.EQ  part_exit

        LDI     R0, #part_loop
        MOV     LOOP_TGT, R0
        MOV     LOOP_CNT, R23

part_loop:
        MOV     R4, DATA0               ; particle world X
        MOV     R5, DATA0               ; particle world Y
        SUB     R4, R14                 ; screen X = x - cam_x
        SUB     R5, R15                 ; screen Y = y - cam_y
        MOV     XI1, R4
        MOV     YI1, R5
        L MOV   DATA1, ZERO             ; hardware clips & writes B1!

part_exit:
        JMP     epilogue_done
        JMP     epilogue_done
