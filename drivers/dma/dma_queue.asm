include "inc/bios/vhook.inc"
; ==============================================================================
; DMA_QUEUE.ASM - Драйвер очереди запросов DMA (Aleste LX)
; ==============================================================================

module dma_queue_drv

include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

defc DMA_Q_SIZE         = 16
defc DMA_Q_MASK         = 0x0F
defc INT_LINE_DMA       = 1
defc DMA_CMD_SET_IRQ    = CMD_SYSTEM_BASE + 0
defc DMA_CMD_ACK_IRQ    = CMD_SYSTEM_BASE + 1

EXTERN __dma_detect, __dma_command, __dma_start, __dma_busy
EXTERN __int_set_handler, __int_enable, __int_disable

DEPENDS_ON:
    db "DMA", 0
    db "INT", 0
    db 0

PUBLIC __dmaq_vtable
PUBLIC __dmaq_detect, __dmaq_install, __dmaq_get_info, __dmaq_command, __dmaq_uninstall
PUBLIC __dmaq_submit, __dmaq_wait, __dmaq_isr

SECTION DRV_VTABLE
align 32

__dmaq_vtable:
__dmaq_detect:      VHOOK_DIRECT dmaq_detect_impl     ; +0  detect
__dmaq_install:     VHOOK_DIRECT dmaq_install_impl    ; +3  install
__dmaq_get_info:    VHOOK_DIRECT dmaq_get_info_impl   ; +6  get_info
__dmaq_command:     VHOOK_DIRECT dmaq_command_impl    ; +9  command
__dmaq_uninstall:   VHOOK_DIRECT dmaq_uninstall_impl  ; +12 uninstall
__dmaq_submit:      VHOOK_DIRECT dmaq_submit_impl     ; +15 HL = dma_req_t* -> A = ticket
__dmaq_wait:        VHOOK_DIRECT dmaq_wait_impl       ; +18 A = ticket
__dmaq_isr:         VHOOK_DIRECT dmaq_isr_impl        ; +21 обработчик INT_LINE_DMA
__dmaq_vtable_end:

SECTION DRV_DATA

; The queue state lives in page 3 (temporary home until the shared driver
; page exists): the ISR also runs while a user program has its own segments
; in pages 0..2, so the monitor's bss_compiler is not visible then.
dma_q_buf:          ds DMA_Q_SIZE * 16
dma_q_tickets:      ds DMA_Q_SIZE
dma_ticket_done:    ds 32               ; bitmap, 1 bit per ticket: 1 = done

dma_q_head:         db 0
dma_q_tail:         db 0
dma_q_count:        db 0
dma_q_active:       db 0
dma_q_cur_ticket:   db 0
dma_q_next_ticket:  db 1

dmaq_info_block:
    dw @name
    db 1, 0
    dw API_STATIC_BIT | API_USES_DMA_BIT | API_HAS_IRQ_BIT
    db INT_LINE_DMA, 0
@name:
    db "ALESTE LX DMA QUEUE v1.0", 0

if ($ & 1)
    db 0
endif

SECTION DRV_CODE

dmaq_detect_impl:
    jp __dma_detect

dmaq_install_impl:
    push hl
    push de
    push bc

    xor a
    ld (dma_q_head), a
    ld (dma_q_tail), a
    ld (dma_q_count), a
    ld (dma_q_active), a
    ld (dma_q_cur_ticket), a
    inc a
    ld (dma_q_next_ticket), a

    ld hl, dma_ticket_done
    ld de, dma_ticket_done + 1
    ld (hl), 0xFF
    ld bc, 31
    ldir

    ld a, DMA_CMD_SET_IRQ
    ld hl, 1
    call __dma_command

    ld a, INT_LINE_DMA
    ld hl, __dmaq_isr
    call __int_set_handler
    ld a, INT_LINE_DMA
    call __int_enable

    pop bc
    pop de
    pop hl
    xor a
    ret

dmaq_uninstall_impl:
    ld a, INT_LINE_DMA
    call __int_disable
    ld a, DMA_CMD_SET_IRQ
    ld hl, 0
    jp __dma_command

dmaq_get_info_impl:
    ld hl, dmaq_info_block
    xor a
    ret

dmaq_command_impl:
    cp CMD_RESET
    jp z, dmaq_install_impl
    ld a, ERR_NOT_SUPPORTED
    scf
    ret

