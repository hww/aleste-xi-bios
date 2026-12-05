; ============================================================================
; p3d_hal.asm — Z80 HAL & Core Dispatcher for LX-GPU (Revision 7)
; ============================================================================
        INCLUDE "p3d.inc"

; ----------------------------------------------------------------------------
; p3d_hal_init: Store 24-bit physical address of `run_pkt` for fast calls.
; Input:
;   E:HL = 24-bit physical RAM address of `run_pkt`
; ----------------------------------------------------------------------------
p3d_hal_init:
        LD      (run_pkt_phys_lo), HL
        LD      A, E
        LD      (run_pkt_phys_hi), A
        RET

; ----------------------------------------------------------------------------
; p3d_gpu_wait: Spin until GPU_HALT (bit 7 of GPU_STATUS) becomes 1.
; Returns:
;   A = error code (0 = OK, non-zero = fault code)
; ----------------------------------------------------------------------------
p3d_gpu_wait:
        IN      A, (GPU_STATUS)
        BIT     7, A
        JR      Z, p3d_gpu_wait
        AND     GPU_ST_ERR_MASK
        RET

; ----------------------------------------------------------------------------
; p3d_gpu_is_busy: Non-blocking status check.
; Returns:
;   Z flag set (Z=1) if GPU is idle (HALT=1), Z=0 if busy.
; ----------------------------------------------------------------------------
p3d_gpu_is_busy:
        IN      A, (GPU_STATUS)
        AND     GPU_ST_HALT
        XOR     GPU_ST_HALT         ; invert so Z=1 means idle
        RET

; ----------------------------------------------------------------------------
; p3d_load_firmware: Upload a shader pack / firmware packet into GPU ROM.
; Input:
;   E:HL = 24-bit physical address of packet {word_count, target_addr, words...}
; Output:
;   A = 0 on success, non-zero error code on failure.
; ----------------------------------------------------------------------------
p3d_load_firmware:
        CALL    p3d_gpu_wait
        LD      A, L
        OUT     (GPU_ADDR0), A
        LD      A, H
        OUT     (GPU_ADDR1), A
        LD      A, E
        OUT     (GPU_ADDR2), A

        LD      A, GPU_CMD_START
        OUT     (GPU_COMMAND), A
        JP      p3d_gpu_wait        ; wait until loader finishes & halts

; ----------------------------------------------------------------------------
; p3d_gpu_call: Copy 16-byte GpuArgs to Control Page (0x0010) and run shader.
; Input:
;   A    = shader_id (1..31, maps directly to vec_table[shader_id])
;   HL   = pointer to 16-byte GpuArgs in Z80 RAM
;   IX   = base address of mapped Control Page in Z80 window (e.g. 0x8000)
; Output:
;   A    = 0 on success (if blocking wait flag set), or undefined if async.
; ----------------------------------------------------------------------------
p3d_gpu_call:
        PUSH    AF                  ; save shader_id
        PUSH    HL                  ; save src GpuArgs ptr

        ; Wait until previous GPU call finishes (BUSY=0)
        CALL    p3d_gpu_wait

        ; Copy 16 bytes from (HL) to IX + P3D_ARGS_OFF (0x0010)
        POP     HL
        PUSH    IX
        POP     DE
        LD      A, E
        ADD     A, P3D_ARGS_OFF
        LD      E, A
        JR      NC, .no_carry
        INC     D
.no_carry:
        LD      BC, 16
        LDIR

        ; Patch target vector address (0x0001..0x001F) into `run_pkt_id`
        POP     AF
        LD      (run_pkt_id), A

        ; Program 24-bit address of `run_pkt` into GPU_ADDR0..2 and trigger START
        LD      HL, (run_pkt_phys_lo)
        LD      A, L
        OUT     (GPU_ADDR0), A
        LD      A, H
        OUT     (GPU_ADDR1), A
        LD      A, (run_pkt_phys_hi)
        OUT     (GPU_ADDR2), A

        LD      A, GPU_CMD_START
        OUT     (GPU_COMMAND), A

        ; If ARGS_FLAG_WAIT (bit 1) is set in GpuArgs.flags, block until DONE
        LD      A, (IX + P3D_ARGS_OFF + ARGS_FLAGS)
        BIT     1, A
        RET     Z
        JP      p3d_gpu_wait

; ----------------------------------------------------------------------------
; Tiny 2-word (4-byte) jump-only packet in shared RAM:
;   Loader sees word_count == 0 and jumps directly to vec_table[shader_id].
; ----------------------------------------------------------------------------
        ALIGN   2
run_pkt:
        DW      0                   ; word 0: 0 words to copy (jump-only packet)
run_pkt_id:
        DW      0x0001              ; word 1: target ROM address = shader_id (0x0001..0x001F)

run_pkt_phys_lo:
        DW      0x0000              ; initialized at startup via p3d_hal_init
run_pkt_phys_hi:
        DB      0x00
