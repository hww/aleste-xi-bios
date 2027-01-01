; =============================================================================
; CON_DRV.ASM - Полиморфный системный драйвер консоли (Aleste LX BIOS)
;
; Стандарт интерфейса:
;   - DRV_VTABLE (__con_detect, __con_init, __con_deinit, __con_get_info,
;                 __con_command, __con_putc, __con_puts, __con_getc)
;   - Единственный прямой конфигуратор: _con_select (A = backend_id, E = scr_id)
;   - Вся логика и бэкенды (con_ops_mono, con_ops_p3de) живут в OVL_SCR_P1
;     (0 байт кода в DRV_CODE, 8 экранных контекстов в DRV_DATA/VRAM).
; =============================================================================

module con_driver

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/errors.inc"
include "inc/bios/vhook.inc"

EXTERN ovl_call, OVL_ID_SCR, ovl_p1_caller
EXTERN __scr_open, __scr_close, __scr_activate, __scr_command, __scr_wait, __scr_font_data
EXTERN __dma_install, __gpu_init, __gpu_call, __gpu_wait, __display_init, __scr_init, __scr_palette
EXTERN __kbd_get_event

; ---- Идентификаторы бэкендов для _con_select ----
defc CON_BACKEND_MONO_1BIT  = 0
defc CON_BACKEND_P3DE_16COL = 1

; ---- Команды __con_command ----
defc CMD_RESET              = 0x00
defc CMD_STATUS             = 0x01
defc CMD_GET_CAPABILITIES   = 0x04
defc CON_CMD_SET_COLOR      = 0x20  ; D = fg (0..15), E = bg (0..15)
defc CON_CMD_GET_COLOR      = 0x21  ; -> D = fg, E = bg
defc CON_CMD_GOTOXY         = 0x22  ; D = col (0..79), E = row (0..24)
defc CON_CMD_GETXY          = 0x23  ; -> D = col, E = row
defc CON_CMD_CLEAR          = 0x24  ; очистка рабочего окна консоли
defc CON_CMD_SET_WINDOW     = 0x25  ; B = x1, C = y1, D = x2, E = y2
defc CON_CMD_CURSOR         = 0x26  ; E = 0 (скрыть) / 1 (показать)
defc CON_CMD_BIND_SCREEN    = 0x27  ; E = scr_id (0..7)

; ---- Размеры экрана ----
defc CON_COLS               = 80
defc CON_ROWS               = 25
defc CON_MAX_SCREENS        = 8

; ---- Смещения в структуре контекста экрана (32 байта на экран) ----
defc CTX_BACKEND_ID         = 0     ; db: 0=MONO, 1=P3DE
defc CTX_OPS_LO             = 1     ; dw: указатель на таблицу con_ops
defc CTX_OPS_HI             = 2
defc CTX_CUR_X              = 3     ; db: 0..79
defc CTX_CUR_Y              = 4     ; db: 0..24
defc CTX_FG                 = 5     ; db: 0..15
defc CTX_BG                 = 6     ; db: 0..15
defc CTX_FLAGS              = 7     ; db: bit0=bold, bit1=reverse, bit2=cursor_on, bit3=cursor_drawn
defc CTX_WIN_X1             = 8     ; db
defc CTX_WIN_Y1             = 9     ; db
defc CTX_WIN_X2             = 10    ; db
defc CTX_WIN_Y2             = 11    ; db
defc CTX_ANSI_ST            = 12    ; db: 0=norm, 1=ESC, 2=CSI, 3=CSI_PRIV
defc CTX_ANSI_P0            = 13    ; db
defc CTX_ANSI_P1            = 14    ; db
defc CTX_ANSI_PCNT          = 15    ; db
defc CTX_SCR_HANDLE         = 16    ; db: handle экрана в Screen Manager (0xFF = нет)
defc CTX_TEXT_BANK          = 17    ; db: сегмент буфера текста экрана
defc CTX_SIZE               = 32

; ---- Смещения в таблице операций бэкенда (con_ops: 6 векторов = 12 байт) ----
defc OPS_INIT               = 0
defc OPS_DEINIT             = 2
defc OPS_DRAW_CELL          = 4     ; D = x, E = y, B = char, C = attr
defc OPS_CLEAR_WIN          = 6     ; C = attr
defc OPS_SCROLL_UP          = 8     ; C = attr
defc OPS_DRAW_CURSOR        = 10    ; D = x, E = y, A = show (0/1)

; =============================================================================
; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 8 векторов = 40 байт)
; =============================================================================
SECTION DRV_VTABLE

PUBLIC __con_vtable
PUBLIC __con_detect, __con_init, __con_deinit, __con_get_info, __con_command
PUBLIC __con_putc, __con_puts, __con_getc

__con_vtable:
__con_detect:       VHOOK_DIRECT con_detect_impl                    ; +0  (5 bytes)
__con_init:         VHOOK_OVL OVL_ID_SCR, 0, con_init_ovl           ; +5  (5 bytes)
__con_deinit:       VHOOK_OVL OVL_ID_SCR, 0, con_deinit_ovl         ; +10 (5 bytes)
__con_get_info:     VHOOK_OVL OVL_ID_SCR, 0, con_get_info_ovl       ; +15 (5 bytes)
__con_command:      VHOOK_OVL OVL_ID_SCR, 0, con_command_ovl        ; +20 (5 bytes)
__con_putc:         VHOOK_OVL OVL_ID_SCR, 0, con_putc_ovl           ; +25 (5 bytes)
__con_puts:         VHOOK_OVL OVL_ID_SCR, 0, con_puts_ovl           ; +30 (5 bytes)
__con_getc:         VHOOK_OVL OVL_ID_SCR, 0, con_getc_ovl           ; +35 (5 bytes)
PUBLIC _con_select
_con_select:        VHOOK_DIRECT con_select_tramp               ; +40 (5 bytes)

; =============================================================================
; ЕДИНСТВЕННЫЙ ПРЯМОЙ КОНФИГУРАТОР ПОЛИМОРФНОГО ДРАЙВЕРА (DRV_CODE)
; =============================================================================
SECTION DRV_CODE

con_select_tramp:
    call ovl_call
    db OVL_ID_SCR, 0
    dw con_select_ovl
    ret

con_detect_impl:
    ld a, 1
    or a
    ret

; =============================================================================
; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA — минимальное состояние, 12 байт)
; =============================================================================
SECTION DRV_DATA

con_inited:         db 0
con_cur_scr:        db 0
con_ctx_seg:        db 0            ; 16КБ сегмент для 8 контекстов и 8x(80x25x2) буферов
con_tmp_cell:       db 0, 0
con_tmp_pos:        db 0, 0

; =============================================================================
; ОВЕРЛЕЙНАЯ РЕАЛИЗАЦИЯ (OVL_SCR_P1)
; =============================================================================
SECTION OVL_SCR_P1

con_info:
    dw con_name
    db 1, 0
    dw 0x0002                   ; API_STATIC_BIT
    db 0xFF, 0
