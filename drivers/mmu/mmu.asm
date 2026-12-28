include "inc/bios/vhook.inc"
; ==============================================================================
; MMU HAL DRIVER (Aleste LX) - VTable Spec Compliant (with Tag-based Lazy Context)
; ==============================================================================

module mmu_driver

include "../../inc/hardware/ports_aleste.inc"
include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

; Mapper v3: the supervisor's set is ECh-EFh (MMU_PORT_BANK_n), one register
; per window whatever the slot; the user's set is FCh-FFh.

defc MMU_INIT_MAGIC         = 0x5A
defc NATIVE_SLOT            = 3

; Команды MMU (command A = cmd, HL = param)
defc MMU_CMD_RESET          = CMD_RESET         ; 0x00
defc MMU_CMD_GET_TOTAL      = CMD_MMU_BASE + 0  ; 0x60
defc MMU_CMD_GET_FREE       = CMD_MMU_BASE + 1  ; 0x61

PUBLIC MMU_CMD_RESET, MMU_CMD_GET_TOTAL, MMU_CMD_GET_FREE

; Исключительно VTable и её слоты с двойным подчёркиванием
PUBLIC __mmu_vtable
PUBLIC __mmu_detect, __mmu_install, __mmu_get_info, __mmu_command, __mmu_uninstall
PUBLIC __mmu_set_context, __mmu_get_context, __mmu_map_page
PUBLIC __mmu_lock, __mmu_unlock
PUBLIC __mmu_set_page, __mmu_get_page, __mmu_sbank_of, __mmu_seg_to_phys
PUBLIC __mmu_is_ctx_active, __mmu_get_sys_ctx
PUBLIC mmu_active_tag

DEPENDS_ON:
    db 0

SECTION DRV_VTABLE
align 32

__mmu_vtable:
__mmu_detect:        VHOOK_DIRECT mmu_detect_impl        ; +0  mandatory
__mmu_install:       VHOOK_DIRECT mmu_init_impl          ; +3  mandatory
__mmu_get_info:      VHOOK_DIRECT mmu_get_info_impl      ; +6  mandatory
__mmu_command:       VHOOK_DIRECT mmu_command_impl       ; +9  mandatory
__mmu_uninstall:     VHOOK_DIRECT mmu_deinit_impl        ; +12 mandatory
__mmu_set_context:   VHOOK_DIRECT mmu_set_ctx_impl       ; +15 optional: HL -> mmu_ctx_t
__mmu_get_context:   VHOOK_DIRECT mmu_get_ctx_impl       ; +18 optional: DE -> mmu_ctx_t
__mmu_map_page:      VHOOK_DIRECT mmu_map_page_impl      ; +21 optional: A = win, B = bank
__mmu_lock:          VHOOK_DIRECT mmu_lock_impl          ; +24 optional
__mmu_unlock:        VHOOK_DIRECT mmu_unlock_impl        ; +27 optional
__mmu_set_page:      VHOOK_DIRECT mmu_set_page_impl      ; +30 optional: A = win, B = bank -> A = old
__mmu_get_page:      VHOOK_DIRECT mmu_get_page_impl      ; +33 optional: A = win -> A = bank
__mmu_sbank_of:      VHOOK_DIRECT mmu_sbank_of_impl      ; +36 optional: A = seg -> A = 0..3
__mmu_seg_to_phys:   VHOOK_DIRECT mmu_seg_to_phys_impl   ; +39 optional: A = seg, HL = off -> DEHL
__mmu_is_ctx_active: VHOOK_DIRECT mmu_is_ctx_active_impl ; +42 optional: HL -> mmu_ctx_t -> A = 1/0
__mmu_get_sys_ctx:   VHOOK_DIRECT mmu_get_sys_ctx_impl   ; +45 optional: -> HL = &mmu_sys_ctx
__mmu_vtable_end:

; -----------------------------------------------------------------------------

SECTION DRV_DATA

mmu_init_magic:     db 0
mmu_active_tag:     db 0        ; 0 = изменено вручную / неизвестно, 1..255 = активный tag
mmu_next_tag:       db 2        ; 1 зарезервирован за mmu_sys_ctx
mmu_lock_count:     db 0
mmu_saved_iff:      db 0
mmu_shadow_slot:    db 0xFF
mmu_shadow_pages:   db 0, 1, 2, 3

; Общий системный контекст BIOS (tag = 1): mmu_ctx_t { tag(1), slot(1), pages[4] }
mmu_sys_ctx:
    db 1
    db 0xFF
    db 0, 1, 2, 3

mmu_info_block:
    dw @name
    db 1, 2
    dw API_STATIC_BIT
    db 0, 0
@name:
    db "ALESTE LX MMU HAL v1.2", 0

if ($ & 1)
    db 0
endif

; -----------------------------------------------------------------------------

SECTION DRV_CODE

; -------------------------------------------------------------------
; +0 detect: проверяет регистры MMU на странице без PC и SP
; -------------------------------------------------------------------
mmu_detect_impl:
    ld a, i                    ; read twice: on an NMOS Z80, LD A,I gives
    jp pe, @iff2_ok1           ; P/V = 0 if an INT is accepted during it
    ld a, i
