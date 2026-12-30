include "inc/bios/vhook.inc"
; ==============================================================================
; MEMORY ALLOCATOR DRIVER (Slot 3, 256 segments, S-banks A-D) - Spec v1.2
; ==============================================================================

module mmu_mem_mgr

include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"
include "../../inc/hardware/memmap.inc"

defc SEG_COUNT          = 256
defc BLOCK_COUNT        = 64
defc BITMAP_SIZE        = 32

defc OWNER_FREE         = 0
defc OWNER_SYSTEM       = 1

defc SBANK_AVOID        = 0x40
defc SBANK_STRICT       = 0x80

defc MMU_MGR_CMD_INFO   = CMD_MMU_BASE + 2   ; 0x62

ifndef ERR_NO_MEMORY
    defc ERR_NO_MEMORY  = 0x10
endif
ifndef ERR_NO_SBANK
    defc ERR_NO_SBANK   = 0x11
endif
ifndef ERR_NOT_OWNER
    defc ERR_NOT_OWNER  = 0x15
endif


; Только VTable и её слоты с двойным подчёркиванием (Spec §3.1, §4.2)
PUBLIC __mmu_mgr_vtable
PUBLIC __mmu_mgr_detect, __mmu_mgr_install
PUBLIC __mmu_mgr_uninstall
PUBLIC __mmu_mgr_get_info, __mmu_mgr_command
PUBLIC __mmu_mgr_alloc, __mmu_mgr_free, __mmu_mgr_stats
PUBLIC __mmu_mgr_alloc_seg, __mmu_mgr_alloc_block
PUBLIC __mmu_mgr_retain_seg, __mmu_mgr_release_seg
PUBLIC __mmu_seg_range_copy
EXTERN mmu_seg_copy_impl, ovl_call, OVL_ID_ENV

DEPENDS_ON:
    db "MMU", 0
    db 0

SECTION DRV_VTABLE

__mmu_mgr_vtable:
__mmu_mgr_detect:       VHOOK_DIRECT mgr_detect_impl      ; +0
__mmu_mgr_install:      VHOOK_OVL OVL_ID_ENV, 0, mgr_init_impl        ; +3
__mmu_mgr_get_info:     VHOOK_OVL OVL_ID_ENV, 0, mgr_get_info_impl    ; +6
__mmu_mgr_command:      VHOOK_OVL OVL_ID_ENV, 0, mgr_command_impl     ; +9
__mmu_mgr_uninstall:    VHOOK_OVL OVL_ID_ENV, 0, mgr_deinit_impl      ; +12
__mmu_mgr_alloc:        VHOOK_OVL OVL_ID_ENV, 0, mgr_alloc_compat     ; +15
__mmu_mgr_free:         VHOOK_OVL OVL_ID_ENV, 0, mgr_free_compat      ; +18
__mmu_mgr_stats:        VHOOK_DIRECT mgr_stats_compat     ; +21
__mmu_mgr_alloc_seg:    VHOOK_DIRECT mgr_alloc_seg_impl   ; +24
__mmu_mgr_alloc_block:  VHOOK_DIRECT mgr_alloc_block_impl ; +27
__mmu_mgr_retain_seg:   VHOOK_DIRECT mgr_retain_seg_impl  ; +30
__mmu_mgr_release_seg:  VHOOK_DIRECT mgr_release_seg_impl ; +33
__mmu_seg_range_copy:   VHOOK_DIRECT mmu_seg_copy_impl    ; +36 HL -> descriptor with segments (mmu_copy.asm)
__mmu_mgr_vtable_end:

; -----------------------------------------------------------------------------

SECTION DRV_DATA

seg_bitmap:         ds BITMAP_SIZE
seg_owner:          ds SEG_COUNT
seg_refs:           ds SEG_COUNT
sbank_free:         ds 4
sbank_blk_free:     ds 4
free_count:         dw 0
alloc_count:        dw 0