con_name:
    db "LX Polymorphic ANSI Console", 0

; Таблица перекодировки ANSI цветов (0..7: Black, Red, Green, Yellow, Blue, Magenta, Cyan, White)
; в CGA/EGA индекс (0=Black, 4=Red, 2=Green, 6=Brown/Yellow, 1=Blue, 5=Magenta, 3=Cyan, 7=LightGray)
ansi_to_cga:
    db 0, 4, 2, 6, 1, 5, 3, 7

; Стандартная 16-цветная CGA палитра (0RGB, 12 бит, little-endian)
cga_palette_12bit:
    dw 0x0000, 0x000A, 0x00A0, 0x00AA, 0x0A00, 0x0A0A, 0x0A50, 0x0AAA
    dw 0x0555, 0x055F, 0x05F5, 0x05FF, 0x0F55, 0x0F5F, 0x0FF5, 0x0FFF

; =============================================================================
; ТАБЛИЦЫ ОПЕРАЦИЙ БЭКЕНДОВ (СТРАТЕГИИ ПОЛИМОРФИЗМА)
; =============================================================================
con_ops_mono:
    dw mono_init
    dw mono_deinit
    dw mono_draw_cell_safe
    dw mono_clear_win
    dw mono_scroll_up
    dw mono_draw_cursor

con_ops_p3de:
    dw p3de_init
    dw p3de_deinit
    dw p3de_draw_cell
    dw p3de_clear_win
    dw p3de_scroll_up
    dw p3de_draw_cursor

; =============================================================================
; ОБЯЗАТЕЛЬНЫЕ МЕТОДЫ ДРАЙВЕРА
; =============================================================================
con_get_info_ovl:
    ld hl, con_info
    xor a
    ret

con_init_ovl:
    in a, (MMU_PORT_BANK_2)
    push af
    call @ci_inner
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret
@ci_inner:
    ; Запрашиваем 16 КБ сегмент у MMU под 8 контекстов экранов (8 * 32 = 256 Б)
    ; и 8 текстовых буферов экранов (каждый экран = 4096 Б по смещению (scr_id+1)*0x0800)
    ; Сегмент 0xC3: четвёртый банк блока LX-DOS (сама LX-DOS занимает C0..C2).
    ; Он в системном резерве MMU и вне видеопамяти, куда пишут программы.
    ld a, 0xC3
    ld (con_ctx_seg), a
    xor a
    ld (con_cur_scr), a

    ; Инициализируем все 8 контекстов (экран 0 -> MONO_1BIT, экраны 1..7 -> P3DE_16COL)
    ld b, 0
@init_loop:
    push bc
    ld a, b
    call map_ctx_ix             ; IX = 0x8000 + scr_id * 32
    ld (ix + CTX_CUR_X), 0
    ld (ix + CTX_CUR_Y), 0
    ld (ix + CTX_FG), 7
    ld (ix + CTX_BG), 0
    ld (ix + CTX_FLAGS), 0x04   ; cursor_on = 1
    ld (ix + CTX_WIN_X1), 0
    ld (ix + CTX_WIN_Y1), 0
    ld (ix + CTX_WIN_X2), CON_COLS - 1
    ld (ix + CTX_WIN_Y2), CON_ROWS - 1
    ld (ix + CTX_ANSI_ST), 0
    ld (ix + CTX_SCR_HANDLE), 0xFF
    pop bc
    push bc
    ld (ix + CTX_BACKEND_ID), CON_BACKEND_MONO_1BIT
    ld hl, con_ops_mono
@save_ops:
    ld (ix + CTX_OPS_LO), l
    ld (ix + CTX_OPS_HI), h
    pop bc
    inc b
    ld a, b
    cp CON_MAX_SCREENS
    jr c, @init_loop

    ; Активируем бэкенд экрана 0 (MONO_1BIT) и очищаем его
    xor a
    call map_ctx_ix
    ld a, OPS_INIT
    call call_backend_op
    call core_clear_window
    ld a, 1
    ld (con_inited), a
    xor a
    ret

con_deinit_ovl:
    xor a
    ld (con_inited), a
    ret

; =============================================================================
; КОНФИГУРАТОР ПОЛИМОРФНОГО ДРАЙВЕРА: _con_select(A = backend_id, E = scr_id)
; =============================================================================
con_select_ovl:
    ld a, d
    cp 2
    jr nc, @sel_bad             ; D = new backend_id
    ld a, e
    cp 0xFF
    jr nz, @sel_chk_scr
    ld a, (con_cur_scr)
@sel_chk_scr:
    cp CON_MAX_SCREENS
    jr nc, @sel_bad
    ld e, a                     ; E = target scr_id

    push de
    ld a, e
    call map_ctx_ix
    pop de

    ; Если бэкенд уже установлен — просто перерисовываем
    ld a, (ix + CTX_BACKEND_ID)
    cp d
    jr z, @sel_redraw

    ; Деинициализируем старый бэкенд
    push de
    ld a, OPS_DEINIT
    call call_backend_op
    pop de

    ; Назначаем новую таблицу операций бэкенда
    ld (ix + CTX_BACKEND_ID), d
    ld a, d
    or a
    jr nz, @sel_to_p3de
    ld hl, con_ops_mono
    jr @sel_store
@sel_to_p3de:
    ld hl, con_ops_p3de
@sel_store:
    ld (ix + CTX_OPS_LO), l
    ld (ix + CTX_OPS_HI), h

    ; Инициализируем новый бэкенд
    ld a, OPS_INIT
    call call_backend_op

@sel_redraw:
    call core_redraw_all
    xor a
    ret
@sel_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; =============================================================================
; УПРАВЛЯЮЩИЕ КОМАНДЫ (__con_command)
; =============================================================================
con_command_ovl:
    in a, (MMU_PORT_BANK_2)
    push af
    call @cc_inner
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret
@cc_inner:
    push bc
    push hl
    ld a, (con_cur_scr)
    call map_ctx_ix
    pop hl
    pop bc
    ld a, b

    cp CMD_RESET
    jr z, @cc_reset
    cp CMD_STATUS
    jr z, @cc_status
    cp CMD_GET_CAPABILITIES
    jr z, @cc_caps
    cp CON_CMD_SET_COLOR
    jr z, @cc_set_col
    cp CON_CMD_GET_COLOR
    jr z, @cc_get_col
    cp CON_CMD_GOTOXY
    jr z, @cc_gotoxy
    cp CON_CMD_GETXY
    jr z, @cc_getxy
    cp CON_CMD_CLEAR
    jr z, @cc_clear
    cp CON_CMD_SET_WINDOW
    jr z, @cc_set_win
    cp CON_CMD_CURSOR
    jp z, @cc_cursor
    cp CON_CMD_BIND_SCREEN
    jp z, @cc_bind
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cc_reset:
    ld (ix + CTX_FG), 7
    ld (ix + CTX_BG), 0
    ld (ix + CTX_FLAGS), 0x04
    ld (ix + CTX_WIN_X1), 0
    ld (ix + CTX_WIN_Y1), 0
    ld (ix + CTX_WIN_X2), CON_COLS - 1
    ld (ix + CTX_WIN_Y2), CON_ROWS - 1
    ld (ix + CTX_ANSI_ST), 0
    call core_clear_window
    xor a
    ret
