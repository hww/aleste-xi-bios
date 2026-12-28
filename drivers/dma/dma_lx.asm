include "inc/bios/vhook.inc"
; =============================================================================
; DMA_LX.ASM - DMA / blitter del modo LX (pagina MMIO 6, FF0300) - Spec v1.2
; =============================================================================

module dma_lx

include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

defc PORT_MMIO_PAGE     = 0xEA          ; MMU v4a: MMIO page of the supervisor (before, F1h)
defc PORT_SUPER_SLOT    = 0xEB      ; mapper v3: SLOT_SUPER
defc PORT_BANK_BASE     = 0xEC      ; SUPER_MAPPER_0..3 (one per page)
EXTERN ovl_depth, ovl_p1_caller
defc DMA_PAGE           = 6
defc DMA_CTRL           = 0x00
defc DMA_STATUS         = 0x01
defc DMA_SRC            = 0x02
defc DMA_KEY            = 0x10

; Команды устройства для __dma_command (диапазон 0x20..0xFF по Spec §7.2)
defc DMA_CMD_SET_IRQ    = CMD_SYSTEM_BASE + 0 ; 0x70
defc DMA_CMD_ACK_IRQ    = CMD_SYSTEM_BASE + 1 ; 0x71
defc MMU_MGR_CMD_INFO   = CMD_MMU_BASE + 2    ; 0x62

EXTERN __irq_off, __irq_on

PUBLIC __dma_lx_vtable

SECTION DRV_VTABLE
align 32

__dma_lx_vtable:
    VHOOK_DIRECT dma_lx_detect        ; +0  detect
    VHOOK_DIRECT dma_lx_install       ; +3  init / install
    VHOOK_DIRECT dma_lx_get_info      ; +6  get_info (совместимость со старым dma.asm)
    VHOOK_DIRECT dma_lx_command       ; +9  command
    VHOOK_DIRECT dma_lx_uninstall     ; +12 deinit / uninstall
    VHOOK_DIRECT dma_lx_start         ; +15 start
    VHOOK_DIRECT dma_lx_wait          ; +18 wait
    VHOOK_DIRECT dma_lx_busy          ; +21 busy
    VHOOK_DIRECT dma_lx_phys          ; +24 phys

SECTION DRV_DATA

dma_irq_mask:   db 0                 ; 0x00 или 0x08 (bit 3 DMA_CTRL)

info:
    dw info_name
    db 1, 2
    dw API_STATIC_BIT | API_USES_DMA_BIT | API_HAS_IRQ_BIT
    db 0, 0
info_name:
    db "DMA LX blitter v1.2", 0

if ($ & 1)
    db 0
endif

SECTION DRV_CODE

dma_lx_detect:
    ld a, DMA_PAGE
    out (PORT_MMIO_PAGE), a
    in a, (DMA_KEY)
    ld c, a
    ld a, 0xC3
    out (DMA_KEY), a
    in a, (DMA_KEY)
    ld b, a
    ld a, c
    out (DMA_KEY), a
    ld a, b
    cp 0xC3
    ld a, 1
    jr z, @ok
    xor a
    ld a, ERR_NO_DEVICE
    scf
    ret
@ok:
    and a
    ret

dma_lx_install:
    call dma_lx_wait
    xor a
    ld (dma_irq_mask), a
    ld a, DMA_PAGE
    out (PORT_MMIO_PAGE), a
    ld a, 1
    out (DMA_STATUS), a
    xor a
    ret

dma_lx_uninstall:
    xor a
    ld (dma_irq_mask), a
    jp dma_lx_wait

dma_lx_get_info:
    ld hl, info
    xor a
    ret

; ---- command: A = cmd, HL = param
dma_lx_command:
    cp DMA_CMD_SET_IRQ
    jr z, @set_irq
    cp DMA_CMD_ACK_IRQ
    jr z, @ack_irq
    ld a, ERR_NOT_SUPPORTED
    scf
    ret

@set_irq:
    ld a, l
    or a
    jr z, @irq_off
    ld a, 0x08                  ; bit 3 DMA_CTRL
@irq_off:
    ld (dma_irq_mask), a
    xor a
    ret

@ack_irq:
    ld a, DMA_PAGE
    out (PORT_MMIO_PAGE), a
    ld a, 1
    out (DMA_STATUS), a
    xor a
    ret

; ---- HL = peticion de 16 bytes
dma_lx_start:
    call __irq_off
    push hl
    call dma_lx_wait
    pop hl
    ld c, DMA_SRC
    ld b, 15
st_loop:
    ld a, (hl)
    out (c), a
    inc hl
    inc c
    djnz st_loop
    ld a, (hl)                  ; modo
    and 0x03
    add a, a
    ld b, a
    ld a, (dma_irq_mask)        ; 0x00 или 0x08
    or b
    or 0x01                     ; start
    out (DMA_CTRL), a
    call __irq_on
    xor a
    ret

dma_lx_wait:
    ld a, DMA_PAGE
    out (PORT_MMIO_PAGE), a
wt_loop:
    in a, (DMA_CTRL)
    rrca
    jr c, wt_loop
    xor a
    ret

dma_lx_busy:
    ld a, DMA_PAGE
    out (PORT_MMIO_PAGE), a
    in a, (DMA_CTRL)
    and 0x01
    ret

; ---- HL = CPU addr -> DEHL = 24-bit phys
dma_lx_phys:
    ld a, h
    rlca
    rlca
    and 0x03
    ld b, a
    in a, (PORT_SUPER_SLOT)
    inc b
ph_sh:
    dec b
    jr z, ph_got
    rrca
    rrca
    jr ph_sh
ph_got:
    and 0x03
    ld d, a
    ld a, h
    rlca
    rlca
    and 0x03
    or PORT_BANK_BASE           ; A = page: its supervisor bank register
    ld c, a
    in a, (c)
    ; while an overlay runs in page 1, page 1 means the caller's (ovl.asm)
    push af
    ld a, (ovl_depth)
    or a
    jr z, ph_own
    ld a, c
    cp PORT_BANK_BASE + 1
    jr nz, ph_own
    pop af
    ld a, (ovl_p1_caller)
    jr ph_bank
ph_own:
    pop af
ph_bank:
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
    ld e, a
    ld a, d
    rrca
    rrca
    and 0xC0
    or e
    ld e, a
    ld d, 0
    xor a
    ret
