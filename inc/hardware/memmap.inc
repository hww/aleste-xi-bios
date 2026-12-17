; ==============================================================================
; MEMMAP.INC - what lives where in slot 3 (C00000h-FFFFFFh)
; ==============================================================================
; Target: os.yaml / 08-mmu-api Appendix D (one 64 KB block per stream).
; This file is the only place with these numbers; include/hardware/memmap.h
; has the same values for C. Regions still in the old place say so; each
; moves in its own step and only its line here changes.
;
;   segment (16 KB) = (phys - C00000h) >> 14      page (64 KB) = phys >> 16
;
;   C00000h  00-03  kernel image (LX.ROM): the core loads it here     (old)
;   C20000h  08-0F  music buffer (reserved; old)
;   C40000h  10-1B  P3D engine pages C4h-C6h (p3de, until it moves)    (old)
;   F00000h  C0-C3  LX_DOS: LX-DOS, banks C0h-C2h
;   F40000h  D0-D3  USER_SPACE: TPA of LX-DOS programs, pages 0-2
;   FA0000h  E8-EB  VIDEO1: 8-bit screen, front buffer
;   FB0000h  EC-EF  VIDEO2: 8-bit screen, back buffer
;   FD0000h  F4-F7  VIDEO_TABLES: text screen (first 16 KB), fonts, sprite table
;   FF0000h  FC-FF  MMIO
; ==============================================================================

defc MM_KERNEL_PAGE   = 0xC0            ; kernel image (old place)
defc MM_KERNEL_SEG    = 0x00

defc MM_SYS_SEG       = 0xC0            ; LX-DOS: 3 banks (F00000h)
defc MM_TPA_SEG       = 0xD0            ; TPA: 3 banks (F40000h)

defc MM_TEXT_PAGE     = 0xFD            ; text screen: CRTC R19
defc MM_TEXT_SEG      = 0xF4            ; the same, as a segment (FD0000h)
defc MM_GFX8_PAGE0    = 0xFA            ; 8-bit screen, front (CRTC R19)
defc MM_GFX8_PAGE1    = 0xFB            ; 8-bit screen, back
defc MM_GFX8_SEG      = 0xE8            ; both, as segments: E8h-EFh
defc MM_TABLES_SEG    = 0xF4            ; VIDEO_TABLES block: F4h-F7h
defc MM_OVL_SEG       = 0xB0            ; OVERLAYS: B0h-B3h (EC0000h), the 2nd 64 KB of LX.ROM

defc MM_TABLES_PAGE   = ((MM_TABLES_SEG >> 2) | 0xC0)   ; 0xFD (FD0000h)
defc MM_OVL_PAGE      = ((MM_OVL_SEG >> 2) | 0xC0)      ; 0xEC (EC0000h)
defc MM_GFX8_SEG0     = MM_GFX8_SEG                     ; 0xE8..0xEB (FA0000h)
defc MM_GFX8_SEG1     = MM_GFX8_SEG + 4                 ; 0xEC..0xEF (FB0000h)

defc MM_STACK_TOP     = 0xCA40