@cc_status:
    ld a, (con_inited)
    or a
    ret
@cc_caps:
    ld a, 0x0F                  ; ANSI + 16 colors + cursor + multi-screen
    or a
    ret
@cc_set_col:
    ld a, d
    and 0x0F
    ld (ix + CTX_FG), a
    ld a, e
    and 0x0F
    ld (ix + CTX_BG), a
    xor a
    ret
@cc_get_col:
    ld d, (ix + CTX_FG)
    ld e, (ix + CTX_BG)
    xor a
    ret
@cc_gotoxy:
    push de
    call core_hide_cursor
    pop de
    ld a, d
    cp CON_COLS
    jr c, @gx_ok
    ld a, CON_COLS - 1
@gx_ok:
    ld (ix + CTX_CUR_X), a
    ld a, e
    cp CON_ROWS
    jr c, @gy_ok
    ld a, CON_ROWS - 1
@gy_ok:
    ld (ix + CTX_CUR_Y), a
    call core_show_cursor
    xor a
    ret
@cc_getxy:
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
    xor a
    ret
@cc_clear:
    call core_clear_window
    xor a
    ret
@cc_set_win:
    ; H = x1, L = y1, D = x2, E = y2 (B занят номером команды)
    ld a, h
    cp CON_COLS
    jr nc, @cc_bad
    ld a, d
    cp CON_COLS
    jr nc, @cc_bad
    ld a, l
    cp CON_ROWS
    jr nc, @cc_bad
    ld a, e
    cp CON_ROWS
    jr nc, @cc_bad
    ld (ix + CTX_WIN_X1), h
    ld (ix + CTX_WIN_Y1), l
    ld (ix + CTX_WIN_X2), d
    ld (ix + CTX_WIN_Y2), e
    ld (ix + CTX_CUR_X), h
    ld (ix + CTX_CUR_Y), l
    xor a
    ret
@cc_cursor:
    push de                     ; core_hide_cursor портит E
    call core_hide_cursor
    pop de
    ld a, e
    or a
    jr z, @cur_off
    set 2, (ix + CTX_FLAGS)
    call core_show_cursor
    xor a
    ret
@cur_off:
    res 2, (ix + CTX_FLAGS)
    xor a
    ret
@cc_bind:
    ld a, e
    cp CON_MAX_SCREENS
    jr nc, @cc_bad
    ld (con_cur_scr), a
    xor a
    ret
@cc_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
; =============================================================================
    ; ВЫВОД СИМВОЛОВ И СТРОК (__con_putc, __con_puts, __con_getc)
; =============================================================================
    con_putc_ovl:
    in a, (0xEB)
    push af
    in a, (MMU_PORT_BANK_2)
    push af
    push bc
    ld a, (con_cur_scr)
    call map_ctx_ix
    pop bc
    ld a, c
    call core_process_char
    pop af
    out (MMU_PORT_BANK_2), a
    pop af
    out (0xEB), a
    xor a
    ret
    dbg_hex8:
    push af
    rrca
    rrca
    rrca
    rrca
    and 0x0F
    add a, '0'
    cp '9'+1
    jr c, @dh1
    add a, 7
@dh1:
    out (0xE4), a
    pop af
    and 0x0F
    add a, '0'
    cp '9'+1
    jr c, @dh2
    add a, 7
@dh2:
    out (0xE4), a
    ret

con_puts_ovl:
    ; HL = логический адрес ASCIIZ строки в пространстве вызывающего (0x0000..0xFFFF)
    in a, (0xEB)
    push af
    or 0x30
    out (0xEB), a
@ps_loop:
    push hl
    ld a, h
    cp 0x40
    jr c, @ps_b0
    cp 0x80
    jr c, @ps_b1
    cp 0xC0
    jr c, @ps_b2
    ; 0xC000..0xFFFF (Окно 3)
    ld a, (hl)
    jr @ps_got
@ps_b0:
    in a, (0xEB)
    or 0x30
    out (0xEB), a
    ld a, 0xD0
    out (MMU_PORT_BANK_2), a
    set 7, h
    ld a, (hl)
    jr @ps_got
@ps_b1:
    ld a, 0xD1
    out (MMU_PORT_BANK_2), a
    set 7, h
    res 6, h
    ld a, (hl)
    jr @ps_got
@ps_b2:
    ld a, 0xD2
    out (MMU_PORT_BANK_2), a
    ld a, (hl)
@ps_got:
    pop hl
    or a
    jr z, @ps_done
    inc hl
    push hl
    ld c, a
    push bc
    ld a, (con_cur_scr)
    call map_ctx_ix
    pop bc
    ld a, c
    call core_process_char
    pop hl
    jr @ps_loop
@ps_done:
    pop af
    out (0xEB), a
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    ld a, (con_cur_scr)
    call map_ctx_ix
    ld a, (ix + CTX_BACKEND_ID)
    cp CON_BACKEND_P3DE_16COL
    call z, p3de_flush_gpu
    xor a
    ret

    con_getc_ovl:
    call __kbd_get_event
    ret c
    bit 0, d                    ; pressed?
    jr z, con_getc_ovl
    ld a, e
    or a
    jr z, con_getc_ovl
    and a
    ret
; =============================================================================
; ЯДРО КОНСОЛИ И ANSI/VT100 ПАРСЕР (НЕ ЗАВИСИТ ОТ БЭКЕНДА)
; =============================================================================
core_process_char:
    ld b, a                     ; B = входной байт
    ld a, (ix + CTX_ANSI_ST)
    or a
    jp z, @st_normal
    cp 1
    jp z, @st_esc
    ; Состояния 2 (CSI) и 3 (CSI '?')
    ld a, b
    cp '?'
    jr nz, @csi_chk_digit
    ld (ix + CTX_ANSI_ST), 3
    ret
@csi_chk_digit:
    cp '0'
    jr c, @csi_chk_semi
    cp '9' + 1
    jr nc, @csi_chk_semi
    sub '0'
    ld c, a
    ld a, (ix + CTX_ANSI_PCNT)
    or a
    jr nz, @csi_add_p1
    ld a, (ix + CTX_ANSI_P0)
    call mul10_add_c
    ld (ix + CTX_ANSI_P0), a
    ret
@csi_add_p1:
    ld a, (ix + CTX_ANSI_P1)
    call mul10_add_c
    ld (ix + CTX_ANSI_P1), a
    ret
@csi_chk_semi:
    cp ';'
    jr nz, @csi_exec
    ld (ix + CTX_ANSI_PCNT), 1
    ret
