; ==============================================================================
; MMU_COPY.ASM - copy a linear byte range between two chains of segments
; ==============================================================================
; Level 2 (MMU layer): the caller gives segment numbers. Only mechanical checks
; here (chain lengths, offsets, length, flags); handles, rights and owners are
; checked by the caller (env.asm, syscall 0x15).
;
; Descriptor (kernel memory, page 3 or any page the caller can see):
;   +0  u8   src_n      1..SG_MAX_CHAIN
;   +1  u8   dst_n      1..SG_MAX_CHAIN
;   +2  u16  src_off    linear offset in the source chain
;   +4  u16  dst_off    linear offset in the destination chain
;   +6  u16  len        1..FFFFh bytes; 0 = 65536
;   +8  u8   flags      bit 0 = software path (not implemented: ERR_NOT_SUPPORTED)
;   +9  u8[src_n]       source segments
;   +9+src_n u8[dst_n]  destination segments
;
; One loop with a cursor on each side: every piece is the largest run that
; stays inside one source and one destination segment, sent as one DMA
; request. The queue completes in order, so only the last ticket is waited
; for. Everything is checked before the first request, and a full queue means
; waiting, so the copy is all or nothing. Overlapping ranges: undefined.
; ==============================================================================

module mmu_copy

include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

EXTERN __mmu_seg_to_phys, __dmaq_submit, __dmaq_wait

PUBLIC mmu_seg_copy_impl

defc SG_MAX_CHAIN = 8
defc SG_HDR       = 9

; -----------------------------------------------------------------------------

SECTION DRV_DATA

sg_hdr:     ds SG_HDR           ; copy of the header: n's, offsets, len, flags
sg_sptr:    dw 0                ; -> current source segment in the chain
sg_spos:    dw 0                ; offset inside it (0..3FFFh)
sg_dptr:    dw 0
sg_dpos:    dw 0
sg_len:     dw 0                ; bytes left (0 = 65536 before the first piece)
sg_n:       dw 0                ; this piece
sg_ticket:  db 0                ; last DMA ticket (0 = none yet)
sg_count:   db 0                ; DMA requests sent
sg_req:     ds 16               ; dma_req_t: src, dst, width, height=1, strides 0, key 0, mode 0 (copy)

if ($ & 1)
    db 0
endif

; -----------------------------------------------------------------------------

SECTION DRV_CODE

; HL -> descriptor -> CF = 0, A = DMA requests | CF = 1, A = ERR_*
; Keeps BC, DE, HL, IX, IY.
mmu_seg_copy_impl:
    push bc
    push de
    push hl
    ld de, sg_hdr
    ld bc, SG_HDR
    ldir                        ; HL -> source chain
    ld a, (sg_hdr + 8)          ; flags: bit 0 = software path (not yet),
    or a                        ; the others reserved
    ld a, ERR_NOT_SUPPORTED
    jp nz, @err
    ld a, (sg_hdr + 0)
    ld de, (sg_hdr + 2)
    ld bc, sg_sptr
    call side                   ; checks, and the source cursor
    jp c, @err
    ld a, (sg_hdr + 1)
    ld de, (sg_hdr + 4)
    ld bc, sg_dptr
    call side                   ; HL was left at the destination chain
    jp c, @err
    ld hl, (sg_hdr + 6)
    ld (sg_len), hl
    xor a
    ld (sg_ticket), a
    ld (sg_count), a
    ld hl, sg_req + 8           ; height 1, strides 0, key 0, mode 0
    ld (hl), 1
    ld b, 7
@clr:
    inc hl
    ld (hl), a
    djnz @clr

@loop:
    ; n = min(4000h - spos, 4000h - dpos, len)
    ld hl, 0x4000
    ld de, (sg_spos)
    or a
    sbc hl, de
    ld b, h
    ld c, l
    ld hl, 0x4000
    ld de, (sg_dpos)
    sbc hl, de                  ; CF = 0 from the first SBC
    call min_hl_bc
    ld bc, (sg_len)
    ld a, b
    or c
    call nz, min_hl_bc          ; len 0 (65536) is never the smallest
    ld (sg_n), hl
    ld (sg_req + 6), hl
    ld hl, sg_sptr
    ld de, sg_req + 0
    call phys
    ld hl, sg_dptr
    ld de, sg_req + 3
    call phys

