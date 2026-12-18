/* memmap.h - what lives where in slot 3 (C00000h-FFFFFFh)
 * The same values as inc/hardware/memmap.inc (the map and its notes are
 * there). Target: os.yaml / 08-mmu-api Appendix D. */
#ifndef __MEMMAP_H__
#define __MEMMAP_H__

#define MM_KERNEL_PAGE   0xC0           /* kernel image (old place) */
#define MM_KERNEL_PHYS   0xC00000UL

#define MM_SYS_SEG       0xC0           /* LX-DOS: 3 banks */
#define MM_SYS_PHYS      0xF00000UL
#define MM_TPA_SEG       0xD0           /* TPA of LX-DOS programs: 3 banks */
#define MM_OVL_SEG       0xB0           /* OVERLAYS: B0h-B3h (EC0000h), 2nd 64 KB of LX.ROM */
#define MM_TPA_PHYS      0xF40000UL

#define MM_TEXT_PAGE     0xFD           /* text screen: CRTC R19 */
#define MM_TEXT_PHYS     0xFD0000UL
#define MM_GFX8_PAGE0    0xFA           /* 8-bit screen, front */
#define MM_GFX8_PAGE1    0xFB           /* 8-bit screen, back */
#define MM_GFX8_PHYS     0xFA0000UL

/* DOS_TOP, C000h-CA3Fh of window 3 (kernel segment 03h): see memmap.inc */
#define MM_DOS_TOP       0xC000U        /* start of DOS_TOP */
#define MM_TPA_END       0xC000U        /* end of the TPA banks D0h-D2h */
#define MM_TPA_TOP       0xC5A0U        /* 0006h: BDOS entry, top of the program's stack */
#define MM_CPM_SIZE      0x00A0U        /* CP/M entry points at MM_TPA_TOP */
#define MM_STACK_LOW     (MM_TPA_TOP + MM_CPM_SIZE)   /* bottom of the LX-DOS stack */
#define MM_STACK_TOP     0xCA40U        /* top of the LX-DOS stack */

#endif