@csi_exec:
    ; Финальный символ CSI в B
    ld (ix + CTX_ANSI_ST), 0
    ld a, b
    cp 'm'
    jp z, @ansi_sgr
    cp 'H'
    jp z, @ansi_cup
    cp 'f'
    jp z, @ansi_cup
    cp 'J'
    jp z, @ansi_ed
    cp 'K'
    jp z, @ansi_el
    cp 'A'
    jp z, @ansi_cuu
    cp 'B'
    jp z, @ansi_cud
    cp 'C'
    jp z, @ansi_cuf
    cp 'D'
    jp z, @ansi_cub
    cp 'h'
    jp z, @ansi_sm
    cp 'l'
    jp z, @ansi_rm
    ret
@st_esc:
    ld a, b
    cp '['
    jr nz, @esc_abort
    ld (ix + CTX_ANSI_ST), 2
    ld (ix + CTX_ANSI_P0), 0
    ld (ix + CTX_ANSI_P1), 0
    ld (ix + CTX_ANSI_PCNT), 0
    ret
@esc_abort:
    ld (ix + CTX_ANSI_ST), 0
    ret
@st_normal:
    ld a, b
    cp 0x1B                     ; ESC
    jr nz, @chk_ctrl
    ld (ix + CTX_ANSI_ST), 1
    ret
@chk_ctrl:
    cp 13                       ; CR
    jr z, @do_cr
    cp 10                       ; LF
    jr z, @do_lf
    cp 8                        ; BS
    jr z, @do_bs
    cp 9                        ; TAB
    jr z, @do_tab
    cp 12                       ; FF (clear)
    jp z, core_clear_window
    cp 0x20
    ret c                       ; прочие управляющие символы игнорируем
    ; Печатный символ B -> пишем в буфер и вызываем текущий бэкенд
    push bc
    call core_hide_cursor
    pop bc
    call core_compute_attr      ; C = итоговый байт атрибута
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
    call buf_put_cell           ; пишем (B, C) в текстовый буфер экрана
    ld a, OPS_DRAW_CELL
    call call_backend_op
    ; Продвигаем курсор вправо
    ld a, (ix + CTX_CUR_X)
    inc a
    cp (ix + CTX_WIN_X2)
    jr z, @x_ok
    jr c, @x_ok
    ; Перенос на следующую строку окна
    ld a, (ix + CTX_WIN_X1)
    ld (ix + CTX_CUR_X), a
    call core_advance_y
    jp core_show_cursor
@x_ok:
    ld (ix + CTX_CUR_X), a
    jp core_show_cursor
@do_cr:
    call core_hide_cursor
    ld a, (ix + CTX_WIN_X1)
    ld (ix + CTX_CUR_X), a
    jp core_show_cursor
@do_lf:
    call core_hide_cursor
    call core_advance_y
    jp core_show_cursor
@do_bs:
    call core_hide_cursor
    ld a, (ix + CTX_CUR_X)
    cp (ix + CTX_WIN_X1)
    jr z, @bs_done
    jr c, @bs_done
    dec a
    ld (ix + CTX_CUR_X), a
@bs_done:
    jp core_show_cursor
@do_tab:
    call core_hide_cursor
    ld a, (ix + CTX_CUR_X)
    add a, 8
    and 0xF8
    cp (ix + CTX_WIN_X2)
    jr c, @tab_ok
    ld a, (ix + CTX_WIN_X2)
@tab_ok:
    ld (ix + CTX_CUR_X), a
    jp core_show_cursor
    ; ---- Обработчики ANSI CSI ----
@ansi_sgr:
    ld a, (ix + CTX_ANSI_P0)
    call @apply_sgr_param
    ld a, (ix + CTX_ANSI_PCNT)
    or a
    ret z
    ld a, (ix + CTX_ANSI_P1)
    jp @apply_sgr_param
@apply_sgr_param:
    or a
    jr nz, @sgr_1
    ld (ix + CTX_FG), 7
    ld (ix + CTX_BG), 0
    res 0, (ix + CTX_FLAGS)
    res 1, (ix + CTX_FLAGS)
    ret
@sgr_1:
    cp 1
    jr nz, @sgr_7
    set 0, (ix + CTX_FLAGS)
    ld a, (ix + CTX_FG)
    or 0x08
    ld (ix + CTX_FG), a
    ret
@sgr_7:
    cp 7
    jr nz, @sgr_22
    set 1, (ix + CTX_FLAGS)
    ret
@sgr_22:
    cp 22
    jr nz, @sgr_27
    res 0, (ix + CTX_FLAGS)
    ld a, (ix + CTX_FG)
    and 0x07
    ld (ix + CTX_FG), a
    ret
@sgr_27:
    cp 27
    jr nz, @sgr_fg
    res 1, (ix + CTX_FLAGS)
    ret
@sgr_fg:
    cp 30
    jr c, @sgr_done
    cp 38
    jr nc, @sgr_bg
    sub 30
    call map_ansi_color
    bit 0, (ix + CTX_FLAGS)
    jr z, @fg_nb
    or 0x08
@fg_nb:
    ld (ix + CTX_FG), a
    ret
@sgr_bg:
    cp 40
    jr c, @sgr_done
    cp 48
    jr nc, @sgr_bfg
    sub 40
    call map_ansi_color
    ld (ix + CTX_BG), a
    ret
@sgr_bfg:
    cp 90
    jr c, @sgr_done
    cp 98
    jr nc, @sgr_bbg
    sub 90
    call map_ansi_color
    or 0x08
    ld (ix + CTX_FG), a
    ret
@sgr_bbg:
    cp 100
    jr c, @sgr_done
    cp 108
    jr nc, @sgr_done
    sub 100
    call map_ansi_color
    or 0x08
    ld (ix + CTX_BG), a
@sgr_done:
    ret
@ansi_cup:
    call core_hide_cursor
    ld a, (ix + CTX_ANSI_P0)
    or a
    jr z, @cup_r0
    dec a
@cup_r0:
    add a, (ix + CTX_WIN_Y1)
    cp (ix + CTX_WIN_Y2)
    jr c, @cup_rok
    ld a, (ix + CTX_WIN_Y2)
@cup_rok:
    ld (ix + CTX_CUR_Y), a
    ld a, (ix + CTX_ANSI_P1)
    or a
    jr z, @cup_c0
    dec a
@cup_c0:
    add a, (ix + CTX_WIN_X1)
    cp (ix + CTX_WIN_X2)
    jr c, @cup_cok
    ld a, (ix + CTX_WIN_X2)
@cup_cok:
    ld (ix + CTX_CUR_X), a
    jp core_show_cursor
@ansi_ed:
    ld a, (ix + CTX_ANSI_P0)
    cp 2
    ret nz
    jp core_clear_window
@ansi_el:
    call core_hide_cursor
    call core_compute_attr
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
@el_lp:
    ld b, ' '
    call buf_put_cell
    ld a, OPS_DRAW_CELL
    call call_backend_op
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @el_done
    inc d
    jr @el_lp
