; ============================================================================
; p3d_lib.asm — High-Level P3D Scene & Frame Management Library (Z80, Rev 7)
; Depends on: p3d.inc, p3d_hal.asm
; ============================================================================
        INCLUDE "p3d.inc"

; --- Additional Constants (BankHeader & State Flags) ---
P3D_MAGIC_LO    EQU     0x33            ; '3'
P3D_MAGIC_HI    EQU     0x50            ; 'P' -> signature "P3" (0x5033)

BHDR_SIG        EQU     0               ; u16
BHDR_VER        EQU     2               ; u8
BHDR_BANK_ID    EQU     3               ; u8
BHDR_DIR_CNT    EQU     4               ; u8
BHDR_FLAGS      EQU     5               ; u8
BHDR_DIR_OFF    EQU     6               ; u16

P3D_SWAP_PENDING EQU    0x01
P3D_FRAME_HELD   EQU    0x02
P3D_DEGRADED     EQU    0x04

; --- Optional Swap / V-Blank Port (platform-specific MMIO) ---
GPU_SWAP_PORT   EQU     GPU_PORT_BASE + 6

; ----------------------------------------------------------------------------
; p3d_init: Initialize library state, performance counters, and HAL.
; Input:
;   IX   = base address of Control Page mapped in Z80 window (e.g. 0x8000)
;   E:HL = 24-bit physical RAM address of `run_pkt`
;   A    = initial Table Bank physical page (e.g. 0xFD for SBANK 1)
; ----------------------------------------------------------------------------
p3d_init:
        PUSH    AF
        CALL    p3d_hal_init

        ; Zero out P3DState (4 bytes) and P3DPerf (15 bytes)
        LD      HL, p3d_state
        LD      DE, p3d_state + 1
        LD      BC, 18
        LD      (HL), 0
        LDIR

        POP     AF
        LD      (p3d_state_bank), A
        RET

; ----------------------------------------------------------------------------
; p3d_bank_select: Select and validate an active Table Bank.
; Assumes the new bank's Control Page is already mapped at IX.
; Input:
;   A  = physical bank page number
;   IX = base address of mapped Control Page
; Output:
;   Carry clear (NC) on valid BankHeader, Carry set (C) on invalid signature.
; ----------------------------------------------------------------------------
p3d_bank_select:
        LD      B, A                    ; save target bank number

        ; Verify BankHeader signature (0x5033 = "P3")
        LD      A, (IX + BHDR_SIG)
        CP      P3D_MAGIC_LO
        JR      NZ, .bad_bank
        LD      A, (IX + BHDR_SIG + 1)
        CP      P3D_MAGIC_HI
        JR      NZ, .bad_bank

        ; Store active bank in P3DState
        LD      A, B
        LD      (p3d_state_bank), A
        OR      A                       ; clear Carry (success)
        RET

.bad_bank:
        SCF                             ; set Carry (error)
        RET

; ----------------------------------------------------------------------------
; p3d_call: Submit a shader call with call-counting & idle profiling.
; Input:
;   A  = shader_id (1..31)
;   HL = pointer to 16-byte GpuArgs in Z80 RAM
;   IX = base address of mapped Control Page
; ----------------------------------------------------------------------------
p3d_call:
        PUSH    AF
        PUSH    HL

        ; Profile slack (how many poll iterations Z80 waited for BUSY=0)
        LD      DE, (p3d_perf_slack)
.wait_loop:
        CALL    p3d_gpu_is_busy
        JR      Z, .gpu_ready
        INC     DE
        JR      .wait_loop
.gpu_ready:
        LD      (p3d_perf_slack), DE

        ; Increment call counter for current frame
        LD      HL, (p3d_perf_calls)
        INC     HL
        LD      (p3d_perf_calls), HL

        POP     HL
        POP     AF
        JP      p3d_gpu_call

; ----------------------------------------------------------------------------
; p3d_present: Request buffer swap after frame rendering completes.
; Waits for GPU DONE, requests V-Blank flip, and advances frame counter.
; ----------------------------------------------------------------------------
p3d_present:
        ; Ensure last shader call has completed and flushed caches
        CALL    p3d_gpu_wait

        ; Trigger asynchronous V-Blank buffer swap (non-blocking)
        LD      A, 1
        OUT     (GPU_SWAP_PORT), A

        ; Mark P3D_SWAP_PENDING in state flags
        LD      A, (p3d_state_flags)
        OR      P3D_SWAP_PENDING
        LD      (p3d_state_flags), A

        ; Increment 16-bit frame counter & reset per-frame call counter
        LD      HL, (p3d_state_frame)
        INC     HL
        LD      (p3d_state_frame), HL

        LD      HL, 0
        LD      (p3d_perf_calls), HL
        RET

; ----------------------------------------------------------------------------
; p3d_get_status: Return pointer to P3DState in HL.
; ----------------------------------------------------------------------------
p3d_get_status:
        LD      HL, p3d_state
        RET

; ----------------------------------------------------------------------------
; p3d_get_performance: Return pointer to P3DPerf in HL.
; ----------------------------------------------------------------------------
p3d_get_performance:
        LD      HL, p3d_perf
        RET

; ============================================================================
; Library State & Performance Counters (Z80 Private RAM)
; ============================================================================
p3d_state:
p3d_state_flags:    DB  0               ; P3D_SWAP_PENDING | P3D_FRAME_HELD | P3D_DEGRADED
p3d_state_bank:     DB  0xFD            ; active Table Bank page
p3d_state_frame:    DW  0               ; frame counter (published as game tick)

p3d_perf:
p3d_perf_cycles:    DW  0, 0            ; u32 gpu_cycles
p3d_perf_pixels:    DW  0, 0            ; u32 gpu_pixels
p3d_perf_calls:     DW  0               ; u16 calls in current frame
p3d_perf_pub_cyc:   DW  0               ; u16 publish_cycles
p3d_perf_slack:     DW  0               ; u16 slack iterations (profiler)
p3d_perf_held:      DB  0               ; u8  held_frames
