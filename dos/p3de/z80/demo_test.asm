; ============================================================================
; demo_test.asm — Integration Test for LX-GPU P3D Engine (Z80, Revision 7)
; Builds a self-contained Table Bank in RAM, configures CH1 framebuffer,
; and renders: SH_CLEAR -> SH_TEXT ("ALESTE LX") -> SH_SPRITES (8x8 icon).
; ============================================================================
        INCLUDE "p3d.inc"

; --- Test Memory Mapping (Z80 Window 2 at 0x8000 -> Page 0xFD / SBANK 1) ---
CTRL_WIN        EQU     0x8000              ; Z80 logical address of Control Page
TABLE_BANK      EQU     0xFD                ; Physical 64 KB page (SBANK 1)
FB_BANK         EQU     0xFB                ; Physical 64 KB back-buffer page

; --- Directory Indexes ---
DIR_VIEWPORTS   EQU     0
DIR_TEXT        EQU     1
DIR_FONT        EQU     2
DIR_SPRITES     EQU     3
DIR_FRAMES      EQU     4

; ============================================================================
; Entry Point: demo_main
; ============================================================================
demo_main:
        ; 1. Map Table Bank (0xFD) Control Page into Z80 window at 0x8000
        ;    (Platform-specific MMU call — replace with your page-2 bank switch)
        ;    LD A, TABLE_BANK : OUT (MMU_WIN2), A

        ; 2. Populate test Table Bank structures in RAM (at CTRL_WIN = 0x8000)
        LD      HL, test_bank_image
        LD      DE, CTRL_WIN
        LD      BC, test_bank_image_end - test_bank_image
        LDIR

        ; 3. Initialize P3D library (IX = CTRL_WIN, E:HL = 24-bit addr of run_pkt)
        LD      IX, CTRL_WIN
        LD      E, TABLE_BANK               ; assuming run_pkt is in Z80/shared RAM
        LD      HL, run_pkt
        LD      A, TABLE_BANK
        CALL    p3d_init

        ; Verify BankHeader signature ("P3")
        LD      A, TABLE_BANK
        CALL    p3d_bank_select
        JP      C, test_error               ; halt if BankHeader is invalid

        ; 4. Pass 1: Clear Viewport 0 with bg_color = 0x11 (SH_CLEAR)
        LD      A, SH_CLEAR
        LD      HL, args_clear
        CALL    p3d_call

        ; 5. Pass 2: Draw "ALESTE LX" text buffer (SH_TEXT)
        LD      A, SH_TEXT
        LD      HL, args_text
        CALL    p3d_call

        ; 6. Pass 3: Draw 8x8 test sprite at (160, 100) (SH_SPRITES)
        LD      A, SH_SPRITES
        LD      HL, args_sprites
        CALL    p3d_call

        ; 7. Present completed frame (wait DONE + request V-Blank swap)
        CALL    p3d_present
        RET

test_error:
        HALT

; ============================================================================
; GpuArgs Blocks for the 3 Passes (16 bytes each)
; ============================================================================
args_clear:
        DB      DIR_VIEWPORTS               ; table (unused by SH_CLEAR)
        DB      0                           ; viewport = 0
        DW      0                           ; first = 0
        DW      0                           ; count = 0
        DW      0                           ; param = 0
        DB      ARGS_FLAG_WAIT              ; flags: wait for completion
        DS      7, 0

args_text:
        DB      DIR_TEXT                    ; table = DIR_TEXT (1)
        DB      0                           ; viewport = 0
        DW      0                           ; first = 0
        DW      0                           ; count = 0 (all cells)
        DW      0                           ; param = 0
        DB      ARGS_FLAG_WAIT              ; flags: wait
        DS      7, 0

args_sprites:
        DB      DIR_SPRITES                 ; table = DIR_SPRITES (3)
        DB      0                           ; viewport = 0
        DW      0                           ; first = 0
        DW      1                           ; count = 1 sprite
        DW      0                           ; param = 0
        DB      ARGS_FLAG_WAIT              ; flags: wait
        DS      7, 0

