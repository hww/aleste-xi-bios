; Global memory layout (Aleste LX BIOS, fixed for linking)
; Старший байт 24-битного ORG = номер 64К-блока (0x00..0xFF = 16 МБ)
include "../inc/hardware/memmap.inc"

SECTION code_crt_start
org MM_ROM_START

SECTION code_compiler
org MM_ROM_CODE

; Library code and data follow code_compiler (no org: chained)
SECTION CODE
SECTION code_crt_init
SECTION code_crt_main
SECTION code_crt_exit
SECTION code_crt_return
SECTION code_crt_common
SECTION code_l
SECTION code_l_sdcc
SECTION code_math
SECTION code_error
SECTION code_user
SECTION rodata_compiler
SECTION rodata_user
SECTION data_compiler
SECTION data_user
SECTION bss_compiler
SECTION bss_user
SECTION BSS_END

SECTION DOS_TOP
org 0xC00000 + MM_DOS_TOP       ; stacks of LX-DOS and its programs, CP/M entry points

SECTION DRV_CODE
org MM_DRV_CODE

SECTION DRV_DATA
org MM_DRV_DATA

; Overlays: 16К-сегменты в окне P1 (0x4000..0x7FFF), складываются mkrom с 0xEC0000
PUBLIC OVL_ID_VBUF
defc OVL_ID_VBUF = 0
SECTION OVL_VBUF_P1
org 0xB04000

PUBLIC OVL_ID_GPU
defc OVL_ID_GPU = 1
SECTION OVL_GPU_P1
org 0xB14000

PUBLIC OVL_ID_SCR
defc OVL_ID_SCR = 2
SECTION OVL_SCR_P1
org 0xB24000

PUBLIC OVL_ID_ENV
defc OVL_ID_ENV = 3
SECTION OVL_ENV_P1
org 0xB34000

SECTION DRV_KSTACK
org MM_DRV_KSTACK

SECTION DRV_GATE
org MM_DRV_GATE

SECTION DRV_VTABLE
org MM_DRV_VTABLE
