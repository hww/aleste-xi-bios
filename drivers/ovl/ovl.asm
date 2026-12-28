;; ============================================================
;; ovl.asm - Overlays of the BIOS: the resident side
;; Shaeon (Carlos Palmero), for the Aleste LX BIOS (aleste-xi-bios, hww).
;;
;; Naming (hww, 10-12-2026): an overlay is a section OVL_<NAME>_P<n>,
;; linked to run in the Z80 page n (P1 = 4000h for code), with a logical id
;; OVL_ID_<NAME> declared next to it in asm/sections.asm. No bank numbers in
;; the source: mkrom puts each blob in the overlay area (the second 64 KB of
;; LX.ROM, which the loader leaves at EC0000h: segments B0h-B3h) and fills
;; ovl_seg_table (id -> segment). mkrom also checks that each OVL section
;; starts at n * 4000h and fits in 16 KB.
;;
;; A call into an overlay goes through a resident stub:
;;
;;     stub:   call ovl_call
;;             db OVL_ID_x, flags
;;             dw function
;;
;; ovl_call maps the overlay into the supervisor's page 1 (EDh), calls the
;; function with A, BC, DE, HL as the caller left them, puts the caller's
;; bank back and returns A, F, BC, DE, HL as the function left them.
;;
;; The caller's page 1 is not visible during the call, so a pointer argument
;; into it would read the overlay. The flags copy what the function reads
;; through DE or HL into resident buffers first:
;;   OVL_F_DE_IN   DE -> 12 bytes in (a parameter block)
;;   OVL_F_DE_OUT  8 bytes back to DE afterwards (also copies in)
;;   OVL_F_HL_IN8  HL -> 8 bytes in
;;   OVL_F_HL_GLYPH HL = font from character 20h, A = code: the 8 bytes of
;;                 that glyph in, and HL so that HL + (A - 20h) * 8 lands on
;;                 them
;; Data read by DMA through __dma_phys (draw_bitmap) needs no copy: while an
;; overlay runs, __dma_phys translates page 1 with the caller's bank
;; (ovl_p1_caller).
;;
;; Not reentrant from interrupts (the ISRs call no overlay); calls from one
;; overlay into another nest.
;; ============================================================
module ovl

include "../../inc/hardware/ports_aleste.inc"

PUBLIC ovl_call, _ovl_call, ovl_seg_table, ovl_depth, ovl_p1_caller
PUBLIC drv_origin, _drv_origin, drv_from_caller, _drv_from_caller
PUBLIC drv_to_caller, _drv_to_caller, drv_call_local, _drv_call_local
defc ORIGIN_SUPERVISOR = 0
defc ORIGIN_USER       = 1
PUBLIC _ovl_seg_table

defc OVL_PORT       = MMU_PORT_BANK_1   ; the supervisor's page 1
defc OVL_F_DE_IN    = 0x01
defc OVL_F_DE_OUT   = 0x02
defc OVL_F_HL_IN8   = 0x04
defc OVL_F_HL_GLYPH = 0x08

; -----------------------------------------------------------------------------
; Данные драйвера
; -----------------------------------------------------------------------------

section DRV_DATA
_ovl_seg_table:
ovl_seg_table:  ds 4            ; id -> segment (mkrom)
ovl_depth:      db 0            ; overlay calls in progress
ovl_p1_caller:  db 0            ; the page-1 bank of the outermost caller
_drv_origin:
drv_origin:     db 0            ; 0 = ORIGIN_SUPERVISOR, 1 = ORIGIN_USER
ovl_a:          db 0
ovl_idf:        dw 0            ; id, flags of the call being set up
ovl_tgt:        dw 0
ovl_res_af:     dw 0
ovl_res_hl:     dw 0
ovl_argde:      ds 12
ovl_arghl:      ds 8


if ($ & 1)
    db 0
endif

; -----------------------------------------------------------------------------

section DRV_CODE

_ovl_call:
ovl_call:
    ld (ovl_a), a
    ex (sp), hl                 ; HL -> descriptor; (SP) = the caller's HL
    push de
    ld e, (hl)                  ; id
    inc hl
    ld d, (hl)                  ; flags
    inc hl
    ld (ovl_idf), de
    ld e, (hl)
    inc hl
    ld d, (hl)
    ld (ovl_tgt), de
    pop de
    pop hl                      ; the caller's HL; (SP) = return address
    push de                     ; [DE as the caller gave it]
    ld a, (ovl_idf + 1)
    push af                     ; [flags]
    ; ---- pointer arguments into resident buffers
    and OVL_F_DE_IN | OVL_F_DE_OUT
    jr z, @no_de
    push bc
    push hl
    ex de, hl
    ld de, ovl_argde
    ld bc, 12
    ldir
    pop hl
    pop bc
    ld de, ovl_argde
@no_de:
    ld a, (ovl_idf + 1)
    and OVL_F_HL_IN8
    jr z, @no_hl8
    push bc
    push de
    ld de, ovl_arghl
    ld bc, 8
    ldir
    pop de
    pop bc
    ld hl, ovl_arghl