; Таблица начального системного резерва [start_seg, end_seg], 0xFF = конец
; What is in use (inc/hardware/memmap.inc). Each region moves to the map of
; os.yaml / Appendix D in its own step, and this table follows it.
sys_reserve_table:
    db MM_KERNEL_SEG, MM_KERNEL_SEG + 3     ; kernel image (LX.ROM)
    db 0x08, 0x0F               ; Music buffer (8..15 = 128 КБ sequential; old)
    db 0x10, 0x1B               ; P3D engine pages C4h-C6h (p3de, until it moves)
    db MM_SYS_SEG, MM_SYS_SEG + 3           ; LX_DOS: LX-DOS (3 banks; the block)
    db MM_TPA_SEG, MM_TPA_SEG + 3           ; USER_SPACE: TPA of LX-DOS programs (the block)
    db MM_OVL_SEG, MM_OVL_SEG + 3           ; OVERLAYS: the BIOS overlays (LX.ROM, 2nd 64 KB)
    db MM_GFX8_SEG, MM_GFX8_SEG + 7         ; VIDEO1 + VIDEO2: 8-bit screen, two buffers
    db MM_TABLES_SEG, MM_TABLES_SEG + 3     ; VIDEO_TABLES: text screen, fonts, sprites
    db 0xFC, 0xFF               ; MMIO / системный резерв (семантика уточняется)
    db 0xFF

mgr_info_block:
    dw @name
    db 1, 2
    dw API_STATIC_BIT
    db 0, 0
@name:
    db "ALESTE LX MEM ALLOCATOR v1.2", 0


if ($ & 1)
    db 0
endif

; -------------------------------------------------------------------

SECTION DRV_CODE

; -------------------------------------------------------------------
; +0 detect
; -------------------------------------------------------------------
mgr_detect_impl:
    ld a, 1
    and a
    ret

; -------------------------------------------------------------------
; +3 init / install (безопасно сохраняет IX для менеджера драйверов)
; -------------------------------------------------------------------
mgr_stats_compat:
    ld hl, (free_count)
    xor a
    ret

; -------------------------------------------------------------------
; +24 alloc_seg: B = hint, C = owner_id
; Out: CF=0, A = segment (0..255), B = факт. S-банк (1..4) | CF=1, A = ERR_*
; -------------------------------------------------------------------
mgr_alloc_seg_impl:
    push de
    push hl
    push bc                     ; keep C = owner: the search uses B, C, D, H
    ld e, b                     ; E = hint

    ; Pass 1 honours the hint (partly used blocks first, then empty ones)
    ld c, 1                     ; pass 1: partial blocks only
    call find_seg_with_hint
    jr nc, @got_seg
    ld c, 0                     ; pass 2: any block matching hint
    call find_seg_with_hint
    jr nc, @got_seg

    ; STRICT: do not look in other S-banks
    bit 7, e
    jr nz, @err_sbank

    ; Fallback: any free segment
    ld e, 0
    ld c, 1
    call find_seg_with_hint
    jr nc, @got_seg
    ld c, 0
    call find_seg_with_hint
    jr nc, @got_seg

    pop bc
    pop hl
    pop de
    ld a, ERR_NO_MEMORY
    scf
    ret

@err_sbank:
    pop bc
    pop hl
    pop de
    ld a, ERR_NO_SBANK
    scf
    ret

@got_seg:
    pop bc                      ; C = owner
    push af                     ; A = segment
    call mark_seg_used          ; A = segment, C = owner (changes A)
    call rebuild_sbank_counters
    pop af
    ld c, a
    rrca
    rrca
    and 0x03
    inc a
    ld b, a                     ; B = S-bank 1..4
    ld a, c                     ; A = segment
    pop hl
    pop de
    and a
    ret

; -------------------------------------------------------------------
; +27 alloc_block: B = hint, C = owner_id
; Out: CF=0, A = first_seg (выровнен по 4), B = S-банк (1..4) | CF=1, A = ERR_*
; -------------------------------------------------------------------
mgr_alloc_block_impl:
    push de
    push hl
    ld e, b                     ; E = hint
    ld d, c                     ; D = owner_id

    call find_block_with_hint
    jr nc, @got_blk

    bit 7, e
    jr nz, @err_sbank

    ld e, 0
    call find_block_with_hint
    jr nc, @got_blk

    pop hl
    pop de
    ld a, ERR_NO_MEMORY
    scf
    ret

@err_sbank:
    pop hl
    pop de
    ld a, ERR_NO_SBANK
    scf
    ret

