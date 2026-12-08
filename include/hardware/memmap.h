/* memmap.h - what lives where in slot 3 (C00000h-FFFFFFh)
 * The same values as inc/hardware/memmap.inc (the map and its notes are
 * there). Target: os.yaml / 08-mmu-api Appendix D. */
#ifndef __MEMMAP_H__
#define __MEMMAP_H__

#define MM_KERNEL_PAGE   0xC0           /* kernel image (old place) */
#define MM_KERNEL_PHYS   0xC00000UL

#define MM_TEXT_PAGE     0xFD           /* text screen: CRTC R19 */
#define MM_TEXT_PHYS     0xFD0000UL
#define MM_GFX8_PAGE0    0xFA           /* 8-bit screen, front */
#define MM_GFX8_PAGE1    0xFB           /* 8-bit screen, back */
#define MM_GFX8_PHYS     0xFA0000UL

#endif