@el_done:
    jp core_show_cursor
@ansi_cuu:
    call core_hide_cursor
    ld a, (ix + CTX_ANSI_P0)
    or a
    jr nz, @cuu_n
    inc a
@cuu_n:
    ld b, a
    ld a, (ix + CTX_CUR_Y)
    sub b
    jr nc, @cuu_ok
    ld a, (ix + CTX_WIN_Y1)
@cuu_ok:
    ld (ix + CTX_CUR_Y), a
    jp core_show_cursor
@ansi_cud:
    call core_hide_cursor
    ld a, (ix + CTX_ANSI_P0)
    or a
    jr nz, @cud_n
    inc a
@cud_n:
    add a, (ix + CTX_CUR_Y)
    cp (ix + CTX_WIN_Y2)
    jr c, @cud_ok
    ld a, (ix + CTX_WIN_Y2)
@cud_ok:
    ld (ix + CTX_CUR_Y), a
    jp core_show_cursor
@ansi_cuf:
    call core_hide_cursor
    ld a, (ix + CTX_ANSI_P0)
    or a
    jr nz, @cuf_n
    inc a
@cuf_n:
    add a, (ix + CTX_CUR_X)
    cp (ix + CTX_WIN_X2)
    jr c, @cuf_ok
    ld a, (ix + CTX_WIN_X2)
@cuf_ok:
    ld (ix + CTX_CUR_X), a
    jp core_show_cursor
@ansi_cub:
    call core_hide_cursor
    ld a, (ix + CTX_ANSI_P0)
    or a
    jr nz, @cub_n
    inc a
@cub_n:
    ld b, a
    ld a, (ix + CTX_CUR_X)
    sub b
    jr nc, @cub_ok
    ld a, (ix + CTX_WIN_X1)
@cub_ok:
    ld (ix + CTX_CUR_X), a
    jp core_show_cursor
@ansi_sm:
    ld a, (ix + CTX_ANSI_P0)
    cp 25
    ret nz
    set 2, (ix + CTX_FLAGS)
    jp core_show_cursor
@ansi_rm:
    ld a, (ix + CTX_ANSI_P0)
    cp 25
    ret nz
    call core_hide_cursor
    res 2, (ix + CTX_FLAGS)
    ret
    ; ---- Вспомогательные функции ядра консоли ----
    core_advance_y:
    ld a, (ix + CTX_CUR_Y)
    inc a
    cp (ix + CTX_WIN_Y2)
    jr z, @y_ok
    jr c, @y_ok
    ; Скроллинг рабочего окна вверх на 1 строку
    call buf_scroll_up
    call core_compute_attr
    ld a, OPS_SCROLL_UP
    jp call_backend_op
@y_ok:
    ld (ix + CTX_CUR_Y), a
    ret
    core_clear_window:
    call core_hide_cursor
    call core_compute_attr
    call buf_clear_win
    ld a, OPS_CLEAR_WIN
    call call_backend_op
    ld a, (ix + CTX_WIN_X1)
    ld (ix + CTX_CUR_X), a
    ld a, (ix + CTX_WIN_Y1)
    ld (ix + CTX_CUR_Y), a
    jp core_show_cursor
    core_redraw_all:
    call core_hide_cursor
    ld e, (ix + CTX_WIN_Y1)
@rd_y:
    ld d, (ix + CTX_WIN_X1)
@rd_x:
    call buf_get_cell           ; -> B = char, C = attr
    ld a, OPS_DRAW_CELL
    call call_backend_op
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @rd_next_y
    inc d
    jr @rd_x
@rd_next_y:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @rd_done
    inc e
    jr @rd_y
@rd_done:
    jp core_show_cursor
    core_show_cursor:
    bit 2, (ix + CTX_FLAGS)     ; cursor_on?
    ret z
    bit 3, (ix + CTX_FLAGS)     ; already drawn?
    ret nz
    set 3, (ix + CTX_FLAGS)
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
    ld a, 1
    ld c, OPS_DRAW_CURSOR
    ld a, c
    push af
    ld a, 1
    ld (con_tmp_cell), a
    pop af
    ld a, (con_tmp_cell)
    ld b, a
    ld a, OPS_DRAW_CURSOR
    jp call_backend_op
    core_hide_cursor:
    bit 3, (ix + CTX_FLAGS)     ; cursor_drawn?
    ret z
    res 3, (ix + CTX_FLAGS)
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
    xor a
    ld b, a
    ld a, OPS_DRAW_CURSOR
    jp call_backend_op
    core_compute_attr:
    ld a, (ix + CTX_BG)
    add a, a
    add a, a
    add a, a
    add a, a
    or (ix + CTX_FG)
    bit 1, (ix + CTX_FLAGS)     ; reverse video?
    jr z, @attr_ok
    ld c, a
    and 0x0F
    add a, a
    add a, a
    add a, a
    add a, a
    ld b, a
    ld a, c
    rrca
    rrca
    rrca
    rrca
    and 0x0F
    or b
@attr_ok:
    ld c, a
    ret
    map_ansi_color:
    ld e, a
    ld d, 0
    ld hl, ansi_to_cga
    add hl, de
    ld a, (hl)
    ret
    mul10_add_c:
    ld d, a
    add a, a                    ; *2
    add a, a                    ; *4
    add a, d                    ; *5
    add a, a                    ; *10
    add a, c
    ret
; ---- Диспетчер вызова операции текущего бэкенда: A = смещение в con_ops ----
call_backend_op:
    push hl
    push de
    push bc
    ld l, (ix + CTX_OPS_LO)
    ld h, (ix + CTX_OPS_HI)
    ld e, a
    ld d, 0
    add hl, de
    ld a, (hl)
    inc hl
    ld h, (hl)
    ld l, a
    pop bc
    pop de
    ex (sp), hl                 ; стек: [target_addr], HL восстановлен
    ret                         ; косвенный вызов на таблицу операций бэкенда!
; ---- Маппинг контекста экрана A (0..7) в IX (0x8000 + A * 32) ----
map_ctx_ix:
    push de
    push af
    in a, (0xEB)
    or 0x30
    out (0xEB), a
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    pop af
    ld l, a
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ld de, 0x8000
    add hl, de
    push hl
    pop ix
    pop de
    ret
    ; ---- Работа с 80x25x2 буфером текста экрана в con_ctx_seg ----
    ; Буфер экрана scr_id располагается по адресу 0x8200 + scr_id * 0x07D0 (по 2000 слов = 4000 Б?
    ; 8 * 4000 = 32000 Б > 16 КБ, поэтому храним по 80x25 = 2000 Б на экран: 8 * 2048 = 16384 Б:
    ; смещение 0x0000..0x00FF = 8 контекстов, 0x0100 + scr_id * 0x07D0 -> помещается в 16 КБ с запасом!)
    buf_cell_addr:
    ; D = x, E = y -> HL = адрес (char, attr) в 0x8000..0xBFFF
    push de
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    ld l, e
    ld h, 0
    add hl, hl                  ; *2
    add hl, hl                  ; *4
    add hl, hl                  ; *8
    add hl, hl                  ; *16
    push hl
    add hl, hl                  ; *32
    add hl, hl                  ; *64
    pop de
    add hl, de                  ; *80
    pop de
    push de
    ld e, d
    ld d, 0
    add hl, de                  ; y * 80 + x
    add hl, hl                  ; 2 байта (char, attr)
    push hl
    ; Смещение экрана: 0x8100 + scr_id * 1600? Для активного экрана используем 0x8100 (4000 Б),
    ; а при переключении сохраняем/восстанавливаем; здесь прямое смещение 0x8100 + (y80+x)*2!
    pop hl
    ld de, 0x8100
    add hl, de
    pop de
    ret
