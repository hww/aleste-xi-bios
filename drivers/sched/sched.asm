; =============================================================================
; SCHED.ASM - Aleste LX Preemptive Task Scheduler & Event Queue Driver
; Aligned with MMU v4b / Mapper v3 (ports E8/E9, F0/F1, FB..FF)
; =============================================================================

module sched_driver

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/drivers.inc"
include "inc/bios/errors.inc"
include "inc/bios/vhook.inc"

EXTERN __mmu_mgr_alloc_seg, ovl_call, OVL_ID_GPU, OVL_ID_ENV, __timer_lx_vtable, __timer_activate_driver, __timer_install, __timer_set_periodic, __timer_uninstall
EXTERN env_arm_vectors, env_disarm_vectors, env_table, env_current_id, env_usp, env_isr_usp, get_env_ptr_by_id, env_ctx, env_sys_isr, env_sys_rst, env_isr, env_rst_hook

defc MAXTASK        = 4
defc T_SIZE         = 32        ; MAXTASK * T_SIZE = 256 bytes (at 0x8000 in sched_seg)
defc KSTK = 128
defc QUANTUM        = 5         ; timer ticks per quantum
defc NOBODY         = 0xFF

defc T_KSP          = 0         ; dw: saved kernel SP
defc T_KTOP         = 2         ; dw: top of kernel stack for this task
defc T_STATE        = 4         ; db: ST_FREE / ST_READY / ST_WAIT
defc T_PRIO         = 5         ; db: higher = more important; idle = 1
defc T_EVMASK       = 6         ; db: bitmask of awaited events
defc T_EVPEND       = 7         ; db: bitmask of pending events
defc T_ARG          = 8         ; dw: last event argument
defc T_GEN          = 10        ; db: task generation ID
defc T_MAP          = 11        ; 5 bytes: [USER_SLOT, USER_BANK_0..3]
defc T_ENVID        = 16        ; db: bound environment ID (0 = supervisor task)
defc T_SCRID        = 17        ; db: bound screen ID (0xFF = none)
defc T_USP          = 18        ; dw: saved user SP

defc ST_FREE        = 0
defc ST_READY       = 1
defc ST_WAIT        = 2

defc QSIZE          = 128       ; 32 entries * 4 bytes {dst, ev, arg_lo, arg_hi}
defc Q_ENT          = 4

defc PORT_INT_OFF   = 0xE8
defc PORT_INT_ON    = 0xE9
defc PORT_EXIT      = 0xF1
defc PORT_USLOT     = 0xFB
defc PORT_UBANK0    = 0xFC

defc SCHED_CMD_EXIT      = 0x70
defc SCHED_CMD_SCHEDULE  = 0x71
defc SCHED_CMD_ALLOC_TCB = 0x72
defc SCHED_CMD_SET_PRIO      = 0x73
defc SCHED_CMD_START_PREEMPT = 0x74
defc SCHED_CMD_STOP_PREEMPT  = 0x75
defc SCHED_CMD_BIND_ENV      = 0x76

; Layout inside sched_seg (mapped at 0x8000..0xBFFF):
;   0x8000..0x80FF : sched_tcb (8 * 32 = 256 B)
;   0x8100..0x817F : sched_evq (128 B)
;   0x8180..0x8187 : sched_ev_owner (8 B)
;   0x8200..0x85FF : sched_kstk (8 * 128 = 1024 B)
defc SEG_TCB        = 0x8000
defc SEG_EVQ        = 0x8100
defc SEG_EVOWN      = 0x8180
defc SEG_KSTK       = 0x8200

PUBLIC __sched_vtable, __sched_vtable_end
PUBLIC __sched_detect, __sched_install, __sched_deinit, __sched_get_info, __sched_command
PUBLIC __sched_create, __sched_yield, __sched_wait, __sched_send
PUBLIC sched_need_resched, sched_isr_preempt, sched_active, sched_cur_ktop

