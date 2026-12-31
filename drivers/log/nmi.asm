; =============================================================================
; NMI.ASM - Автономный обработчик NMI (0066h) и примитивы отладочного порта 0xE4
; Не вызывает драйверы, DRV_VTABLE и оверлеи. Работает при любом состоянии ОЗУ/стека.
; =============================================================================

module nmi_handler

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/dbg.inc"

EXTERN env_current_id, env_fn, __scr_font_data

PUBLIC nmi_entry
PUBLIC dbg_putc, dbg_puts, dbg_hex8, dbg_hex16

SECTION DRV_DATA

nmi_tmp_a:      db 0
nmi_cause:      db 0
nmi_af:         dw 0
nmi_bc:         dw 0
nmi_de:         dw 0
nmi_hl:         dw 0
nmi_ix:         dw 0
nmi_iy:         dw 0
nmi_sp:         dw 0
nmi_ret_pc:     dw 0
nmi_af2:        dw 0
nmi_bc2:        dw 0
nmi_de2:        dw 0
nmi_hl2:        dw 0
nmi_i_reg:      db 0
nmi_f0:         db 0
nmi_f1:         db 0
nmi_sup_d:      db 0
nmi_usr_d:      db 0
nmi_env_id:     db 0
nmi_env_fn:     db 0
nmi_sbank:      ds 4
nmi_ubank:      ds 4
nmi_stack:      ds 32
nmi_stack_top:

SECTION DRV_CODE

dbg_putc:
    out (DBG_PORT_DATA), a
    ret

SECTION code_compiler

dbg_puts:
    ld a, (hl)
    or a
    ret z
    out (DBG_PORT_DATA), a
    inc hl
    jr dbg_puts

dbg_hex8:
    push af
    rrca
    rrca
    rrca
    rrca
    call @nib
    pop af
@nib:
    and 0x0F
    add a, 0x90
    daa
    adc a, 0x40
    daa
    out (DBG_PORT_DATA), a
    ret

dbg_hex16:
    ld a, h
    call dbg_hex8
    ld a, l
    jp dbg_hex8

nmi_entry:
    ld (nmi_tmp_a), a
    ld a, '!'
    out (DBG_PORT_DATA), a
    ; Окно 0 = slot 3 (ROM 0x00), Окно 1 = slot 2 (OVL_VBUF_P1 0xB0 -> __scr_font_data @ 0x4000),
    ; Окно 2 = slot 3 (ROM 0x02 -> код nmi_entry @ 0x9Bxx), Окно 3 = slot 3 (ROM 0x03)
    ld a, 0xFF
    out (MMU_PORT_SUPER_SLOT), a
    ld a, 0xB0
    out (MMU_PORT_BANK_1), a
    ld a, 0x02
    out (MMU_PORT_BANK_2), a
    ld (nmi_sp), sp
    ld sp, nmi_stack_top

    ld a, (nmi_tmp_a)
    push af
    ld (nmi_bc), bc
    ld (nmi_de), de
    ld (nmi_hl), hl
    ld (nmi_ix), ix
    ld (nmi_iy), iy
    pop hl
    ld (nmi_af), hl

    ex af, af'
    push af
    pop hl
    ld (nmi_af2), hl
    ex af, af'
    exx
    ld (nmi_bc2), bc
    ld (nmi_de2), de
    ld (nmi_hl2), hl
    exx
    ld a, i
    ld (nmi_i_reg), a

    in a, (NMI_PORT_CTRL)
    ld (nmi_cause), a
    in a, (MMU_PORT_CTRL)
    ld (nmi_f0), a
    in a, (MMU_PORT_EXIT)
    ld (nmi_f1), a
    in a, (MMU_PORT_INT_OFF)
    ld (nmi_sup_d), a
    in a, (MMU_PORT_USER_INT_OFF)
    ld (nmi_usr_d), a

    in a, (MMU_PORT_BANK_0)
    ld (nmi_sbank + 0), a
    in a, (MMU_PORT_BANK_1)
    ld (nmi_sbank + 1), a
    in a, (MMU_PORT_BANK_2)
    ld (nmi_sbank + 2), a
    in a, (MMU_PORT_BANK_3)
    ld (nmi_sbank + 3), a

    in a, (MMU_PORT_USER_BANK_0)
    ld (nmi_ubank + 0), a
    in a, (MMU_PORT_USER_BANK_1)
    ld (nmi_ubank + 1), a
    in a, (MMU_PORT_USER_BANK_2)
    ld (nmi_ubank + 2), a
    in a, (MMU_PORT_USER_BANK_3)
    ld (nmi_ubank + 3), a

    ld a, (env_current_id)
    ld (nmi_env_id), a
    ld a, (env_fn)
    ld (nmi_env_fn), a

    ld hl, 0
    ld (nmi_ret_pc), hl
    ld a, (nmi_f1)
    bit 2, a
    jr z, @skip_stack_pc
    ld hl, (nmi_sp)
    ld a, h
    cp 0x40
    jr c, @skip_stack_pc
    cp 0xFF
    jr nc, @skip_stack_pc
    ld e, (hl)
    inc hl
    ld d, (hl)
    ld (nmi_ret_pc), de
