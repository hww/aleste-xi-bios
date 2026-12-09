; Global memory layout (Aleste LX BIOS, fixed for linking)
SECTION code_crt_start
org 0x0000

SECTION code_compiler
org 0x0200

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

SECTION DRV_CODE
org 0xC000          ; 10.25 КБ (0xC000..0xE8FF)

; The font uses 1792 bytes (0x700): FONT_DATA starts at E900h so that DRV_CODE
; gets the unused 256 bytes. Temporary, until the driver code overlays.
SECTION FONT_DATA
org 0xE900          ; 1.75 КБ (0xE900..0xEFFF)

SECTION DRV_DATA
org 0xF000          ; 3.25 КБ (0xF000..0xFCFF)

; The kernel stack of the syscalls (drivers/mmu/env.asm): it has to be in
; page 3, the only page that stays the system's while a program runs.
; Declared before DRV_VTABLE so that the library sections still follow the
; vtable, as before.
SECTION DRV_KSTACK
org 0xFF40          ; 189 B (0xFF40..0xFFFC): kernel and interrupt stacks

; FFFDh: the kernel's half of the syscall gate (mapper v3): the user's
; OUT (F2h),A at FFFBh carries on here with the supervisor's map
SECTION DRV_GATE
org 0xFFFD          ; 3 B: JP env_syscall_impl

SECTION DRV_VTABLE
org 0xFC00          ; 832 B (0xFC00..0xFF3F)