section DRV_VTABLE
__sched_vtable:
__sched_detect:     VHOOK_DIRECT sched_detect_impl              ; +0
__sched_install:    VHOOK_OVL OVL_ID_GPU, 0, sched_install_ovl  ; +5
__sched_deinit:     VHOOK_OVL OVL_ID_GPU, 0, sched_deinit_ovl   ; +10
__sched_get_info:   VHOOK_OVL OVL_ID_GPU, 0, sched_get_info_ovl ; +15
__sched_command:    VHOOK_OVL OVL_ID_GPU, 0, sched_command_ovl  ; +20
__sched_create:     VHOOK_OVL OVL_ID_GPU, 0, sched_create_ovl   ; +25
__sched_yield:      VHOOK_DIRECT sched_yield_impl       ; +30
__sched_wait:       VHOOK_DIRECT sched_wait_impl        ; +35
__sched_send:       VHOOK_DIRECT sched_send_impl        ; +40
__sched_vtable_end:

; -----------------------------------------------------------------------------
section DRV_DATA

sched_info_block:
    dw @name
    db 1, 0
    dw 0x0002                   ; API_STATIC_BIT
    db 0, 0
@name:
    db "ALESTE LX SCHEDULER v1.0", 0

if ($ & 1)
    db 0
endif

sched_seg:          db 0
sched_cur:          dw 0
sched_cur_ktop:     dw 0
sched_cur_prio:     db 1
sched_cur_quant:    db QUANTUM
sched_ctx_user:     db 0
sched_need_resched: db 0
sched_ev_pending:   db 0
sched_q_head:       db 0
sched_q_tail:       db 0
sched_q_drop:       db 0
sched_active:       db 0
sched_ev_bits:      db 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80

; -----------------------------------------------------------------------------
section DRV_CODE

sched_detect_impl:
    ld a, 1
    and a
    ret

section OVL_GPU_P1
sched_install_ovl:
    push hl
    push de
    push bc

    ld a, (sched_seg)
    or a
    jr nz, @have_seg
    ld b, 0
    ld c, 1                     ; OWNER_SYSTEM
    call __mmu_mgr_alloc_seg
    jr c, @inst_err
    ld (sched_seg), a
@have_seg:
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a

    ld hl, SEG_TCB
    ld de, SEG_TCB + 1
    ld (hl), 0
    ld bc, (MAXTASK * T_SIZE) - 1
    ldir

    ld hl, SEG_EVOWN
    ld de, SEG_EVOWN + 1
    ld (hl), NOBODY
    ld bc, 7
    ldir

    pop af
    out (MMU_PORT_BANK_2), a

    xor a
    ld (sched_cur), a
    ld (sched_cur + 1), a
    ld (sched_q_head), a
    ld (sched_q_tail), a
    ld (sched_q_drop), a
    ld (sched_ev_pending), a
    ld (sched_need_resched), a
    ld (sched_ctx_user), a
    ld a, QUANTUM
    ld (sched_cur_quant), a
    xor a
    ld (sched_active), a
    ld hl, SEG_KSTK + KSTK
    ld (sched_cur_ktop), hl
    ld hl, 0
    ld de, 0
    call __timer_set_periodic
    call __timer_uninstall
    ld hl, __timer_lx_vtable
    call __timer_activate_driver
    call __timer_install        ; arm timer_lx IRQ line 6

    pop bc
    pop de
    pop hl
    xor a
    ret
@inst_err:
    pop bc
    pop de
    pop hl
    scf
    ret

sched_deinit_ovl:
    xor a
    ld (sched_active), a
    call __timer_uninstall
    ret

sched_get_info_ovl:
    ld hl, sched_info_block
    xor a
    ret

sched_command_ovl:
    cp CMD_RESET
    jp z, sched_install_ovl
    cp SCHED_CMD_EXIT
    jr z, @cmd_exit
    cp SCHED_CMD_SCHEDULE
    jp z, sched_schedule_impl
    cp SCHED_CMD_ALLOC_TCB
    jr z, @cmd_alloc_tcb
    cp SCHED_CMD_SET_PRIO
    jp z, @cmd_set_prio
    cp SCHED_CMD_START_PREEMPT
    jp z, @cmd_start_preempt
    cp SCHED_CMD_STOP_PREEMPT
    jp z, @cmd_stop_preempt
    cp SCHED_CMD_BIND_ENV
    jp z, sched_bind_env
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_exit:
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ld ix, (sched_cur)
    ld (ix + T_STATE), ST_FREE
    call sched_schedule_impl
    jr $
@cmd_alloc_tcb:
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ld ix, SEG_TCB
    ld b, MAXTASK