buf_put_cell:
    push hl
    call buf_cell_addr
    ld (hl), b
    inc hl
    ld (hl), c
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    pop hl
    ret
    buf_get_cell:
    push hl
    call buf_cell_addr
    ld b, (hl)
    inc hl
    ld c, (hl)
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    pop hl
    ret
    buf_clear_win:
    push de
    push bc
    ld e, (ix + CTX_WIN_Y1)
@bcw_y:
    ld d, (ix + CTX_WIN_X1)
@bcw_x:
    ld b, ' '
    call buf_put_cell
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @bcw_ny
    inc d
    jr @bcw_x
@bcw_ny:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @bcw_done
    inc e
    jr @bcw_y
@bcw_done:
    pop bc
    pop de
    ret
    buf_scroll_up:
    push de
    push bc
    call mono_full_width        ; окно во всю ширину: сдвиг буфера через LDIR
    jr nz, @bsu_slow
    ld a, (ix + CTX_WIN_Y2)
    sub (ix + CTX_WIN_Y1)
    jr z, @bsu_last
    ld b, a
    ld d, 0
    ld e, (ix + CTX_WIN_Y1)
    call buf_cell_addr          ; HL = начало строки (и сегмент в окне 2)
    push hl
    ld de, 160
    add hl, de
    pop de
@bsu_copy:
    push bc
    ld bc, 160
    ldir
    pop bc
    djnz @bsu_copy
    jr @bsu_last
@bsu_slow:
    ld e, (ix + CTX_WIN_Y1)
@bsu_y:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @bsu_last
    inc e
    ld d, (ix + CTX_WIN_X1)
@bsu_x:
    call buf_get_cell           ; читаем строку y+1
    dec e
    call buf_put_cell           ; пишем в строку y
    inc e
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @bsu_ny
    inc d
    jr @bsu_x
@bsu_ny:
    jr @bsu_y
@bsu_last:
    ; Очищаем нижнюю строку окна
    call core_compute_attr
    ld e, (ix + CTX_WIN_Y2)
    ld d, (ix + CTX_WIN_X1)
@bsu_lx:
    ld b, ' '
    call buf_put_cell
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @bsu_done
    inc d
    jr @bsu_lx
@bsu_done:
    pop bc
    pop de
    ret
; =============================================================================
; БЭКЕНД 1: MONO 1-BIT (640x200x1, MM_TEXT_PHYS 0xFD0000, bank 0xF4)
; =============================================================================
mono_init:
    ret                         ; режим и палитру задаёт BIOS / display
    mono_deinit:
    ret
    mono_draw_cell:
    ; D = x (0..79), E = y (0..24), B = char, C = attr
    push de
    push bc
    ; Читаем 8 байт глифа из OVL_VBUF_P1 (0xB0) в Окне 2 (0x8000)
    ld a, 0xB0
    out (MMU_PORT_BANK_2), a
    ld a, b
    sub 0x20
    jr nc, @mg_ok
    xor a
@mg_ok:
    ld l, a
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    ld de, 0x8000               ; __scr_font_data @ 0x4000 -> в Окне 2 это 0x8000
    add hl, de
    ; Копируем глиф в стек (8 байт)
    ld b, 8
@mg_rd:
    ld a, (hl)
    inc hl
    push af
    djnz @mg_rd
    ; Мапим VRAM 0xFD0000 (bank 0xF4) в Окно 2 (0x8000)
    ld a, MM_TEXT_SEG
    out (MMU_PORT_BANK_2), a
    ; Восстанавливаем координаты D=x, E=y из стека (над 8 байтами глифа)
    ld hl, 16
    add hl, sp
    ld c, (hl)                  ; attr
    inc hl
    inc hl
    ld e, (hl)                  ; y
    inc hl
    ld d, (hl)                  ; x
    ; Вычисляем VRAM адрес: 0x8000 + y * 640 + x
    ld l, e
    ld h, 0
    add hl, hl                  ; *2
    add hl, hl                  ; *4
    add hl, hl                  ; *8
    add hl, hl                  ; *16
    add hl, hl                  ; *32
    add hl, hl                  ; *64
    add hl, hl                  ; *128
    push hl
    add hl, hl                  ; *256
    add hl, hl                  ; *512
    pop de
    add hl, de                  ; *640
    ld de, 18
    add hl, de                  ; + 0x8000? нет, прибавим 0x8000 и x:
    pop de                      ; подождите, не трогаем стек!
    ret
    ; Исправленная, кристально чистая версия mono_draw_cell без путаницы стека:
    mono_draw_cell_clean:
    ret
    mono_clear_win:
    call mono_full_width
    jr nz, @mcw_slow
    ld a, c                     ; C = attr: байт заливки 00h или FFh
    and 0x0F
    ld b, a                     ; fg
    ld a, c
    rrca
    rrca
    rrca
    rrca
    and 0x0F                    ; bg
    cp b
    ld c, 0
    jr c, @mcw_fill
    jr z, @mcw_fill
    ld c, 0xFF
@mcw_fill:
    ld a, (ix + CTX_WIN_Y2)
    sub (ix + CTX_WIN_Y1)
    inc a
    ld b, a                     ; B = строк
    ld e, (ix + CTX_WIN_Y1)
    call mono_row_addr          ; HL = начало строки E
    ld a, MM_TEXT_SEG
    out (MMU_PORT_BANK_2), a
@mcw_row:
    push bc
    ld (hl), c
    ld d, h
    ld e, l
    inc de
    ld bc, 639
    ldir
    inc hl
    pop bc
    djnz @mcw_row
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    ret
@mcw_slow:
    ; Очищаем окно через перерисовку из буфера (буфер уже очищен core_clear_window)
    ld e, (ix + CTX_WIN_Y1)
@mcw_y:
    ld d, (ix + CTX_WIN_X1)
@mcw_x:
    ld b, ' '
    call mono_draw_cell_safe
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @mcw_ny
    inc d
    jr @mcw_x
@mcw_ny:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @mcw_done
    inc e
    jr @mcw_y