@skip_stack_pc:

    ld hl, str_nmi_hdr
    call dbg_puts
    ld a, (nmi_cause)
    call dbg_hex8
    ld hl, str_nmi_pc
    call dbg_puts
    ld hl, (nmi_ret_pc)
    call dbg_hex16
    ld hl, str_nmi_sp
    call dbg_puts
    ld hl, (nmi_sp)
    call dbg_hex16
    ld hl, str_nmi_mode
    call dbg_puts
    ld a, (nmi_f1)
    bit 2, a
    ld hl, str_super
    jr nz, @m_pr
    ld hl, str_user
@m_pr:
    call dbg_puts

    ld hl, str_nmi_regs1
    call dbg_puts
    ld hl, (nmi_af)
    call dbg_hex16
    ld hl, str_bc
    call dbg_puts
    ld hl, (nmi_bc)
    call dbg_hex16
    ld hl, str_de
    call dbg_puts
    ld hl, (nmi_de)
    call dbg_hex16
    ld hl, str_hl
    call dbg_puts
    ld hl, (nmi_hl)
    call dbg_hex16

    ld hl, str_nmi_regs2
    call dbg_puts
    ld hl, (nmi_ix)
    call dbg_hex16
    ld hl, str_iy
    call dbg_puts
    ld hl, (nmi_iy)
    call dbg_hex16
    ld hl, str_env
    call dbg_puts
    ld a, (nmi_env_id)
    call dbg_hex8
    ld hl, str_fn
    call dbg_puts
    ld a, (nmi_env_fn)
    call dbg_hex8
    ld hl, str_depth
    call dbg_puts
    ld a, (nmi_sup_d)
    call dbg_hex8
    ld a, '/'
    call dbg_putc
    ld a, (nmi_usr_d)
    call dbg_hex8

    ld hl, str_sbanks
    call dbg_puts
    ld hl, nmi_sbank
    call nmi_dump4
    ld hl, str_ubanks
    call dbg_puts
    ld hl, nmi_ubank
    call nmi_dump4
    ld hl, str_crlf
    call dbg_puts

    call nmi_init_monochrome

    ld bc, 0x0101
    ld hl, str_scr_title
    call nmi_scr_puts
    ld a, (nmi_cause)
    call nmi_scr_hex8
    ld hl, str_scr_title2
    call nmi_scr_puts

    ld bc, 0x0301
    ld hl, str_scr_pc
    call nmi_scr_puts
    ld hl, (nmi_ret_pc)
    call nmi_scr_hex16
    ld hl, str_scr_sp
    call nmi_scr_puts
    ld hl, (nmi_sp)
    call nmi_scr_hex16
    ld hl, str_scr_mode
    call nmi_scr_puts
    ld a, (nmi_f1)
    bit 2, a
    ld hl, str_super
    jr nz, @sm_pr
    ld hl, str_user
@sm_pr:
    call nmi_scr_puts

    ld bc, 0x0401
    ld hl, str_scr_sb
    call nmi_scr_puts
    ld hl, nmi_sbank
    call nmi_scr_dump4
    ld hl, str_scr_ub
    call nmi_scr_puts
    ld hl, nmi_ubank
    call nmi_scr_dump4

    ld bc, 0x0501
    ld hl, str_scr_env
    call nmi_scr_puts
    ld a, (nmi_env_id)
    call nmi_scr_hex8
    ld hl, str_scr_fn
    call nmi_scr_puts
    ld a, (nmi_env_fn)
    call nmi_scr_hex8
    ld hl, str_scr_dep
    call nmi_scr_puts
    ld a, (nmi_sup_d)
    call nmi_scr_hex8
    ld a, '/'
    call nmi_scr_putc
    ld a, (nmi_usr_d)
    call nmi_scr_hex8

    ld bc, 0x0701
    ld hl, str_scr_af
    call nmi_scr_puts
    ld hl, (nmi_af)
    call nmi_scr_hex16
    ld hl, str_bc
    call nmi_scr_puts
    ld hl, (nmi_bc)
    call nmi_scr_hex16
    ld hl, str_de
    call nmi_scr_puts
    ld hl, (nmi_de)
    call nmi_scr_hex16
    ld hl, str_hl
    call nmi_scr_puts
    ld hl, (nmi_hl)
    call nmi_scr_hex16

    ld bc, 0x0801
    ld hl, str_scr_ix
    call nmi_scr_puts
    ld hl, (nmi_ix)
    call nmi_scr_hex16
    ld hl, str_iy
    call nmi_scr_puts
    ld hl, (nmi_iy)
    call nmi_scr_hex16

    ld bc, 0x0A01
    ld hl, str_halted
    call nmi_scr_puts

@halt_loop:
    di
    halt
    jr @halt_loop

nmi_dump4:
    ld b, 4