@got_blk:
    push af                     ; A = первый сегмент блока (blk * 4)
    ld b, 4
    ld h, a
@mark4:
    ld a, h
    push bc
    ld c, d
    call mark_seg_used
    pop bc
    inc h
    djnz @mark4

    call rebuild_sbank_counters
    pop af                      ; A = first_seg
    ld c, a
    rrca
    rrca
    and 0x03
    inc a
    ld b, a                     ; B = 1..4
    ld a, c
    pop hl
    pop de
    and a
    ret

; -------------------------------------------------------------------
; +30 retain_seg: A = segment (увеличивает seg_refs)
; +33 release_seg: A = segment, C = caller_owner
; -------------------------------------------------------------------
mgr_retain_seg_impl:
    push bc
    push de
    push hl
    ld c, a
    ld b, 0
    ld hl, seg_owner
    add hl, bc
    ld a, (hl)
    or a
    jr z, @not_owner            ; нельзя retain свободного
    ld hl, seg_refs
    add hl, bc
    inc (hl)
    pop hl
    pop de
    pop bc
    xor a
    ret
@not_owner:
    pop hl
    pop de
    pop bc
    ld a, ERR_NOT_OWNER
    scf
    ret

mgr_release_seg_impl:
    push bc
    push de
    push hl
    ld d, a                     ; D = segment

    ld e, c                     ; E = caller_owner
    ld c, d
    ld b, 0
    ld hl, seg_owner
    add hl, bc
    ld a, (hl)
    or a
    jr z, @not_owner
    cp e
    jr nz, @not_owner
    ld hl, seg_refs
    add hl, bc
    ld a, (hl)
    or a
    jr z, @free_now
    dec (hl)
    jr nz, @done_ok
    @free_now:
    ld hl, seg_owner
    add hl, bc
    ld (hl), OWNER_FREE
    ld a, d
    call clear_bit_bitmap
    ld hl, (free_count)
    inc hl
    ld (free_count), hl
    ld hl, (alloc_count)
    dec hl
    ld (alloc_count), hl
    call rebuild_sbank_counters
    @done_ok:
    pop hl
    pop de
    pop bc
    xor a
    ret
    @not_owner:
    pop hl
    pop de
    pop bc
    ld a, ERR_NOT_OWNER
    scf
    ret
    ; ===================================================================
    ; ВНУТРЕННИЕ ХЕЛПЕРЫ АЛЛОКАТОРА
    ; ===================================================================
    ; E = hint, C = 1 (искать только в частично занятых блоках) / 0 (в любых)
    find_seg_with_hint:
    ld b, 0                     ; B = номер блока 0..63
    @blk_loop:
    ld a, b
    call match_block_sbank
    jr nz, @next_blk
    ld a, b
    call get_block_nibble       ; A = 4-битная маска занятости блока (0..15)
    cp 0x0F
    jr z, @next_blk             ; блок полностью занят
    bit 0, c
    jr z, @scan_4
    or a
    jr z, @next_blk             ; в проходе 1 пропускаем пустые (0) блоки
    @scan_4:
    ld a, b
    add a, a
    add a, a
    ld d, a                     ; D = seg0
    ld h, 4
    @seg_loop:
    ld a, d
    call is_seg_busy
    jr z, @found
    inc d
    dec h
    jr nz, @seg_loop
    @next_blk:
    inc b
    ld a, b
    cp BLOCK_COUNT
    jr c, @blk_loop
    scf
    ret
    @found:
    ld a, d
    and a
    ret
find_block_with_hint:
    ld b, 0
    @loop:
    ld a, b
    call match_block_sbank
    jr nz, @next
    ld a, b
    call get_block_nibble
    or a
    jr z, @found
@next:
    inc b
    ld a, b
    cp BLOCK_COUNT
    jr c, @loop
    scf
    ret
@found:
    ld a, b
    add a, a
    add a, a
    ret

; A = block (0..63), E = hint -> Z=1 если подходит
match_block_sbank:
    and 0x03                    ; S-банк блока 0..3
    inc a                       ; 1..4
    ld l, a
    ld a, e
    and 0x07
    ret z                       ; SBANK_ANY -> Z=1
    bit 6, e                    ; SBANK_AVOID?
    jr nz, @avoid
    cp l
    ret
    @avoid:
    cp l
    jr z, @no_match
    xor a                       ; Z=1
    ret
    @no_match:
    or 1                        ; Z=0
    ret
    ; A = block (0..63) -> A = полубайт занятости (0..15)