@cat_lp:
    ld a, (ix + T_STATE)
    cp ST_FREE
    jr z, @cat_found
    ld de, T_SIZE
    add ix, de
    djnz @cat_lp
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, ERR_NO_MEMORY
    scf
    ret
@cat_found:
    ld (ix + T_STATE), ST_READY
    push ix
    pop hl
    push hl
    ld bc, SEG_TCB
    or a
    sbc hl, bc
    add hl, hl
    add hl, hl
    ld bc, SEG_KSTK + KSTK
    add hl, bc
    ld (ix + T_KTOP), l
    ld (ix + T_KTOP + 1), h
    ld (ix + T_ENVID), 0
    pop hl
    ld de, (sched_cur)
    ld a, d
    or e
    jr nz, @cat_ok
    ld (sched_cur), hl
    ld a, (ix + T_KTOP)
    ld (sched_cur_ktop), a
    ld a, (ix + T_KTOP + 1)
    ld (sched_cur_ktop + 1), a
@cat_ok:
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret
@cmd_set_prio:
    ld a, d
    cp MAXTASK
    jr nc, @csp_bad
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ld l, d
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ld bc, SEG_TCB
    add hl, bc
    push hl
    pop ix
    ld (ix + T_PRIO), e
    ld bc, (sched_cur)
    or a
    sbc hl, bc
    jr nz, @csp_done
    ld a, e
    ld (sched_cur_prio), a
@csp_done:
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret
@csp_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
@cmd_start_preempt:
    ld a, 1
    ld (sched_active), a
    ld h, d
    ld l, e                     ; HL = period_us (e.g. 5000)
    ld de, sched_isr_tick
    call __timer_set_periodic
    xor a
    ret
@cmd_stop_preempt:
    xor a
    ld (sched_active), a
    call env_disarm_vectors
    ld hl, 0
    ld de, 0
    call __timer_set_periodic
    xor a
    ret

section OVL_GPU_P1
sched_bind_env:
    ; D = task_id (0..MAXTASK-1), E = env_id, L = scr_id (0xFF = none)
    ld a, d
    cp MAXTASK
    jr nc, @sbe_bad
    push hl                     ; L = scr_id
    push de                     ; D = task_id, E = env_id
    ld a, e
    call get_env_ptr_by_id      ; IX = env descriptor
    pop de
    pop bc                      ; C = scr_id
    jr c, @sbe_bad
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ; IY = TCB[D] (сохраняем E = env_id до загрузки SEG_TCB)
    push de
    ld l, d
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ld de, SEG_TCB
    add hl, de
    push hl
    pop iy
    pop de
    ld (iy + T_SCRID), c
    ld (iy + T_ENVID), e
    ld a, (ix + 6)              ; ENV_OFF_USLOT
    ld (iy + T_MAP + 0), a
    ld a, (ix + 7)              ; ENV_OFF_UMAP + 0
    ld (iy + T_MAP + 1), a
    ld a, (ix + 8)              ; ENV_OFF_UMAP + 1
    ld (iy + T_MAP + 2), a
    ld a, (ix + 9)              ; ENV_OFF_UMAP + 2
    ld (iy + T_MAP + 3), a
    ld a, (ix + 10)             ; ENV_OFF_UMAP + 3
    ld (iy + T_MAP + 4), a
    ld l, (ix + 4)              ; ENV_OFF_SP
    ld h, (ix + 5)
    ld (iy + T_USP), l
    ld (iy + T_USP + 1), h

    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret
@sbe_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

sched_create_ovl:
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    push ix
    pop hl
    ld bc, SEG_TCB
    or a
    sbc hl, bc                  ; HL = task_idx * 32
    add hl, hl                  ; HL = task_idx * 64
    add hl, hl                  ; HL = task_idx * 128
    ld bc, SEG_KSTK + KSTK
    add hl, bc
    ld (ix + T_KTOP), l
    ld (ix + T_KTOP + 1), h
    ld a, (ix + T_ENVID)
    or a
    jr z, @sc_sup_entry
    dec hl
    ld (hl), d
    dec hl
    ld (hl), e
    ld de, sched_user_tramp
@sc_sup_entry:
    dec hl
    ld (hl), d                  ; initial return address
    dec hl
    ld (hl), e
    ld (ix + T_KSP), l
    ld (ix + T_KSP + 1), h
    ld (ix + T_EVMASK), 0
    ld (ix + T_EVPEND), 0
    ld (ix + T_STATE), ST_READY
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret

