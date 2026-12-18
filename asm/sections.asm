; Global memory layout (Aleste LX BIOS, fixed for linking)
; Старший байт 24-битного ORG = номер 64К-блока (0x00..0xFF = 16 МБ)
SECTION code_crt_start
org 0xC00000

SECTION code_compiler
org 0xC00200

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
org 0xC0C000        ; 2.56 KB (0xC0C000..0xC0CA3F): stacks of LX-DOS and its programs, CP/M entry points (memmap.inc)

SECTION DRV_CODE
org 0xC0CA40        ; 9.6 KB (0xC0CA40..0xC0EF7F)

SECTION DRV_DATA
org 0xC0EF80        ; 3.08 КБ (0xC0EF80..0xC0FBCF)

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
dw 0

SECTION DRV_KSTACK
org 0xC0FF40

SECTION DRV_GATE
org 0xC0FFFD

SECTION DRV_VTABLE
org 0xC0FBD0
