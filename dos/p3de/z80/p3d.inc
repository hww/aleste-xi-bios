; ============================================================================
; p3d.inc — LX-GPU Hardware Ports & P3D Engine Constants (Z80, Revision 7)
; ============================================================================
        INCLUDE "p3de_vec.inc"              ; автосгенерированные __SH_* из gpu/main.asm

; --- GPU MMIO / I/O Port Offsets (base port is platform-defined, e.g. 0xF0) ---
GPU_PORT_BASE   EQU     0xF0
GPU_ADDR0       EQU     GPU_PORT_BASE + 0   ; A[7:0]   24-bit packet start address
GPU_ADDR1       EQU     GPU_PORT_BASE + 1   ; A[15:8]
GPU_ADDR2       EQU     GPU_PORT_BASE + 2   ; A[23:16]
GPU_COMMAND     EQU     GPU_PORT_BASE + 3   ; [1:0] 0=NOP, 1=START, 2=RESET
GPU_STATUS      EQU     GPU_PORT_BASE + 4   ; bit 7 = GPU_HALT (1=idle/stopped), [6:0] = result
GPU_IRQ_CODE    EQU     GPU_PORT_BASE + 5   ; Read-only: last IRQ code (clears IRQ on read)

; --- GPU Commands & Status Masks ---
GPU_CMD_NOP     EQU     0x00
GPU_CMD_START   EQU     0x01
GPU_CMD_RESET   EQU     0x02

GPU_ST_HALT     EQU     0x80                ; bit 7: 1 when GPU is idle or halted on error
GPU_ST_ERR_MASK EQU     0x7F                ; bits 6..0: 0=OK, 1=WRERR, 2=IDXOVF, 3=BADFMT, 5=WBWDT


; --- Shader IDs (алиасы на автосгенерированные __SH_* из таблицы векторов) ---
SH_NOP          EQU     __SH_NOP
SH_CLEAR        EQU     __SH_CLEAR
SH_COPY         EQU     __SH_COPY
SH_BLEND_LUT    EQU     __SH_BLEND_LUT
SH_LAYERS       EQU     __SH_LAYERS
SH_SPRITES      EQU     __SH_SPRITES
SH_TEXT         EQU     __SH_TEXT
SH_PARTICLES    EQU     __SH_PARTICLES
SH_TILEMAP      EQU     __SH_TILEMAP
SH_BITMAP       EQU     __SH_BITMAP
SH_FLOOR        EQU     __SH_FLOOR

; --- TableKind IDs ---
TBL_VIEWPORTS   EQU     1
TBL_LAYERS      EQU     2
TBL_SPRITES     EQU     3
TBL_FRAMES      EQU     4
TBL_TILEMAP     EQU     5
TBL_BITMAP      EQU     6
TBL_SHIFTS      EQU     7
TBL_TEXT        EQU     8
TBL_FONT        EQU     9
TBL_REMAP       EQU     10
TBL_BLEND       EQU     11
TBL_PALETTE     EQU     12
TBL_SHADERS     EQU     13
TBL_PARTICLES   EQU     14

; --- Fixed Offsets inside Control Page (mapped into Z80 window) ---
P3D_HDR_OFF     EQU     0x0000              ; BankHeader (16 B)
P3D_ARGS_OFF    EQU     0x0010              ; GpuArgs (16 B)
P3D_DIR_OFF     EQU     0x0020              ; Directory: TableDesc[] (16 B each)

; --- GpuArgs Field Offsets (16 bytes) ---
ARGS_TABLE      EQU     0                   ; u8
ARGS_VIEWPORT   EQU     1                   ; u8
ARGS_FIRST      EQU     2                   ; u16
ARGS_COUNT      EQU     4                   ; u16
ARGS_PARAM      EQU     6                   ; u16
ARGS_FLAGS      EQU     8                   ; u8 (b0=clear_before, b1=wait)

ARGS_FLAG_CLEAR EQU     0x01
ARGS_FLAG_WAIT  EQU     0x02