@sys_return:
    pop ix
    push af
    out (PORT_INT_OFF), a
    xor a
    out (PORT_EXIT), a
    ld a, 1
    ld (sched_ctx_user), a
    pop af
    ld sp, ix
    ret

section DRV_CODE
sched_isr_tick:
    ld a, (sched_active)
    or a
    ret z
    ld hl, sched_cur_quant
    dec (hl)
    ret nz
    ld (hl), QUANTUM
    ld a, 1
    ld (sched_need_resched), a
    ret

sched_isr_preempt:
    push af
    push bc
    push de
    push hl
    push ix
    push iy
    in a, (MMU_PORT_BANK_2)
    push af
    call sched_schedule_impl
    pop af
    out (MMU_PORT_BANK_2), a
    pop iy
    pop ix
    pop hl
    pop de
    pop bc
    pop af
    ret

sched_yield_impl:
    in a, (MMU_PORT_BANK_2)
    push af
    call sched_schedule_impl
    pop af
    out (MMU_PORT_BANK_2), a
    or a
    ret

sched_wait_impl:
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ld ix, (sched_cur)
    ld (ix + T_EVMASK), l
@sw_again:
    ld a, (ix + T_EVMASK)
    and (ix + T_EVPEND)
    jr nz, @sw_got
    ld (ix + T_STATE), ST_WAIT
    call sched_schedule_impl
    ld ix, (sched_cur)
    jr @sw_again
@sw_got:
    ld b, a
    cpl
    and (ix + T_EVPEND)
    ld (ix + T_EVPEND), a
    ld l, (ix + T_ARG)
    ld h, (ix + T_ARG + 1)
    pop af
    out (MMU_PORT_BANK_2), a
    ld a, b
    or a
    ret

section DRV_CODE
sched_send_impl:
    ld a, e
    cp 8
    jr c, @ss_ok
    ld a, ERR_INVALID_PARAM
    scf
    ret
@ss_ok:
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ld b, d
    ld c, e
    call sched_deliver_tramp
    ld a, (sched_need_resched)
    or a
    call nz, sched_schedule_impl
    pop af
    out (MMU_PORT_BANK_2), a
    xor a
    ret

sched_deliver_tramp:
    call ovl_call
    db OVL_ID_GPU, 0
    dw sched_deliver
    ret

sched_schedule_impl:
    ld a, (sched_seg)
    out (MMU_PORT_BANK_2), a
    ld a, (sched_ev_pending)
    or a
    call nz, sched_drain_tramp
    xor a
    ld (sched_need_resched), a
    ld a, QUANTUM
    ld (sched_cur_quant), a
    ld ix, (sched_cur)
    ld a, ixh
    or ixl
    jr nz, @sc_have_cur
    ld ix, SEG_TCB - T_SIZE
@sc_have_cur:
    ld b, MAXTASK
    ld c, 0
    ld hl, 0
@sc_loop:
    ld de, T_SIZE
    add ix, de
    ld a, ixh
    cp (SEG_TCB + MAXTASK * T_SIZE) >> 8
    jr c, @sc_wrap_ok
    ld a, ixl
    cp (SEG_TCB + MAXTASK * T_SIZE) & 0xFF
    jr c, @sc_wrap_ok
    ld ix, SEG_TCB
@sc_wrap_ok:
    ld a, (ix + T_STATE)
    cp ST_READY
    jr nz, @sc_skip
    ld a, (ix + T_PRIO)
    cp c
    jr c, @sc_skip
    jr z, @sc_skip
    ld c, a
    push ix
    pop hl
@sc_skip:
    djnz @sc_loop
    ld a, h
    or l
    ret z
    ld de, (sched_cur)
    or a
    sbc hl, de
    ret z
    add hl, de
    jp sched_switch_to

sched_switch_to:
    push hl
    pop ix                      ; IX = next TCB pointer (before reading SP!)
    ld de, (sched_cur)
    ld a, d
    or e
    jr z, @st_no_prev
    push de
    pop iy
    ld hl, 0
    add hl, sp
    ld (iy + T_KSP), l
    ld (iy + T_KSP + 1), h
    ld a, (iy + T_ENVID)
    or a
    jr z, @st_no_prev
    ld hl, (env_isr_usp)
    ld (iy + T_USP), l
    ld (iy + T_USP + 1), h