get_block_nibble:
    push bc
    push de                  
    push hl
    ld c, a
    srl a
    ld l, a
    ld h, 0
    ld de, seg_bitmap
    add hl, de
    ld a, (hl)
    bit 0, c
    jr z, @low
    rrca
    rrca
    rrca
    rrca
@low:
    and 0x0F
    pop hl
    pop de
    pop bc
    ret
    ; A = segment -> Z=1 если свободен, Z=0 если занят
    is_seg_busy:
    push bc
    push de                     ; callers keep loop counters in D/E
    push hl
    ld c, a
    srl a
    srl a
    srl a
    ld l, a
    ld h, 0
    ld de, seg_bitmap
    add hl, de
    ld a, c
    and 0x07
    call bit_to_mask
    and (hl)
    pop hl
    pop de
    pop bc
    ret
    mark_seg_used:
    push bc
    push de
    push hl
    ld d, a                     ; segment
    ld e, c                     ; owner
    ld c, d
    ld b, 0
    ld hl, seg_owner
    add hl, bc
    ld (hl), e
    ld hl, seg_refs
    add hl, bc
    ld (hl), 1
    ld a, d
    call set_bit_bitmap
    ld hl, (free_count)
    dec hl
    ld (free_count), hl
    ld hl, (alloc_count)
    inc hl
    ld (alloc_count), hl
    pop hl
    pop de
    pop bc
    ret
    set_bit_bitmap:
    push bc
    push de
    push hl
    ld c, a
    srl a
    srl a
    srl a
    ld l, a
    ld h, 0
    ld de, seg_bitmap
    add hl, de
    ld a, c
    and 0x07
    call bit_to_mask
    or (hl)
    ld (hl), a
    pop hl
    pop de
    pop bc
    ret
    clear_bit_bitmap:
    push bc
    push de
    push hl
    ld c, a
    srl a
    srl a
    srl a
    ld l, a
    ld h, 0
    ld de, seg_bitmap
    add hl, de
    ld a, c
    and 0x07
    call bit_to_mask
    cpl
    and (hl)
    ld (hl), a
    pop hl
    pop de
    pop bc
    ret
    bit_to_mask:
    ld b, a
    ld a, 1
    ret z
    @sh:
    add a, a
    djnz @sh
    ret
    rebuild_sbank_counters:
    push bc
    push de
    push hl
    xor a
    ld hl, sbank_free
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    ld hl, sbank_blk_free
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    inc hl
    ld (hl), a
    ld b, 0
    @loop:
    ld a, b
    call get_block_nibble       ; A = 0..15 (1 = занят)
    ld e, a
    or a
    jr nz, @not_empty_blk
    ; Целый блок свободен -> +1 к sbank_blk_free[b & 3]
    ld a, b
    and 0x03
    ld c, a
    ld d, 0
    ld hl, sbank_blk_free
    add hl, de
    inc (hl)
    @not_empty_blk:
    ; Считаем нулевые биты в младших 4 битах E -> добавляем к sbank_free[b & 3]
    ld c, 0
    ld d, 4
    @bit_cnt:
    bit 0, e
    jr nz, @is_one
    inc c
    @is_one:
    srl e
    dec d
    jr nz, @bit_cnt
    ld a, b
    and 0x03
    ld e, a
    ld d, 0
    ld hl, sbank_free
    add hl, de
    ld a, (hl)
    add a, c
    ld (hl), a
    inc b
    ld a, b
    cp BLOCK_COUNT
    jr c, @loop
    pop hl
    pop de
    pop bc
    ret
section OVL_ENV_P1
mgr_init_impl:
    push bc
    push de
    push hl
    push ix

    ld a, i                    ; read twice: on an NMOS Z80, LD A,I gives
    jp pe, @iff2_ok1           ; P/V = 0 if an INT is accepted during it
    ld a, i