@d4_lp:
    ld a, ' '
    call dbg_putc
    ld a, (hl)
    inc hl
    call dbg_hex8
    djnz @d4_lp
    ret

nmi_init_monochrome:
    ld a, MMIO_PAGE_PALETTE
    out (MMU_PORT_MMIO_PAGE), a
    xor a
    out (PALETTE_REG_CTRL), a
    out (PALETTE_REG_INDEX), a
    out (PALETTE_REG_DATA_LO), a
    out (PALETTE_REG_DATA_HI), a
    ld a, 1
    out (PALETTE_REG_INDEX), a
    ld a, 0xFF
    out (PALETTE_REG_DATA_LO), a
    ld a, 0x0F
    out (PALETTE_REG_DATA_HI), a

    ld hl, nmi_crtc_mono
    ld b, 16
    ld c, CRTC_PORT_ADDR
@c_lp:
    ld a, (hl)
    out (c), a
    inc hl
    inc c
    ld a, (hl)
    out (c), a
    dec c
    inc hl
    djnz @c_lp

    ld a, 0xF4                  ; slot 3 + bank 0xF4 = phys 0xFD0000 (MM_TEXT_PHYS)
    out (MMU_PORT_BANK_2), a
    ld hl, 0x8000
    ld de, 0x8001
    ld bc, 0x3FFF
    ld (hl), 0
    ldir
    ld a, 0x02
    out (MMU_PORT_BANK_2), a
    ret

nmi_scr_putc:
    push hl
    push de
    push bc
    sub 0x20
    jr nc, nsp_ch_ok
    xor a
nsp_ch_ok:

    ld l, a
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    ld de, __scr_font_data
    add hl, de
    ex de, hl

    ld l, b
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
    add hl, bc
    pop bc
    push bc
    ld b, 0
    add hl, bc
    ld bc, 0x8000
    add hl, bc

    ld a, 0xF4
    out (MMU_PORT_BANK_2), a
    ld b, 8
nsp_g_lp:
    ld a, (de)
    ld (hl), a
    inc de
    push de
    ld de, 80
    add hl, de
    pop de
    djnz nsp_g_lp
    ld a, 0x02
    out (MMU_PORT_BANK_2), a

    pop bc
    inc c
    pop de
    pop hl
    ret

nmi_scr_puts:
    ld a, (hl)
    or a
    ret z
    inc hl
    call nmi_scr_putc
    jp nmi_scr_puts

nmi_scr_hex8:
    push af
    rrca
    rrca
    rrca
    rrca
    call @snib
    pop af
@snib:
    and 0x0F
    add a, 0x90
    daa
    adc a, 0x40
    daa
    jp nmi_scr_putc

nmi_scr_hex16:
    ld a, h
    call nmi_scr_hex8
    ld a, l
    jp nmi_scr_hex8

nmi_scr_dump4:
    ld d, 4
nsp_sd4:
    ld a, ' '
    call nmi_scr_putc
    ld a, (hl)
    inc hl
    call nmi_scr_hex8
    dec d
    jr nz, nsp_sd4
    ret

nmi_crtc_mono:
    db 0x00, 63, 0x01, 40, 0x02, 46, 0x03, 142, 0x04, 38
    db 0x05, 0,  0x06, 25, 0x07, 30, 0x08, 0,   0x09, 7
    db 0x0C, 0,  0x0D, 0,  0x12, 0x10, 0x13, MM_TEXT_PAGE, 0x14, 0x01, 0x15, 0x00

str_nmi_hdr:    db 13, 10, "*** NMI CAUSE=", 0
str_nmi_pc:     db " PC=", 0
str_nmi_sp:     db " SP=", 0
str_nmi_mode:   db " MODE=", 0
str_super:      db "SUPER", 0
str_user:       db "USER", 0
str_nmi_regs1:  db 13, 10, "AF=", 0
str_bc:         db " BC=", 0
str_de:         db " DE=", 0
str_hl:         db " HL=", 0
str_nmi_regs2:  db 13, 10, "IX=", 0
str_iy:         db " IY=", 0
str_env:        db " ENV=", 0
str_fn:         db " FN=", 0
str_depth:      db " DEPTH=", 0
str_sbanks:     db 13, 10, "SBANKS:", 0
str_ubanks:     db " UBANKS:", 0
str_crlf:       db 13, 10, 0

str_scr_title:  db "*** NMI ", 0
str_scr_title2: db ": FATAL HARDWARE/MMU TRAP ***", 0
str_scr_pc:     db "PC=", 0
str_scr_sp:     db "  SP=", 0
str_scr_mode:   db "  MODE=", 0
str_scr_sb:     db "SBANKS:", 0
str_scr_ub:     db "  UBANKS:", 0
str_scr_env:    db "ENV=", 0
str_scr_fn:     db "  FN=", 0
str_scr_dep:    db "  DEPTH=", 0
str_scr_af:     db "AF=", 0
str_scr_ix:     db "IX=", 0
str_scr_iy:     db "  IY=", 0
str_halted:     db "SYSTEM HALTED", 0