; ============================================================================
; Pre-built Test Table Bank Image (loaded at offset 0x0000 of TABLE_BANK)
; ============================================================================
test_bank_image:
        ; --- +0x0000: BankHeader (16 bytes) ---
        DW      0x5033                      ; signature "P3"
        DB      7                           ; version 7
        DB      TABLE_BANK                  ; bank_id
        DB      5                           ; dir_count = 5 entries
        DB      0                           ; flags
        DW      0x0020                      ; dir_offset = 0x0020
        DB      0xFF                        ; remap_tbl = none
        DB      0xFF                        ; blend_tbl = none
        DB      0xFF                        ; shaders_tbl = none
        DS      5, 0                        ; reserved

        ; --- +0x0010: GpuArgs slot (16 bytes, zero-initialized) ---
        DS      16, 0

        ; --- +0x0020: Directory (5 x 16 bytes = 80 bytes) ---
        ; Entry 0: VIEWPORTS
        DB      TBL_VIEWPORTS, 0            ; kind, flags
        DW      1                           ; count = 1
        DW      0x0100                      ; offset = 0x0100
        DB      TABLE_BANK, 0               ; bank, data_bank
        DB      0xFF, 0                     ; aux, k0
        DW      0, 0, 0                     ; w, h, p

        ; Entry 1: TEXT ("ALESTE LX" = 9 cols x 1 row)
        DB      TBL_TEXT, 0x01              ; kind=TEXT, flags b0=1 (transparent bg)
        DW      9                           ; count = 9 cells
        DW      0x0200                      ; offset = 0x0200
        DB      TABLE_BANK, 0               ; bank, data_bank
        DB      DIR_FONT, 0                 ; aux = DIR_FONT (2), k0 = 0
        DW      9, 1                        ; w = 9 cols, h = 1 row
        DW      0x0000                      ; p = pal_base (0)

        ; Entry 2: FONT (1 bpp 8x8 glyphs starting at ' ' = 0x20, 64 glyphs)
        DB      TBL_FONT, 0                 ; kind=FONT, flags
        DW      64                          ; count = 64 glyphs
        DW      0x0300                      ; offset = 0x0300
        DB      TABLE_BANK, 0               ; bank, data_bank
        DB      0xFF, 0                     ; aux, k0
        DW      8, 8                        ; w = 8, h = 8
        DW      0x0020                      ; p = first_char (' ')

        ; Entry 3: SPRITES (1 sprite)
        DB      TBL_SPRITES, 0              ; kind=SPRITES, flags
        DW      1                           ; count = 1
        DW      0x0400                      ; offset = 0x0400
        DB      TABLE_BANK, TABLE_BANK      ; bank = TABLE_BANK, data_bank = TABLE_BANK
        DB      DIR_FRAMES, 0               ; aux = DIR_FRAMES (4), k0 = 0
        DW      0, 0, 0                     ; w, h, p

        ; Entry 4: FRAMES (2 entries: 0 = null, 1 = 8x8 checkerboard sprite)
        DB      TBL_FRAMES, 0               ; kind=FRAMES, flags
        DW      2                           ; count = 2
        DW      0x0420                      ; offset = 0x0420
        DB      TABLE_BANK, 0               ; bank, data_bank
        DB      0xFF, 0                     ; aux, k0
        DW      0, 0, 0                     ; w, h, p

        ; --- Pad to +0x0100: Viewport[0] (16 bytes) ---
        DS      0x0100 - ($ - test_bank_image), 0
        DW      0, 319                      ; min_x = 0, max_x = 319
        DW      0, 199                      ; min_y = 0, max_y = 199
        DW      0, 0                        ; cam_x = 0, cam_y = 0
        DB      0, 0                        ; cam_fx, cam_fy
        DB      0x01                        ; flags: Active
        DB      0x11                        ; bg_color = 0x11 (dark blue)

        ; --- Pad to +0x0200: TEXT Buffer ("ALESTE LX", 9 x 2 = 18 bytes) ---
        ; Format: byte 0 = ASCII char, byte 1 = [fg:4 | bg:4] (0xF0 = white on transparent)
        DS      0x0200 - ($ - test_bank_image), 0
        DB      'A', 0xF0, 'L', 0xF0, 'E', 0xF0, 'S', 0xF0, 'T', 0xF0, 'E', 0xF0
        DB      ' ', 0x00, 'L', 0xE0, 'X', 0xE0

        ; --- Pad to +0x0300: FONT 1 bpp Bitmaps (8 bytes per glyph, starting at ' ' = 0x20) ---
        DS      0x0300 - ($ - test_bank_image), 0
        ; Glyph 0x20 (' '): blank
        DB      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
        ; Pad up to 'A' (0x41 -> offset +33 * 8 = +264 bytes from 0x0300)
        DS      32 * 8, 0
        ; 'A' (0x41)
        DB      0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00
        ; Pad 'B'..'D' (3 glyphs)
        DS      3 * 8, 0
        ; 'E' (0x45)
        DB      0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00
        ; Pad 'F'..'K' (6 glyphs)
        DS      6 * 8, 0
        ; 'L' (0x4C)
        DB      0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00
        ; Pad 'M'..'R' (6 glyphs)
        DS      6 * 8, 0
        ; 'S' (0x53)
        DB      0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00
        ; 'T' (0x54)
        DB      0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00
        ; Pad 'U'..'W' (3 glyphs)
        DS      3 * 8, 0
        ; 'X' (0x58)
        DB      0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00

        ; --- Pad to +0x0400: Sprite[0] (8 bytes) ---
        DS      0x0400 - ($ - test_bank_image), 0
        DW      160, 100                    ; x = 160, y = 100 (center of screen)
        DW      1                           ; frame = 1
        DB      SH_SPRITES                  ; shader = SH_SPRITES (no flips)
        DB      0                           ; arg = 0

        ; --- Pad to +0x0420: FrameDesc[0..1] (2 x 8 bytes = 16 bytes) ---
        DS      0x0420 - ($ - test_bank_image), 0
        DS      8, 0                        ; FrameDesc[0]: null frame
        DW      0x0500                      ; FrameDesc[1].offset = 0x0500
        DW      8                           ; FrameDesc[1].stride = 8 bytes
        DB      8, 8                        ; w = 8, h = 8
        DB      4, 4                        ; ax = 4, ay = 4 (center pivot)
        ; --- Pad to +0x0500: Sprite[0] 8x8 8bpp Pixels (64 bytes, 0 = transparent) ---
        DS      0x0500 - ($ - test_bank_image), 0
        DB      0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00
        DB      0x00,0x0F,0x0C,0x0C,0x0C,0x0C,0x0F,0x00
        DB      0x0F,0x0C,0x0E,0x0E,0x0E,0x0E,0x0C,0x0F
        DB      0x0F,0x0C,0x0E,0x00,0x00,0x0E,0x0C,0x0F
        DB      0x0F,0x0C,0x0E,0x00,0x00,0x0E,0x0C,0x0F
        DB      0x0F,0x0C,0x0E,0x0E,0x0E,0x0E,0x0C,0x0F
        DB      0x00,0x0F,0x0C,0x0C,0x0C,0x0C,0x0F,0x00
        DB      0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00

test_bank_image_end:
        INCLUDE "p3d_lib.asm"
        INCLUDE "p3d_hal.asm"