@iff2_ok1:
    push af
    di

    ; Обнуляем bitmap, owner, refs
    ld hl, seg_bitmap
    ld de, seg_bitmap + 1
    ld (hl), 0
    ld bc, BITMAP_SIZE - 1
    ldir

    ld hl, seg_owner
    ld de, seg_owner + 1
    ld (hl), OWNER_FREE
    ld bc, SEG_COUNT - 1
    ldir

    ld hl, seg_refs
    ld de, seg_refs + 1
    ld (hl), 0
    ld bc, SEG_COUNT - 1
    ldir

    ld hl, SEG_COUNT
    ld (free_count), hl
    ld hl, 0
    ld (alloc_count), hl

    ; Помечаем системный резерв из sys_reserve_table
    ld ix, sys_reserve_table
@res_range:
    ld a, (ix + 0)
    cp 0xFF
    jr z, @res_done
    ld d, a                     ; D = start
    ld e, (ix + 1)              ; E = end
@res_loop:
    ld a, d
    ld c, OWNER_SYSTEM
    call mark_seg_used
    ld a, d
    cp e
    jr z, @next_range
    inc d
    jr @res_loop
@next_range:
    inc ix
    inc ix
    jr @res_range

@res_done:
    call rebuild_sbank_counters

    pop af
    jp po, @done
    ei
@done:
    pop ix
    pop hl
    pop de
    pop bc
    xor a
    ret

; -------------------------------------------------------------------
; +6 deinit / uninstall
; -------------------------------------------------------------------
mgr_deinit_impl:
    jp mgr_init_impl

; -------------------------------------------------------------------
; +9 get_info -> HL = DriverInfo
; -------------------------------------------------------------------
mgr_get_info_impl:
    ld hl, mgr_info_block
    xor a
    ret

; -------------------------------------------------------------------
; +12 command: A = cmd, HL = param
;   0x20 (MMU_MGR_CMD_INFO): копирует 10 байт статистики в (HL)
; -------------------------------------------------------------------
mgr_command_impl:
    cp MMU_MGR_CMD_INFO
    jr z, @cmd_info
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_info:
    push bc
    push de
    ex de, hl                   ; DE = буфер назначения
    ld hl, (free_count)
    ld a, l
    ld (de), a
    inc de
    ld a, h
    ld (de), a
    inc de

    ld hl, sbank_free
    ld bc, 4
    ldir
    ld hl, sbank_blk_free
    ld bc, 4
    ldir

    ex de, hl
    pop de
    pop bc
    xor a
    ret

; -------------------------------------------------------------------
; +15..+21 Legacy C-интерфейс (совместимость со старым кодом)
; -------------------------------------------------------------------
mgr_alloc_compat:
    or a
    jr z, @bad
    dec a
    jr nz, @multi
    ld b, 0
    ld c, OWNER_SYSTEM
    call mgr_alloc_seg_impl
    ret c
    ret
@multi:
    inc a
    ld c, a                     ; C = count
    push bc
    push de
    push hl
    ld b, 0                     ; текущий сегмент 0..255
    ld d, 0                     ; счётчик подряд
    ld e, 0                     ; начало серии
@scan:
    ld a, b
    call is_seg_busy
    jr nz, @reset_run
    ld a, d
    or a
    jr nz, @inc_run
    ld e, b
@inc_run:
    inc d
    ld a, d
    cp c
    jr z, @found_run
    jr @next_scan
@reset_run:
    ld d, 0
@next_scan:
    inc b
    jr nz, @scan
    pop hl
    pop de
    pop bc
@bad:
    ld a, ERR_NO_MEMORY
    scf
    ret
@found_run:
    ld d, e                     ; D = start
@mark_loop:
    ld a, d
    push bc
    ld c, OWNER_SYSTEM
    call mark_seg_used
    pop bc
    inc d
    dec c
    jr nz, @mark_loop
    call rebuild_sbank_counters
    ld a, e
    pop hl
    pop de
    pop bc
    and a
    ret

mgr_free_compat:
    ; Вход: A = start, B = count (C-обёртка mmu_free(start, count))
    ld c, a                     ; C = start
    ld a, b
    or a
    ret z                       ; count == 0
    ld d, c                     ; D = start
@floop:
    push bc                     ; B = count, сохранить
    ld a, d
    ld c, OWNER_SYSTEM
    call mgr_release_seg_impl
    pop bc
    inc d
    djnz @floop
    xor a
    ret