@st_no_prev:
    ld a, (ix + T_MAP + 0)
    out (PORT_USLOT), a
    ld a, (ix + T_MAP + 1)
    out (PORT_UBANK0), a
    ld a, (ix + T_MAP + 2)
    out (PORT_UBANK0 + 1), a
    ld a, (ix + T_MAP + 3)
    out (PORT_UBANK0 + 2), a
    ld a, (ix + T_MAP + 4)
    out (PORT_UBANK0 + 3), a
    ld (sched_cur), ix
    ld l, (ix + T_KTOP)
    ld h, (ix + T_KTOP + 1)
    ld (sched_cur_ktop), hl
    ld a, (ix + T_PRIO)
    ld (sched_cur_prio), a
    ld a, (ix + T_ENVID)
    ld (env_current_id), a
    or a
    jr z, @st_next_sup
    ld l, (ix + T_USP)
    ld h, (ix + T_USP + 1)
    ld (env_isr_usp), hl
    ld (env_usp), hl
@st_next_sup:
    ld l, (ix + T_KSP)
    ld h, (ix + T_KSP + 1)
    ld sp, hl
    ret

sched_user_tramp:
    pop de
    push de
    call env_arm_vectors
    pop de                      ; DE = entry_point (например 0x0100)
    ld ix, (sched_cur)
    ld l, (ix + T_USP)
    ld h, (ix + T_USP + 1)
    ld a, (ix + T_ENVID)
    ld (env_current_id), a
    in a, (0xED)
    push af
    ld a, (ix + T_MAP + 4)      ; user page 3
    out (0xED), a
    dec hl
    ld a, d
    res 7, h
    set 6, h
    ld (hl), a
    dec hl
    ld (hl), e
    set 7, h
    res 6, h
    ld (env_isr_usp), hl
    pop af
    out (0xED), a
    ld a, 0x26                  ; SYS_MODE_USER
    out (0xF0), a
    out (PORT_INT_OFF), a
    xor a
    out (PORT_EXIT), a
    inc a
    ld (env_ctx), a
    ld sp, (env_isr_usp)
    ret

sched_drain_tramp:
    call ovl_call
    db OVL_ID_GPU, 0
    dw sched_evq_drain
    ret

section OVL_GPU_P1
sched_evq_drain:
    xor a
    ld (sched_ev_pending), a
@dr_next:
    ld a, (sched_q_tail)
    ld c, a
    ld a, (sched_q_head)
    cp c
    ret z
    ld b, 0
    ld hl, SEG_EVQ
    add hl, bc
    ld b, (hl)
    inc hl
    ld c, (hl)
    inc hl
    ld e, (hl)
    inc hl
    ld d, (hl)
    ld a, (sched_q_tail)
    add a, Q_ENT
    and QSIZE - 1
    ld (sched_q_tail), a
    ex de, hl
    call sched_deliver
    jr @dr_next

sched_deliver:
    ld a, b
    cp NOBODY
    jr nz, @dv_have
    ld a, c
    cp 8
    ret nc
    push hl
    ld hl, SEG_EVOWN
    add a, l
    ld l, a
    jr nc, @dv_o1
    inc h
@dv_o1:
    ld a, (hl)
    pop hl
@dv_have:
    cp MAXTASK
    ret nc
    push hl
    ld l, a
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    ld de, SEG_TCB
    add hl, de
    push hl
    pop ix
    pop hl
    ld (ix + T_ARG), l
    ld (ix + T_ARG + 1), h
    ld a, c
    cp 8
    ret nc
    ld hl, sched_ev_bits
    add a, l
    ld l, a
    jr nc, @dv_b1
    inc h
@dv_b1:
ld a, (hl)
or (ix + T_EVPEND)
ld (ix + T_EVPEND), a
ld a, (ix + T_STATE)
cp ST_WAIT
ret nz
ld a, (ix + T_EVMASK)
and (ix + T_EVPEND)
ret z
ld (ix + T_STATE), ST_READY
ld a, (ix + T_PRIO)
ld hl, sched_cur_prio
cp (hl)
ret z
ret c
ld a, 1
ld (sched_need_resched), a
ret