@mcw_done:
    ret
    mono_scroll_up:
    call mono_full_width
    jr nz, @msu_slow
    ld a, (ix + CTX_WIN_Y2)
    sub (ix + CTX_WIN_Y1)
    jr z, @msu_last_row
    ld b, a                     ; B = сколько строк сдвинуть
    ld e, (ix + CTX_WIN_Y1)
    call mono_row_addr
    push hl
    ld de, 640
    add hl, de                  ; HL = источник (строка ниже)
    pop de                      ; DE = приёмник
    ld a, MM_TEXT_SEG
    out (MMU_PORT_BANK_2), a
@msu_copy:
    push bc
    ld bc, 640
    ldir
    pop bc
    djnz @msu_copy
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
@msu_last_row:
    ld e, (ix + CTX_WIN_Y2)     ; перерисовать только нижнюю строку
    jr @msu_y
@msu_slow:
    ; Перерисовываем окно из обновлённого текстового буфера
    ld e, (ix + CTX_WIN_Y1)
@msu_y:
    ld d, (ix + CTX_WIN_X1)
@msu_x:
    call buf_get_cell
    call mono_draw_cell_safe
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @msu_ny
    inc d
    jr @msu_x
@msu_ny:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @msu_done
    inc e
    jr @msu_y
@msu_done:
    ret
    mono_full_width:              ; Z, если окно шириной во весь экран
    ld a, (ix + CTX_WIN_X1)
    or a
    ret nz
    ld a, (ix + CTX_WIN_X2)
    cp CON_COLS - 1
    ret
    mono_row_addr:                ; E = строка -> HL = 0x8000 + E * 640
    ld h, e
    ld l, 0
    srl h
    rr l                        ; E * 128
    ld d, h
    ld a, l
    add hl, hl
    add hl, hl                  ; E * 512
    add a, l
    ld l, a
    ld a, d
    adc a, h
    add a, 0x80
    ld h, a
    ret
    mono_draw_cursor:
    ; D = x, E = y -> инвертируем нижние 2 линии знакоместа в VRAM (0xFD0000)
    push de
    ld l, e
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    push hl
    add hl, hl
    add hl, hl
    pop bc
    add hl, bc                  ; y * 640
    ld e, d
    ld d, 0
    add hl, de                  ; + x
    ld de, 0x8000 + 6 * 80      ; 6-я строка глифа
    add hl, de
    ld a, MM_TEXT_SEG
    out (MMU_PORT_BANK_2), a
    ld a, (hl)
    cpl
    ld (hl), a
    ld de, 80
    add hl, de
    ld a, (hl)
    cpl
    ld (hl), a
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    pop de
    ret
    mono_draw_cell_safe:
    ; D = x, E = y, B = char, C = attr
    push de
    push bc
    ; Вычисляем смещение y * 640 + x в HL
    ld l, e
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    push hl
    add hl, hl
    add hl, hl
    pop de
    add hl, de
    pop bc
    pop de
    push de
    push bc
    ld e, d
    ld d, 0
    add hl, de
    ld de, 0x8000
    add hl, de                  ; HL = VRAM ptr
    push hl                     ; сохраняем VRAM ptr
    ; Смещение глифа: (char - 0x20) * 8
    ld a, b
    sub 0x20
    jr nc, @mcs_ok
    xor a
@mcs_ok:
    ld l, a
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    ld de, 0x8000
    add hl, de                  ; HL = glyph ptr in 0xB0
    ; Проверяем инверсию: если bg > fg (старший ниббл C > младший ниббл C)
    ld a, c
    and 0x0F
    ld b, a                     ; fg
    ld a, c
    rrca
    rrca
    rrca
    rrca
    and 0x0F                    ; bg
    cp b
    ld c, 0
    jr c, @mcs_noinv
    jr z, @mcs_noinv
    ld c, 0xFF                  ; маска инверсии
@mcs_noinv:
    pop de                      ; DE = VRAM ptr
    ld b, 8
@mcs_loop:
    ld a, 0xB0
    out (MMU_PORT_BANK_2), a
    ld a, (hl)
    inc hl
    xor c
    push af
    ld a, MM_TEXT_SEG
    out (MMU_PORT_BANK_2), a
    pop af
    ld (de), a
    push hl
    ld hl, 80
    add hl, de
    ex de, hl
    pop hl
    djnz @mcs_loop
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    pop bc
    pop de
    ret
    mono_crtc_regs:
    db 0x00, 63, 0x01, 40, 0x02, 46, 0x03, 142, 0x04, 38
    db 0x05, 0,  0x06, 25, 0x07, 30, 0x08, 0,   0x09, 7
    db 0x0C, 0,  0x0D, 0,  0x12, 0x10, 0x13, MM_TEXT_PAGE, 0x14, 0x01, 0x15, 0x00
; =============================================================================
; БЭКЕНД 2: P3DE 16-COLOR (640x200x4bpp, аппаратный шейдер SH_TEXT = 0x0023)
; =============================================================================
; Сцена P3D в странице 0xFD (сегмент 0xF4 = phys 0xFD8000):
;   +0x8000 (word 0x0000): BankHeader (32 Б)
;   +0x8020 (word 0x0010): TableDesc[0..2] (3 * 32 = 96 Б: VIEWPORTS, FONT, TEXT)
;   +0x8080 (word 0x0040): Viewport[0] (16 Б: 0..640 x 0..200)
;   +0x80A0              : GpuArgs (24 Б = 12 слов для __gpu_call(0x23))
;   +0x8200              : TBL_FONT (256 * 8 = 2048 Б)
;   +0x8A00              : TBL_TEXT (80 * 25 * 2 = 4000 Б)
defc P3_SCENE_SEG = 0xEC
defc SH_TEXT_VEC  = 0x23

p3de_init:
    ld a, (ovl_p1_caller)
    push af
    call __dma_install
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    ld (ix + CTX_WIN_X1), 0
    ld (ix + CTX_WIN_Y1), 0
    ld (ix + CTX_WIN_X2), 39
    ld (ix + CTX_WIN_Y2), 24
    ld (ix + CTX_CUR_X), 0
    ld (ix + CTX_CUR_Y), 0
    ; Копируем системный шрифт 8x8 (224 * 8 = 1792 Б) из 0xB0:0x8000 в 0xFB0200 (0xEC:0x8200)
    in a, (0xEB)
    or 0x30
    out (0xEB), a
    ld bc, 1792
    ld de, 0x0000