@no_hl8:
    ld a, (ovl_idf + 1)
    and OVL_F_HL_GLYPH
    jr z, @no_gl
    push bc
    push de
    ld a, (ovl_a)               ; offset = max(A - 20h, 0) * 8, as draw_char
    sub 0x20
    jr nc, @gl_ok
    xor a
@gl_ok:
    ld e, a
    ld d, 0
    ex de, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ex de, hl                   ; DE = offset
    add hl, de                  ; the glyph
    push de
    ld de, ovl_arghl
    ld bc, 8
    ldir
    pop de
    ld hl, ovl_arghl
    or a
    sbc hl, de                  ; HL + offset = ovl_arghl
    pop de
    pop bc
@no_gl:
    ; ---- the overlay into page 1
    in a, (OVL_PORT)
    push af                     ; [the caller's page-1 bank]
    ld a, (ovl_depth)
    or a
    jr nz, @nested
    in a, (OVL_PORT)
    ld (ovl_p1_caller), a
    xor a
@nested:
    inc a
    ld (ovl_depth), a
    push hl
    ld hl, ovl_seg_table
    ld a, (ovl_idf)
    add a, l
    ld l, a
    jr nc, @tok
    inc h
@tok:
    ld a, (hl)
    out (OVL_PORT), a
    ld hl, @back
    ex (sp), hl                 ; [@back], HL = argument
    push hl
    ld hl, (ovl_tgt)
    ex (sp), hl                 ; [function][@back]
    ld a, (ovl_a)
    ret                         ; -> the function; its RET comes to @back
@back:
    ld (ovl_res_hl), hl
    push af
    pop hl
    ld (ovl_res_af), hl
    pop af                      ; the caller's page-1 bank
    out (OVL_PORT), a
    ld a, (ovl_depth)
    dec a
    ld (ovl_depth), a
    pop af                      ; flags
    pop hl                      ; DE as the caller gave it
    and OVL_F_DE_OUT
    jr z, @no_out
    push bc
    push de
    ex de, hl
    ld hl, ovl_argde
    ld bc, 8
    ldir
    pop de
    pop bc
@no_out:
    ld hl, (ovl_res_af)
    push hl
    pop af
    ld hl, (ovl_res_hl)
    ret

; =============================================================================
; ПРИМИТИВЫ ДОСТУПА К ПАМЯТИ ВЫЗЫВАЮЩЕГО (drv_from_caller / drv_to_caller)
; =============================================================================

; Внутренний помощник: по логическому адресу в HL (0000h..FFFFh) возвращает
; в A физический 16 КБ сегмент вызывающего (с учётом drv_origin и ovl_p1_caller).
; Портит только A, B, C.
ovl_resolve_caller_seg:
    ld a, h
    rlca
    rlca
    and 0x03                    ; A = окно 0..3
    ld b, a
    ld a, (drv_origin)
    or a
    jr nz, @rcs_user
    ; --- ORIGIN_SUPERVISOR ---
    ld a, b
    cp 1
    jr nz, @rcs_sup_port
    ld a, (ovl_depth)
    or a
    jr z, @rcs_sup_port
    ld a, (ovl_p1_caller)       ; окно 1 занято оверлеем -> берём сохранённый банк вызывающего
    ret
@rcs_sup_port:
    ld a, MMU_PORT_BANK_0
    add a, b
    ld c, a
    in a, (c)
    ret
@rcs_user:
    ; --- ORIGIN_USER ---
    ld a, MMU_PORT_USER_BANK_0
    add a, b
    ld c, a
    in a, (c)
    ret

; Вычислить в BC число байт до конца текущей 16 КБ страницы адреса HL:
; chunk = min(rem_len, 0x4000 - (HL & 0x3FFF)).
; Вход: HL = логический адрес, DE = оставшаяся длина (rem_len > 0).
; Выход: BC = размер куска, DE = остаток после куска.
ovl_calc_chunk:
    push hl
    ld a, h
    and 0x3F
    ld h, a                     ; HL = offset в 16 КБ странице (0..0x3FFF)
    ld bc, 0x4000
    ex de, hl                   ; HL = rem_len, DE = offset
    push hl                     ; [rem_len]
    ld hl, 0x4000
    or a
    sbc hl, de                  ; HL = bytes_to_page_end (1..0x4000)
    ld b, h
    ld c, l                     ; BC = bytes_to_page_end
    pop hl                      ; HL = rem_len
    or a
    sbc hl, bc                  ; rem_len - bytes_to_page_end
    jr nc, @cc_use_end
    ; rem_len < bytes_to_page_end: берём весь rem_len, остаток = 0
    add hl, bc
    ld b, h
    ld c, l
    ld de, 0
    pop hl
    ret
@cc_use_end:
    ex de, hl                   ; DE = новый rem_len
    pop hl
    ret

; ---- drv_from_caller: копировать BC байт из памяти вызывающего (HL) в буфер (DE)
; Вход:  HL = caller_addr, DE = own_buf, BC = len
; Выход: CF = 0, A = 0; HL и DE продвинуты на len, BC = 0
_drv_from_caller:
drv_from_caller:
    ld a, b
    or c
    jr z, @fc_ok
    in a, (MMU_PORT_BANK_2)
    push af                     ; сохраняем текущий банк Окна 2
    push de                     ; [own_buf]
    ld d, b
    ld e, c                     ; DE = rem_len
@fc_loop:
    ld a, d
    or e
    jr z, @fc_done
    call ovl_resolve_caller_seg
    out (MMU_PORT_BANK_2), a    ; мапим сегмент вызывающего в Окно 2 (0x8000..0xBFFF)
    call ovl_calc_chunk            ; BC = chunk, DE = new rem_len
    pop ix                      ; IX = own_buf
    push de                     ; [new rem_len]
    push hl                     ; [caller_addr]
    push bc                     ; [chunk]
    ld a, h
    and 0x3F
    or 0x80
    ld h, a                     ; HL = 0x8000 + (caller_addr & 0x3FFF)
    push ix
    pop de                      ; DE = own_buf
    ldir                        ; копируем chunk байт; DE = новый own_buf
    pop bc                      ; BC = chunk
    pop hl                      ; HL = caller_addr
    add hl, bc                  ; caller_addr += chunk
    pop bc                      ; BC = new rem_len
    push de                     ; [новый own_buf]
    ld d, b
    ld e, c                     ; DE = new rem_len
    jr @fc_loop
@fc_done:
    pop de                      ; DE = конечный own_buf
    pop af
    out (MMU_PORT_BANK_2), a    ; восстанавливаем Окно 2
    ld bc, 0
@fc_ok:
    xor a                       ; CF = 0, A = 0
    ret

; ---- drv_to_caller: копировать BC байт из буфера (HL) в память вызывающего (DE)
; Вход:  HL = own_buf, DE = caller_addr, BC = len
; Выход: CF = 0, A = 0; HL и DE продвинуты на len, BC = 0
_drv_to_caller:
drv_to_caller:
    ld a, b
    or c
    jr z, @tc_ok
    in a, (MMU_PORT_BANK_2)
    push af                     ; сохраняем текущий банк Окна 2
    push hl                     ; [own_buf]
    ex de, hl                   ; HL = caller_addr
    ld d, b
    ld e, c                     ; DE = rem_len
@tc_loop:
    ld a, d
    or e
    jr z, @tc_done
    call ovl_resolve_caller_seg
    out (MMU_PORT_BANK_2), a    ; мапим сегмент вызывающего в Окно 2 (0x8000..0xBFFF)
    call ovl_calc_chunk            ; BC = chunk, DE = new rem_len
    pop ix                      ; IX = own_buf
    push de                     ; [new rem_len]
    push hl                     ; [caller_addr]
    push bc                     ; [chunk]
    ld a, h
    and 0x3F
    or 0x80
    ld d, a
    ld e, l                     ; DE = 0x8000 + (caller_addr & 0x3FFF)
    push ix
    pop hl                      ; HL = own_buf
    ldir                        ; копируем chunk байт; HL = новый own_buf
    pop bc                      ; BC = chunk
    ex (sp), hl                 ; [новый own_buf], HL = caller_addr
    add hl, bc                  ; caller_addr += chunk
    pop ix                      ; IX = новый own_buf
    pop bc                      ; BC = new rem_len
    push ix                     ; [новый own_buf]
    ld d, b
    ld e, c                     ; DE = new rem_len
    jr @tc_loop
@tc_done:
    ex de, hl                   ; DE = конечный caller_addr
    pop hl                      ; HL = конечный own_buf
    pop af
    out (MMU_PORT_BANK_2), a    ; восстанавливаем Окно 2
    ld bc, 0
@tc_ok:
    xor a                       ; CF = 0, A = 0
    ret

; ---- drv_call_local: вызов слота с origin = ORIGIN_SUPERVISOR (для локальных буферов драйвера)
; Использование: call drv_call_local; dw slot_addr
_drv_call_local:
drv_call_local:
    ex (sp), hl                 ; HL -> dw slot_addr, (SP) = caller HL
    push de
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld (ovl_tgt), de            ; временно используем ovl_tgt для адреса слота
    pop de
    ex (sp), hl                 ; (SP) = return addr, HL = caller HL
    push af
    ld a, (drv_origin)
    ld (@dcl_save), a
    xor a
    ld (drv_origin), a          ; ORIGIN_SUPERVISOR
    pop af
    call @dcl_tramp
    push af
    ld a, (@dcl_save)
    ld (drv_origin), a
    pop af
    ret
@dcl_tramp:
    push hl
    ld hl, (ovl_tgt)
    ex (sp), hl
    ret
@dcl_save: db 0