@iff2_ok1:
    push af
    di

    call @get_pc
@get_pc:
    pop hl
    ld a, h
    rlca
    rlca
    and 0x03
    ld d, a

    ld hl, 0
    add hl, sp
    ld a, h
    rlca
    rlca
    and 0x03
    ld e, a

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
    ld c, 1

@win_ok:
    ld a, MMU_PORT_BANK_0
    add a, c
    ld c, a

    in b, (c)
    ld a, 0xA5
    out (c), a
    in a, (c)
    out (c), b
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
; mmu_sync_shadow: re-read the supervisor slot and the four window banks
; from the MMU into the shadow. Code outside the HAL (dosgate, exec,
; tests) still writes the ports directly, so the shadow can be stale.
; If anything changed, the active tag is no longer valid. Keeps BC, DE, HL.
; -------------------------------------------------------------------
mmu_sync_shadow:
    push bc
    push hl
    ld hl, mmu_shadow_slot      ; shadow_slot is followed by shadow_pages[4]
    ld b, 0                     ; B = number of changed bytes
    in a, (MMU_PORT_SUPER_SLOT)
    call @sync_upd
    ld c, MMU_PORT_BANK_0       ; ECh..EFh: the supervisor's bank of each window
@sync_lp:
    in a, (c)
    inc hl
    call @sync_upd
    inc c
    ld a, c
    cp MMU_PORT_BANK_3 + 1
    jr c, @sync_lp
    ld a, b
    or a
    jr z, @sync_same
    xor a
    ld (mmu_active_tag), a
@sync_same:
    pop hl
    pop bc
    ret
@sync_upd:
    cp (hl)
    ret z
    ld (hl), a
    inc b
    ret

; -------------------------------------------------------------------
; +3 install
; -------------------------------------------------------------------
mmu_init_impl:
    xor a
    ld (mmu_lock_count), a
    ld (mmu_saved_iff), a
    ld (mmu_active_tag), a
    ld a, 2
    ld (mmu_next_tag), a

    in a, (MMU_PORT_SUPER_SLOT)
    ld (mmu_shadow_slot), a
    ld (mmu_sys_ctx + 1), a

    ; ECh..EFh: the supervisor's bank of each window (mapper v3)
    in a, (MMU_PORT_BANK_0 + 0)
    ld (mmu_shadow_pages + 0), a
    ld (mmu_sys_ctx + 2), a
    in a, (MMU_PORT_BANK_0 + 1)
    ld (mmu_shadow_pages + 1), a
    ld (mmu_sys_ctx + 3), a
    in a, (MMU_PORT_BANK_0 + 2)
    ld (mmu_shadow_pages + 2), a
    ld (mmu_sys_ctx + 4), a
    in a, (MMU_PORT_BANK_0 + 3)
    ld (mmu_shadow_pages + 3), a
    ld (mmu_sys_ctx + 5), a

    ld a, 1
    ld (mmu_sys_ctx + 0), a

    ld a, MMU_INIT_MAGIC
    ld (mmu_init_magic), a
    xor a
    ret

; -------------------------------------------------------------------
; +12 uninstall
; -------------------------------------------------------------------
mmu_deinit_impl:
    xor a
    ld (mmu_init_magic), a
    ld (mmu_active_tag), a
    ret

; -------------------------------------------------------------------
; +6 get_info -> HL = DriverInfo
; -------------------------------------------------------------------
mmu_get_info_impl:
    ld hl, mmu_info_block
    xor a
    ret

; -------------------------------------------------------------------
; +9 command: A = cmd, HL = param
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
    ld hl, 256
    xor a
    ret

; -------------------------------------------------------------------
; +15 set_context: HL -> mmu_ctx_t {tag(1), slot(1), pages[4]}
; -------------------------------------------------------------------
mmu_set_ctx_impl:
    ld a, (hl)
    or a
    jr nz, @check_active

    ; tag == 0 -> назначаем новый уникальный tag (2..255)
    ld a, (mmu_next_tag)
    ld b, a
    inc a
    jr nz, @save_next
    ld a, 2
@save_next:
    ld (mmu_next_tag), a
    ld (hl), b
    jr @do_switch

@check_active:
    ld b, a
    call mmu_sync_shadow
    ld a, (mmu_active_tag)
    cp b
    jr nz, @do_switch
    ; The tag matches. Tags wrap after 254 contexts, so an old struct may
    ; carry the tag of the active one: compare slot + 4 pages with the shadow
    ; before skipping the switch.
    push de
    push hl
    inc hl
    ld de, mmu_shadow_slot      ; shadow_slot is followed by shadow_pages[4]
    ld b, 5
@cmp_ctx:
    ld a, (de)
    cp (hl)
    jr nz, @cmp_diff
    inc de
    inc hl
    djnz @cmp_ctx
    pop hl
    pop de
    xor a                       ; Context already active: return without OUTs
    ret
@cmp_diff:
    pop hl
    pop de