@submit:
    ld hl, sg_req
    call __dmaq_submit          ; copies the request into the queue
    jr nc, @sent
    ld a, (sg_ticket)           ; queue full: wait for our last one, retry
    call __dmaq_wait
    jr @submit
@sent:
    ld (sg_ticket), a
    ld hl, sg_count
    inc (hl)

    ld de, (sg_n)
    ld hl, sg_spos
    call advance
    ld hl, sg_dpos
    call advance
    ld hl, (sg_len)
    or a
    sbc hl, de
    ld (sg_len), hl
    ld a, h
    or l
    jr nz, @loop

    ld a, (sg_ticket)
    call __dmaq_wait
    ld a, (sg_count)
    and a
    jr @out
@err:
    scf
@out:
    pop hl
    pop de
    pop bc
    ret

; A = n, DE = offset, HL -> chain, BC -> cursor (ptr, pos); len from sg_hdr.
; Checks n (1..SG_MAX_CHAIN) and that offset .. offset + len - 1 stays in the
; n segments; sets the cursor. -> HL = chain + n | CF = 1, A = ERR_INVALID_PARAM
side:
    push hl
    dec a
    cp SG_MAX_CHAIN
    jr nc, @bad
    inc a
    push af                     ; n
    ld hl, (sg_hdr + 6)
    dec hl                      ; len - 1 (0 -> FFFFh = 65536 - 1)
    add hl, de                  ; last byte, 17 bits: CF = bit 16
    ld a, 0
    adc a, a
    add a, a
    add a, a
    ld l, a
    ld a, h
    rlca
    rlca
    and 3
    or l                        ; index of the segment of the last byte
    pop hl                      ; H = n
    cp h
    jr nc, @bad
    ld a, h                     ; n
    pop hl                      ; chain
    push hl
    push af
    ld a, d                     ; cursor: chain + (off >> 14), off & 3FFFh
    rlca
    rlca
    and 3
    call add_hl_a
    ld a, l
    ld (bc), a
    inc bc
    ld a, h
    ld (bc), a
    inc bc
    ld a, e
    ld (bc), a
    inc bc
    ld a, d
    and 0x3F
    ld (bc), a
    pop af
    pop hl
    jr add_hl_a                 ; HL = chain + n (CF = 0)
@bad:
    pop hl
    ld a, ERR_INVALID_PARAM
    scf
    ret

; HL = HL + A (CF = 0)
add_hl_a:
    add a, l
    ld l, a
    adc a, h
    sub l
    ld h, a
    or a
    ret

; HL -> cursor (ptr, pos), DE -> 3 bytes of sg_req: the physical address
phys:
    push de
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld a, (de)                  ; segment
    ld e, (hl)
    inc hl
    ld d, (hl)
    ex de, hl                   ; HL = pos
    call __mmu_seg_to_phys      ; -> E:HL
    ld a, e
    ex de, hl
    pop hl
    ld (hl), e
    inc hl
    ld (hl), d
    inc hl
    ld (hl), a
    ret

; HL -> pos (sg_spos / sg_dpos, the chain pointer two bytes before),
; DE = n: pos += n; at the end of the segment, pos = 0 and the next one
advance:
    ld a, (hl)
    add a, e
    ld (hl), a
    inc hl
    ld a, (hl)
    adc a, d
    ld (hl), a
    cp 0x40
    ret nz
    xor a
    ld (hl), a
    dec hl
    ld (hl), a
    dec hl
    dec hl                      ; -> the chain pointer
    inc (hl)
    ret nz
    inc hl
    inc (hl)
    ret

; HL = min(HL, BC)
min_hl_bc:
    or a
    sbc hl, bc
    add hl, bc
    ret c
    ld h, b
    ld l, c
    ret
