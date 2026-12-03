; ==============================================================================
; MMU HAL DRIVER (Aleste LX) - Spec v1.2 Compliant
; ==============================================================================

module mmu_driver

include "../../inc/hardware/ports_aleste.inc"
include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

defc MMU_PORT_SUP_PAGE_0    = 0xE0
defc MMU_PORT_USR_PAGE_0    = 0xE8

defc MMU_INIT_MAGIC         = 0x5A
defc NATIVE_SLOT            = 3

; Команды MMU (command A = cmd, HL = param)
defc MMU_CMD_RESET          = CMD_RESET       ; 0x00
defc MMU_CMD_GET_TOTAL      = CMD_MMU_BASE+0  ; 0x60
defc MMU_CMD_GET_FREE       = CMD_MMU_BASE+1  ; 0x61

PUBLIC MMU_CMD_RESET, MMU_CMD_GET_TOTAL, MMU_CMD_GET_FREE

; Только VTable и её слоты с двойным подчёркиванием (Spec §3.1, §4.2)
PUBLIC __mmu_vtable
PUBLIC __mmu_detect, __mmu_install, __mmu_get_info, __mmu_command, __mmu_uninstall
PUBLIC __mmu_set_context, __mmu_get_context, __mmu_map_page
PUBLIC __mmu_lock, __mmu_unlock
PUBLIC __mmu_set_page, __mmu_get_page, __mmu_sbank_of, __mmu_seg_to_phys


DEPENDS_ON:
    db 0

SECTION DRV_VTABLE
align 32

__mmu_vtable:
__mmu_detect:       jp mmu_detect_impl      ; +0
__mmu_install:      jp mmu_init_impl        ; +3
__mmu_get_info:     jp mmu_get_info_impl    ; +6
__mmu_command:      jp mmu_command_impl     ; +9
__mmu_uninstall:    jp mmu_deinit_impl      ; +12
__mmu_set_context:  jp mmu_set_ctx_impl     ; +15
__mmu_get_context:  jp mmu_get_ctx_impl     ; +18
__mmu_map_page:     jp mmu_map_page_impl    ; +21
__mmu_lock:         jp mmu_lock_impl        ; +24
__mmu_unlock:       jp mmu_unlock_impl      ; +27
__mmu_set_page:     jp mmu_set_page_impl    ; +30
__mmu_get_page:     jp mmu_get_page_impl    ; +33
__mmu_sbank_of:     jp mmu_sbank_of_impl    ; +36
__mmu_seg_to_phys:  jp mmu_seg_to_phys_impl ; +39
__mmu_vtable_end:

SECTION DRV_DATA

mmu_init_magic:     db 0
mmu_lock_count:     db 0
mmu_saved_iff:      db 0
mmu_shadow_slot:    db 0xFF
mmu_shadow_pages:   db 0, 1, 2, 3

mmu_info_block:
    dw @name
    db 1, 2
    dw API_STATIC_BIT
    db 0, 0
@name:
    db "ALESTE LX MMU HAL v1.2", 0

SECTION DRV_CODE

; -------------------------------------------------------------------
; +0 detect: проверяет регистры MMU на странице без PC и SP
; -------------------------------------------------------------------
mmu_detect_impl:
    ld a, i
    push af
    di

    ; Выбираем свободную страницу из 1, 2, 3 (не содержащую PC и SP)
    call @get_pc
@get_pc:
    pop hl
    ld a, h
    rlca
    rlca
    and 0x03
    ld d, a                     ; D = страница PC

    ld hl, 0
    add hl, sp
    ld a, h
    rlca
    rlca
    and 0x03
    ld e, a                     ; E = страница SP

    ld c, 1
@pick_win:
    ld a, c
    cp d
    jr z, @next_win
    cp e
    jr z, @next_win
    jr @win_ok
@next_win:
    inc c
    ld a, c
    cp 4
    jr c, @pick_win
    ld c, 1                     ; fallback

@win_ok:
    ld a, MMU_PORT_SUP_PAGE_0
    add a, c
    ld c, a                     ; C = порт E1..E3

    in b, (c)                   ; сохраняем исходный банк
    ld a, 0xA5
    out (c), a
    in a, (c)
    out (c), b                  ; восстанавливаем исходный банк
    cp 0xA5
    jr nz, @no_hw

    pop af
    jp po, @ret_ok
    ei
@ret_ok:
    ld a, 1
    and a
    ret

@no_hw:
    pop af
    jp po, @ret_fail
    ei
@ret_fail:
    xor a
    ld a, ERR_NO_DEVICE
    scf
    ret

; -------------------------------------------------------------------
; +3 init / install
; -------------------------------------------------------------------
mmu_init_impl:
    xor a
    ld (mmu_lock_count), a
    ld (mmu_saved_iff), a

    in a, (MMU_PORT_SUPER_SLOT)
    ld (mmu_shadow_slot), a

    in a, (MMU_PORT_SUP_PAGE_0 + 0)
    ld (mmu_shadow_pages + 0), a
    in a, (MMU_PORT_SUP_PAGE_0 + 1)
    ld (mmu_shadow_pages + 1), a
    in a, (MMU_PORT_SUP_PAGE_0 + 2)
    ld (mmu_shadow_pages + 2), a
    in a, (MMU_PORT_SUP_PAGE_0 + 3)
    ld (mmu_shadow_pages + 3), a

    ld a, MMU_INIT_MAGIC
    ld (mmu_init_magic), a
    xor a
    ret

; -------------------------------------------------------------------
; +6 deinit / uninstall
; -------------------------------------------------------------------
mmu_deinit_impl:
    xor a
    ld (mmu_init_magic), a
    ret