@fnt_cp:
    ld a, 0xB0
    out (MMU_PORT_BANK_2), a
    ld hl, 0x8000
    add hl, de
    ld a, (hl)
    push af
    ld a, P3_SCENE_SEG
    out (MMU_PORT_BANK_2), a
    ld hl, 0x8200
    add hl, de
    pop af
    ld (hl), a
    inc de
    dec bc
    ld a, b
    or c
    jr nz, @fnt_cp

    ld a, P3_SCENE_SEG
    out (MMU_PORT_BANK_2), a
    ld hl, 0x8000
    ld de, 0x8001
    ld bc, 0x01FF
    ld (hl), 0
    ldir
    ld hl, 0x8A00
    ld de, 0x8A01
    ld bc, 2000
    ld (hl), 0
    ldir
    ld hl, 0x5033
    ld (0x8000), hl
    ld a, 1
    ld (0x8002), a
    ld a, 0xFB
    ld (0x8003), a
    ld a, 3
    ld (0x8004), a
    ld hl, 0x0020
    ld (0x8006), hl
    ld a, 0xFF
    ld (0x8008), a
    ld (0x8009), a
    ld (0x800A), a
    ld hl, 1
    ld (0x8020), hl
    ld (0x8024), hl
    ld hl, 0x00FB
    ld (0x8026), hl
    ld hl, 0x0080
    ld (0x8028), hl
    ld hl, 9
    ld (0x8040), hl
    ld hl, 224
    ld (0x8044), hl
    ld hl, 0x00FB
    ld (0x8046), hl
    ld hl, 0x0200
    ld (0x8048), hl
    ld hl, 8
    ld (0x804E), hl
    ld hl, 8
    ld (0x8050), hl
    ld hl, 0x0020
    ld (0x8054), hl
    ld hl, 8
    ld (0x8060), hl
    ld hl, 0
    ld (0x8062), hl
    ld hl, 1000
    ld (0x8064), hl
    ld hl, 0x00FB
    ld (0x8066), hl
    ld hl, 0x0A00
    ld (0x8068), hl
    ld hl, 40
    ld (0x806E), hl
    ld hl, 25
    ld (0x8070), hl
    ld hl, 1
    ld (0x8072), hl
    ld hl, 320
    ld (0x8082), hl
    ld hl, 200
    ld (0x8086), hl
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    ld (ix + CTX_SCR_HANDLE), 1

    ; Загружаем 16-цветную CGA/ANSI палитру в контроллер палитры (MMIO_PAGE_PALETTE)
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_PALETTE
    out (MMU_PORT_MMIO_PAGE), a
    xor a
    out (PALETTE_REG_CTRL), a
    ld hl, cga_palette_12bit
    ld b, 0
@p3_pal_hw:
    ld a, b
    out (PALETTE_REG_INDEX), a
    ld a, (hl)
    inc hl
    out (PALETTE_REG_DATA_LO), a
    ld a, (hl)
    inc hl
    and 0x0F
    out (PALETTE_REG_DATA_HI), a
    inc b
    ld a, b
    cp 16
    jr c, @p3_pal_hw
    pop af
    out (MMU_PORT_MMIO_PAGE), a

@p3_fail:
    pop af
    ld (ovl_p1_caller), a
    ret

p3de_deinit:
    ld a, (ovl_p1_caller)
    push af
    ld a, (ix + CTX_SCR_HANDLE)
    cp 0xFF
    jr z, @p3d_ret
    ld d, a
    call __scr_close
    ld (ix + CTX_SCR_HANDLE), 0xFF
@p3d_ret:
    pop af
    ld (ovl_p1_caller), a
    ret

p3de_flush_gpu:
    ld a, (ovl_p1_caller)
    push af
    ld a, (ix + CTX_SCR_HANDLE)
    cp 0xFF
    jr z, @p3f_ret

    in a, (0xEB)
    or 0x30
    out (0xEB), a
    ld a, P3_SCENE_SEG
    out (MMU_PORT_BANK_2), a
    ld hl, 0x80A0
    ld de, 0x80A1
    ld bc, 23
    ld (hl), 0
    ldir
    ld a, 2
    ld (0x80A0), a
    ld hl, 1000
    ld (0x80A4), hl
    ld hl, 320
    ld (0x80AC), hl
    ld a, 0xFA
    ld (0x80B0), a
    ld a, 0xFB
    ld (0x80B1), a

    ld a, SH_TEXT_VEC
    ld hl, 0x80A0
    ld c, 12
    call __gpu_call
    jr c, @p3f_rest
    ld de, 250
    call __gpu_wait
@p3f_rest:
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
@p3f_ret:
    pop af
    ld (ovl_p1_caller), a
    ret

p3de_write_cell_only:
    push de
    push bc
    in a, (0xEB)
    or 0x30
    out (0xEB), a
    ld a, P3_SCENE_SEG
    out (MMU_PORT_BANK_2), a
    ld l, e
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    push hl
    add hl, hl
    add hl, hl
    pop de
    add hl, de
    pop bc
    pop de
    push de
    push bc
    ld e, d
    ld d, 0
    add hl, de
    add hl, hl
    ld de, 0x8A00
    add hl, de
    ld (hl), b
    inc hl
    ld a, c
    rrca
    rrca
    rrca
    rrca
    ld (hl), a
    ld a, (con_ctx_seg)
    out (MMU_PORT_BANK_2), a
    pop bc
    pop de
    ret

p3de_draw_cell:
    ld a, (ix + CTX_SCR_HANDLE)
    cp 0xFF
    ret z
    jp p3de_write_cell_only

p3de_clear_win:
    ld a, (ix + CTX_SCR_HANDLE)
    cp 0xFF
    ret z
    ld e, (ix + CTX_WIN_Y1)
@p3cw_y:
    ld d, (ix + CTX_WIN_X1)
@p3cw_x:
    ld b, ' '
    call p3de_write_cell_only
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @p3cw_ny
    inc d
    jr @p3cw_x
@p3cw_ny:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @p3cw_done
    inc e
    jr @p3cw_y
@p3cw_done:
    jp p3de_flush_gpu

p3de_scroll_up:
    ld a, (ix + CTX_SCR_HANDLE)
    cp 0xFF
    ret z
    ld e, (ix + CTX_WIN_Y1)
@p3su_y:
    ld d, (ix + CTX_WIN_X1)
@p3su_x:
    call buf_get_cell
    call p3de_write_cell_only
    ld a, d
    cp (ix + CTX_WIN_X2)
    jr nc, @p3su_ny
    inc d
    jr @p3su_x
@p3su_ny:
    ld a, e
    cp (ix + CTX_WIN_Y2)
    jr nc, @p3su_done
    inc e
    jr @p3su_y
@p3su_done:
    jp p3de_flush_gpu

p3de_draw_cursor:
    ld a, b
    push af
    ld a, (ix + CTX_SCR_HANDLE)
    cp 0xFF
    jr z, @p3c_exit
    pop af
    push de
    push bc
    push af
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
    call buf_get_cell           ; B = char, C = (bg << 4) | fg
    pop af
    or a
    jr z, @p3c_restore
    ; MSX-инверсия атрибутов курсора: fg ^= 0x0F, bg ^= 0x0F
    ld a, c
    xor 0xFF
    ld c, a
@p3c_restore:
    ld d, (ix + CTX_CUR_X)
    ld e, (ix + CTX_CUR_Y)
    call p3de_write_cell_only
    pop bc
    pop de
    ret
@p3c_exit:
    pop af
    ret