; +15 submit: HL -> 16-байтный dma_req_t -> CF=0, A=ticket | CF=1, A=ERR_BUSY
dmaq_submit_impl:
    push bc
    push de
    push hl
    di

    ; Гарантируем, что IRQ DMA включён и привязан даже после реинициализации LX-DOS
    ld a, DMA_CMD_SET_IRQ
    ld hl, 1
    call __dma_command
    ld a, INT_LINE_DMA
    ld hl, __dmaq_isr
    call __int_set_handler
    ld a, INT_LINE_DMA
    call __int_enable

    ld a, (dma_q_active)
    or a
    jr nz, @enqueue

    call alloc_ticket
    ld (dma_q_cur_ticket), a
    push af
    ld a, 1
    ld (dma_q_active), a
    pop af
    pop hl
    push hl
    push af
    call __dma_start
    pop af
    ei
    pop hl
    pop de
    pop bc
    and a
    ret

@enqueue:
    ld a, (dma_q_count)
    cp DMA_Q_SIZE
    jr nc, @full

    call alloc_ticket
    ld d, a

    ld a, (dma_q_tail)
    ld e, a
    ld c, a
    ld b, 0
    ld hl, dma_q_tickets
    add hl, bc
    ld (hl), d

    ld l, e
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ld bc, dma_q_buf
    add hl, bc
    ex de, hl
    pop hl
    push hl
    ld bc, 16
    ldir

    ld a, (dma_q_tail)
    inc a
    and DMA_Q_MASK
    ld (dma_q_tail), a

    ld hl, dma_q_count
    inc (hl)

    ld a, d
    ei
    pop hl
    pop de
    pop bc
    and a
    ret

@full:
    ei
    pop hl
    pop de
    pop bc
    ld a, ERR_BUSY
    scf
    ret

; +18 wait: A = ticket
dmaq_wait_impl:
    or a
    jr z, @done
    push bc
    push hl
    call ticket_bit             ; HL = bitmap byte, C = mask
@lp:
    ld a, (hl)
    and c
    jr nz, @ok
    ; Проверяем, не завершился ли аппаратный DMA (на случай замаскированного IRQ в DOS)
    call __dma_busy
    jr nz, @wait_irq
    ; Аппаратно свободен, но dma_q_active ещё 1 -> вызываем продвижение очереди вручную!
    ld a, (dma_q_active)
    or a
    jr z, @ok
    push bc
    push hl
    call dmaq_isr_impl
    pop hl
    pop bc
    jr @lp
@wait_irq:
    ei
    nop
    jr @lp
@ok:
    ei
    pop hl
    pop bc
@done:
    xor a
    ret

; +21 isr: обработчик INT_LINE_DMA (1)
dmaq_isr_impl:
    ld a, DMA_CMD_ACK_IRQ
    call __dma_command

    ld a, (dma_q_cur_ticket)
    or a
    jr z, @next
    call ticket_bit
    ld a, (hl)
    or c
    ld (hl), a

@next:
    ld a, (dma_q_count)
    or a
    jr z, @idle

    ld a, (dma_q_head)
    ld e, a
    ld c, a
    ld b, 0
    ld hl, dma_q_tickets
    add hl, bc
    ld a, (hl)
    ld (dma_q_cur_ticket), a

    ld l, e
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ld bc, dma_q_buf
    add hl, bc

    ld a, (dma_q_head)
    inc a
    and DMA_Q_MASK
    ld (dma_q_head), a

    ld a, (dma_q_count)
    dec a
    ld (dma_q_count), a

    jp __dma_start

@idle:
    xor a
    ld (dma_q_active), a
    ld (dma_q_cur_ticket), a
    ret

; ВНИМАНИЕ: при переполнении next_ticket 255 -> 0 -> 1 тикет 1 может
; быть ещё в полёте. Для 16-слотовой очереди риск маловероятен, но
; при необходимости добавить проверку dma_ticket_done[1] перед выдачей.
alloc_ticket:
    ld a, (dma_q_next_ticket)
    ld b, a
    inc a
    jr nz, @sv
    inc a
@sv:
    ld (dma_q_next_ticket), a
    ld a, b
    push af
    call ticket_bit
    ld a, c
    cpl
    and (hl)
    ld (hl), a
    pop af
    ret

; A = ticket -> HL = &dma_ticket_done[ticket >> 3], C = 1 << (ticket & 7)
; Changes A, B. Keeps DE.
ticket_bit:
    ld c, a
    rrca
    rrca
    rrca
    and 0x1F
    add a, dma_ticket_done % 256
    ld l, a
    adc a, dma_ticket_done / 256
    sub l
    ld h, a
    ld a, c
    and 7
    ld b, a
    inc b
    ld a, 0x80
@sh:
    rlca
    djnz @sh
    ld c, a
    ret