; -------------------------------------------------------------------
; +9 get_info -> HL = DriverInfo
; -------------------------------------------------------------------
mmu_get_info_impl:
    ld hl, mmu_info_block
    xor a
    ret

; -------------------------------------------------------------------
; +12 command: A = cmd, HL = param
; -------------------------------------------------------------------
mmu_command_impl:
    cp MMU_CMD_RESET
    jp z, mmu_init_impl
    cp MMU_CMD_GET_TOTAL
    jr z, @get_total
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@get_total:
    ld hl, 256                  ; Слот 3 = 256 сегментов по 16 КБ
    xor a
    ret

; -------------------------------------------------------------------
; +15 set_context: HL -> mmu_ctx_t {hash, bank[4]}
; -------------------------------------------------------------------
mmu_set_ctx_impl:
    push bc
    push de
    push hl
    call mmu_lock_impl

    inc hl                      ; пропускаем hash
    ld a, (hl)
    ld (mmu_shadow_pages + 0), a
    out (MMU_PORT_SUP_PAGE_0 + 0), a
    inc hl
    ld a, (hl)
    ld (mmu_shadow_pages + 1), a
    out (MMU_PORT_SUP_PAGE_0 + 1), a
    inc hl
    ld a, (hl)
    ld (mmu_shadow_pages + 2), a
    out (MMU_PORT_SUP_PAGE_0 + 2), a
    inc hl
    ld a, (hl)
    ld (mmu_shadow_pages + 3), a
    out (MMU_PORT_SUP_PAGE_0 + 3), a

    call mmu_unlock_impl
    pop hl
    pop de
    pop bc
    xor a
    ret

; -------------------------------------------------------------------
; +18 get_context: DE -> mmu_ctx_t {hash, bank[4]}
; -------------------------------------------------------------------
mmu_get_ctx_impl:
    push bc
    push de
    push hl

    ld hl, mmu_shadow_pages
    ld a, (hl)
    inc hl
    xor (hl)
    inc hl
    xor (hl)
    inc hl
    xor (hl)
    ld (de), a                  ; hash
    inc de

    ld hl, mmu_shadow_pages
    ld bc, 4
    ldir

    pop hl
    pop de
    pop bc
    xor a
    ret

; -------------------------------------------------------------------
; +21 map_page: A = window (0..3), B = segment (0..255)
; -------------------------------------------------------------------
mmu_map_page_impl:
    cp 4
    jr nc, @bad
    push bc
    push hl
    ld c, a
    ld b, 0
    ld hl, mmu_shadow_pages
    add hl, bc
    pop bc
    ld (hl), b
    ld a, MMU_PORT_SUP_PAGE_0
    add a, c
    ld c, a
    out (c), b
    pop bc
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; -------------------------------------------------------------------
; +24 lock / +27 unlock (вложенные критические секции)
; -------------------------------------------------------------------
mmu_lock_impl:
    ld a, (mmu_init_magic)
    cp MMU_INIT_MAGIC
    jr nz, @raw_di

    ld a, i                     ; P/V = IFF2
    di
    push af
    ld a, (mmu_lock_count)
    or a
    jr nz, @inc_only
    pop af
    ld a, 0
    jp po, @save_iff
    ld a, 1
@save_iff:
    ld (mmu_saved_iff), a
    jr @do_inc
@inc_only:
    pop af
@do_inc:
    ld hl, mmu_lock_count
    inc (hl)
    ret
@raw_di:
    di
    ret

mmu_unlock_impl:
    ld a, (mmu_init_magic)
    cp MMU_INIT_MAGIC
    ret nz

    ld hl, mmu_lock_count
    ld a, (hl)
    or a
    ret z
    dec (hl)
    ret nz

    ld a, (mmu_saved_iff)
    or a
    ret z
    ei
    ret

; -------------------------------------------------------------------
; +30 set_page: A = window (0..3), B = segment -> A = прежний сегмент
; +33 get_page: A = window (0..3) -> A = текущий сегмент
; -------------------------------------------------------------------
mmu_set_page_impl:
    cp 4
    jr nc, @bad
    push bc
    push hl
    ld c, a
    ld b, 0
    ld hl, mmu_shadow_pages
    add hl, bc
    ld d, (hl)                  ; D = прежний сегмент
    pop hl
    pop bc
    push de
    call mmu_map_page_impl
    pop af                      ; A = прежний сегмент
    and a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

mmu_get_page_impl:
    cp 4
    jr nc, @bad
    push bc
    push hl
    ld c, a
    ld b, 0
    ld hl, mmu_shadow_pages
    add hl, bc
    ld a, (hl)
    pop hl
    pop bc
    and a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; -------------------------------------------------------------------
; +36 sbank_of: A = segment (0..255) -> A = S-банк (0..3 = A..D)
; -------------------------------------------------------------------
mmu_sbank_of_impl:
    rrca
    rrca
    and 0x03
    ret

; -------------------------------------------------------------------
; +39 seg_to_phys: A = segment (0..255), HL = offset (0..3FFFh)
; Out: DEHL = 24-битный физический адрес в слоте 3 (D=0, E=hi, HL=lo)
; -------------------------------------------------------------------
mmu_seg_to_phys_impl:
    push bc
    ld c, a                     ; C = segment

    ; H = (segment & 3) << 6 | (H & 0x3F)
    rrca
    rrca
    and 0xC0
    ld b, a
    ld a, h
    and 0x3F
    or b
    ld h, a

    ; E = (NATIVE_SLOT << 6) | (segment >> 2)
    ld a, c
    srl a
    srl a
    or NATIVE_SLOT << 6
    ld e, a
    ld d, 0
    pop bc
    xor a
    ret