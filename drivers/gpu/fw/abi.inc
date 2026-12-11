; === FILE: gpu/abi.inc ===
; Единый ABI каналов, банков оконных регистров, форматов и констант LX-GPU
;
; --- Назначение аппаратных каналов ---
;   CH0 : Таблицы и структуры (TableDesc, Viewport, Layer, Sprite, FrameDesc, Map, Text)
;   CH1 : Кадровый буфер приёмника (2D, PITCH1=320, окно отсечения Viewport, ALU/KEY)
;   CH2 : Графические ассеты (пиксели спрайтов, тайлсет, 1bpp шрифт, битмапы)
;   CH3 : Вспомогательный канал (третий вход для sh_math_stream и т.п.)
;
; --- Соглашение о регистрах (R0..R31) ---
;   R0          : сверхкороткий аккумулятор (не переживает CALL)
;   R1, R2      : аргументы arg0, arg1 библиотечных функций (math.inc)
;   R3, R4      : возврат res_lo, res_hi (или sin, cos) библиотечных функций
;   R5..R9      : рабочие регистры шейдера
;   R10..R13    : VP_XMIN, VP_XMAX, VP_YMIN, VP_YMAX (setup_viewport_ch1)
;   R14, R15    : VP_CAM_X, VP_CAM_Y (setup_viewport_ch1)
;   R16..R19    : рабочие регистры шейдера
;   R20..R25    : ARG_VP, ARG_TBL, ARG_FIRST, ARG_COUNT, ARG_PARAM, ARG_FLAGS (prologue_args)
;   R26, R27    : рабочие регистры шейдера
;   R28         : REG_RET_L2 — адрес возврата 2-го уровня (вложенные хелперы)
;   R29         : REG_RET_L1 — адрес возврата 1-го уровня (шейдеры слоев из sh_layers)
;   R30         : REG_FB_PAGE — страница кадрового буфера (fb_page)
;   R31         : REG_TBL_PAGE — страница таблиц (table_page, неприкосновенный!)

; --- Банки оконных регистров каналов (MOV BANK, #...) ---
BANK_POS:       .equ    0       ; XI, YI, XF, YF
BANK_STEP:      .equ    1       ; DXI, DYI, DXF, DYF
BANK_CLIP:      .equ    2       ; XMIN, YMIN, XMAX, YMAX
BANK_PEN:       .equ    3       ; B, KEY, ALU_CTL
BANK_SURF:      .equ    4       ; MODE_PAGE, PITCH

; --- Форматы поверхностей (MODE_PAGE) ---
SURF_16BPP_1D:  .equ    0x0000  ; FMT=0 (16 bpp), линейный
SURF_8BPP_1D:   .equ    0x0100  ; FMT=1 (8 bpp), линейный
SURF_1BPP_1D:   .equ    0x0400  ; FMT=4 (1 bpp), линейный
SURF_8BPP_2D:   .equ    0x1100  ; CLIP_ON (0x1000) | FMT=1 (8 bpp)

; --- Режимы пиксельного ALU (ALU_CTL) ---
ALU_COPY:       .equ    0x0000  ; PASS A, писать всегда
ALU_FILL_B:     .equ    0x0010  ; PASS B, писать всегда
ALU_KEY_A:      .equ    0x0800  ; PASS A, писать если A != KEY
ALU_KEY_B_NE:   .equ    0x0810  ; PASS B, писать если A != KEY (1bpp текст fg)
ALU_KEY_B_EQ:   .equ    0x0410  ; PASS B, писать если A == KEY (1bpp текст bg)

; --- Адреса GpuArgs в ROM ---
ROM_ARGS_BASE:  .equ    0x0FE0  ; table | viewport
ROM_ARGS_FIRST: .equ    0x0FE1  ; first | count
ROM_ARGS_PARAM: .equ    0x0FE2  ; param | flags
ROM_ARGS_PAGES: .equ    0x0FE3  ; fb_page | table_page