@do_switch:
    push bc
    push de
    push hl
    call mmu_lock_impl          ; clobbers HL once the HAL is installed
    pop hl
    push hl

    ld a, (hl)
    ld (mmu_active_tag), a
    inc hl

    ld a, (hl)
    ld (mmu_shadow_slot), a
    out (MMU_PORT_SUPER_SLOT), a
    inc hl

    ld b, 0
@win_loop:
    ld a, (hl)
    inc hl
    push hl
    ld e, b                     ; DE = window (BC would add B*256)
    ld d, 0
    ld hl, mmu_shadow_pages
    add hl, de
    ld (hl), a
    ld d, a

    ld a, b                     ; the window's port: ECh + window (mapper v3)
    or MMU_PORT_BANK_0
    ld c, a
    out (c), d
    pop hl

    inc b
    ld a, b
    cp 4
    jr c, @win_loop

    call mmu_unlock_impl
    pop hl
    pop de
    pop bc
    xor a
    ret

; -------------------------------------------------------------------
; +18 get_context: DE -> mmu_ctx_t {tag(1), slot(1), pages[4]}
; -------------------------------------------------------------------
mmu_get_ctx_impl:
    call mmu_sync_shadow
    push bc
    push de
    push hl

    ld a, (mmu_active_tag)
    ld (de), a
    inc de
    ld a, (mmu_shadow_slot)
    ld (de), a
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
; +21 map_page: A = window (0..3), B = bank -> сбрасывает mmu_active_tag = 0
; -------------------------------------------------------------------
mmu_map_page_impl:
    cp 4
    jr nc, @bad
    push af
    call mmu_sync_shadow        ; the slot may have been changed outside the HAL
    pop af
    push bc
    push de
    push hl
    ld e, a                     ; E = window
    ld d, b                     ; D = bank

    xor a
    ld (mmu_active_tag), a      ; Карта изменена вручную -> сбрасываем tag!

    ld c, e
    ld b, 0
    ld hl, mmu_shadow_pages
    add hl, bc
    ld (hl), d

    ld a, e                     ; the window's port: ECh + window (mapper v3)
    or MMU_PORT_BANK_0
    ld c, a
    out (c), d

    pop hl
    pop de
    pop bc
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; -------------------------------------------------------------------
; +24 lock / +27 unlock
; -------------------------------------------------------------------
mmu_lock_impl:
    ld a, (mmu_init_magic)
    cp MMU_INIT_MAGIC
    jr nz, @raw_di

    ld a, i                    ; read twice: on an NMOS Z80, LD A,I gives
    jp pe, @iff2_ok2           ; P/V = 0 if an INT is accepted during it
    ld a, i
@iff2_ok2:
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
; +30 set_page: A = window (0..3), B = bank -> A = прежний банк
; +33 get_page: A = window (0..3) -> A = текущий банк
; -------------------------------------------------------------------
mmu_set_page_impl:
    cp 4
    jr nc, @bad
    push af
    call mmu_sync_shadow
    pop af
    push hl
    push de
    push bc                     ; B = new bank
    ld e, a                     ; E = window
    ld d, 0
    ld hl, mmu_shadow_pages
    add hl, de
    ld d, (hl)                  ; D = old bank
    ld a, e
    call mmu_map_page_impl      ; A = window, B = bank (keeps BC, DE, HL)
    ld a, d                     ; A = old bank
    pop bc
    pop de
    pop hl
    and a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

mmu_get_page_impl:
    cp 4
    jr nc, @bad
    push af
    call mmu_sync_shadow
    pop af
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
    ; +39 seg_to_phys: A = segment (0..255), HL = offset (0..3FFFh) -> DEHL
    ; -------------------------------------------------------------------
mmu_seg_to_phys_impl:
    push bc
    ld c, a
    rrca
    rrca
    and 0xC0
    ld b, a
    ld a, h
    and 0x3F
    or b
    ld h, a
    ld a, c
    srl a
    srl a
    or NATIVE_SLOT << 6
    ld e, a
    ld d, 0
    pop bc
    xor a
    ret
    ; -------------------------------------------------------------------
    ; +42 is_ctx_active: HL -> mmu_ctx_t -> A = 1 (Z=0) если активен, A = 0 (Z=1) если нет
    ; -------------------------------------------------------------------
mmu_is_ctx_active_impl:
    ; Active = same tag AND same slot/pages as the MMU right now (tags wrap).
    ld a, (hl)
    or a
    jr z, @not_act
    push bc
    push de
    push hl
    ld b, a
    call mmu_sync_shadow
    ld a, (mmu_active_tag)
    cp b
    jr nz, @not_act_pop
    inc hl
    ld de, mmu_shadow_slot
    ld b, 5
@act_cmp:
    ld a, (de)
    cp (hl)
    jr nz, @not_act_pop
    inc de
    inc hl
    djnz @act_cmp
    pop hl
    pop de
    pop bc
    ld a, 1
    or a
    ret
@not_act_pop:
    pop hl
    pop de
    pop bc
@not_act:
    xor a
    ret
    ; -------------------------------------------------------------------
    ; +45 get_sys_ctx -> HL = &mmu_sys_ctx
    ; -------------------------------------------------------------------
    mmu_get_sys_ctx_impl:
    ld hl, mmu_sys_ctx
    xor a
    ret