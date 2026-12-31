EXTERN drv_origin
include "inc/bios/vhook.inc"
; ==============================================================================
; ENVIRONMENT & SYSCALL DRIVER (Aleste LX) - Spec Compliant
; ==============================================================================

module env_mgr

include "../../inc/hardware/ports_aleste.inc"
include "../../inc/hardware/memmap.inc"
include "../../inc/bios/drivers.inc"
include "../../inc/bios/errors.inc"

; Временный флаг: Planned-функции (SEG_ALLOC_N, BLOCK_WRITE, BLOCK_READ)
; выключены, чтобы DRV_CODE влезал в 10.25 КБ (0xC000..0xE8FF).
; Включить при интеграции загрузчика / когда DRV_CODE будет вынесен
; в отдельный сегмент.
defc ENV_ENABLE_PLANNED = 0

defc PORT_SYS_MODE          = 0xF0
defc PORT_EXIT              = 0xF1   ; MMU v4a: OUT (F1h),A arms the exit (v4b: with bit 3 = 0)
defc PORT_SYSCALL           = 0xF2
defc PORT_INT_OFF           = 0xE8   ; MMU v4b: supervisor INT_OFF (depth + 1)
defc PORT_INT_ON            = 0xE9   ; MMU v4b: supervisor INT_ON (depth - 1)

defc SYS_MODE_USER          = 0x26   ; native, traps, RST 20h trap (bit 5, MMU v4c), ports unlocked
                                     ; (bits 0 and 3 are read-only; the first enter_user turns the
                                     ; traps on: 33h after reset)
defc USER_SLOT_ALL_S3       = 0xFF
; Mapper v3 (hww, 9-12-2026): the supervisor and the user have a set each
defc PORT_WIN               = 0xED   ; SUPER_MAPPER_1: the kernel's window onto user memory
defc PORT_UBANK0            = 0xFC   ; USER_MAPPER_0..3
defc PORT_GATE_LO           = 0xE2   ; MMU v4a (v3: E8h-E9h)
defc PORT_GATE_HI           = 0xE3
defc ENV_GATE               = 0xFFFB
defc ENV_USER_ENTRY_TRAMP   = 0xFF40 ; dw 0xFF42; ld sp,hl; ex de,hl; jp (hl)
defc ENV_USER_STACK_TOP     = 0xFA50 ; below 1KB user trampoline (0xFAC0) + 64B guard in Page 3
                                     ; in the kernel's page 3: FFFDh JP env_syscall_impl

defc MAX_ENVS               = 8
defc ENV_ID_BASE            = 2
defc ENV_POL_NO_TRAMP       = 0x01 ; disable 1KB user trampoline (sandboxed)
defc ENV_POL_NO_SYS_DRV     = 0x02 ; block MMU/ENV/DMA/SCHED slots from user
defc ENV_POL_LOCK_PORTS     = 0x04 ; set F0h bit 4 = 1 (I/O ports locked)
defc ENV_POL_NO_RST20_TRAP  = 0x08 ; clear F0h bit 5 = 0 (native RST 20h for legacy)
defc ENV_CMD_SET_POLICY     = CMD_MMU_BASE + 5   ; 0x65: set policy (L = env_id, E = flags)
defc ENV_CMD_SELECT         = CMD_MMU_BASE + 4   ; 0x64: select current env (L = id)
defc MAX_HANDLES            = 16
defc HTAB_ENTRY_SIZE        = 2
defc HTAB_BYTES             = MAX_HANDLES * HTAB_ENTRY_SIZE

defc HFLAG_OWNED            = 0x80
defc HFLAG_POOL_HEAD        = 0x40
defc HFLAG_POOL_PART        = 0x20
defc HFLAG_SYS              = 0x10
defc HFLAG_SHARED           = 0x08
defc HFLAG_PINNED           = 0x04
defc HFLAG_VALID            = 0xFC
defc HRIGHT_READ            = 0x01      ; low bits of the handle flags
defc HRIGHT_WRITE           = 0x02
defc SG_MAX_CHAIN           = 8         ; as in mmu_copy.asm
defc SG_HDR                 = 9

defc ENV_STATE_FREE         = 0
defc ENV_STATE_READY        = 1
defc ENV_STATE_RUNNING      = 2

defc ENV_OFF_STATE          = 0
defc ENV_OFF_PARENT         = 1
defc ENV_OFF_EXIT           = 2
defc ENV_OFF_IFF            = 3
defc ENV_OFF_SP             = 4
defc ENV_OFF_USLOT          = 6
defc ENV_OFF_UMAP           = 7
defc ENV_OFF_HMAP           = 11
defc ENV_OFF_PINMASK        = 15
defc ENV_OFF_SYSBLK         = 16
defc ENV_OFF_PSP            = 17   ; the caller of enter_user: its SP ...
defc ENV_OFF_PGATE          = 19   ; ... and its GATE register (2 bytes)
defc ENV_OFF_POLICY         = 21   ; per-env policy flags (byte 21)
defc ENV_OFF_HTAB           = 22   ; this env's handle table
defc ENV_DESC_SIZE          = 24

defc ENV_KSTACK_SIZE        = 128    ; kernel stack of the syscalls (DRV_KSTACK)
defc ENV_ISTACK_SIZE        = 48     ; stack of the interrupts taken in user mode

defc MMU_MGR_CMD_INFO       = CMD_MMU_BASE + 2

; Все внешние вызовы — строго через VTable!
EXTERN __mmu_sbank_of, __mmu_seg_to_phys
EXTERN __mmu_lock, __mmu_unlock
EXTERN mmu_active_tag
EXTERN __mmu_mgr_command, __mmu_mgr_alloc_seg, __mmu_mgr_alloc_block
EXTERN __mmu_mgr_retain_seg, __mmu_mgr_release_seg, __mmu_seg_range_copy
EXTERN __dmaq_submit, __dmaq_wait, ovl_call, ovl_depth, OVL_ID_VBUF, OVL_ID_ENV, sched_need_resched, sched_isr_preempt, sched_active, sched_cur_ktop

DEPENDS_ON:
    db "MMU", 0
    db "DMAQ", 0
    db 0

PUBLIC __env_vtable
PUBLIC __env_detect, __env_install, __env_get_info, __env_command, __env_uninstall
PUBLIC __env_syscall, __env_enter_user, __env_create_sys
PUBLIC __env_handle_to_phys, __env_cur_id, __env_seg_copy, __env_uirq, __env_user_call
PUBLIC env_table, env_ctx, env_current_id, env_fn, env_usp, env_isr_usp, get_env_ptr_by_id
PUBLIC env_arm_vectors, env_disarm_vectors

SECTION DRV_VTABLE

__env_vtable:
__env_detect:         VHOOK_DIRECT env_detect_impl      ; +0  detect
__env_install:        VHOOK_OVL OVL_ID_ENV, 0, env_install_ovl   ; +3  install
__env_get_info:       VHOOK_OVL OVL_ID_ENV, 0, env_get_info_ovl  ; +6  get_info
__env_command:        VHOOK_OVL OVL_ID_ENV, 0, env_command_ovl   ; +9  command
__env_uninstall:      VHOOK_OVL OVL_ID_ENV, 0, env_uninstall_ovl ; +12 uninstall
__env_syscall:        VHOOK_DIRECT env_syscall_impl     ; +15 syscall F2h
__env_enter_user:     VHOOK_DIRECT env_enter_user_impl  ; +18 enter_user
__env_create_sys:     VHOOK_OVL OVL_ID_ENV, 0, env_create_sys_impl  ; +21 create_sys
__env_handle_to_phys: VHOOK_DIRECT env_h2p_impl         ; +24 handle_to_phys
__env_cur_id:         VHOOK_DIRECT env_cur_id_impl      ; +27 cur_id
__env_seg_copy:       VHOOK_DIRECT env_seg_copy_impl    ; +30 HL -> descriptor with handles (kernel memory)
__env_user_call:      VHOOK_DIRECT env_user_call_impl   ; +33 user_call (RST 30h)
__env_vtable_end:

; -----------------------------------------------------------------------------

SECTION DRV_DATA

; Kernel tables live in page 3 (08-mmu-api §9): during a syscall from a
; program, pages 0..2 of the supervisor map are not the monitor's, so the
; monitor's bss_compiler is not visible there.
env_table:          ds MAX_ENVS * ENV_DESC_SIZE
env_htabs:          ds MAX_ENVS * HTAB_BYTES
env_req_tmp:        ds 16
env_sg_desc:        ds SG_HDR + 2 * SG_MAX_CHAIN   ; SEG_RANGE_COPY descriptor, handles -> segments

env_current_id:     db 0
env_usp:            dw 0        ; the user's SP during a syscall
env_ctx:            db 0        ; 1 = the CPU is in user mode (for the ISR)
env_fn:             db 0        ; the function number during a syscall
__env_uirq:         dw 0        ; interrupts taken in user mode (statistics)
env_sys_isr:        dw 0        ; the caller's interrupt handler (its 0038h)
env_sys_rst:        ds 3
env_rst_slot:       dw 0
env_rst_b0:         db 0        ; the caller's 0020h-0022h (MMU v4b: RST 20h hook)
env_sv_bank:        db 0        ; the kernel's page 1 during a syscall (PORT_WIN)
env_isr_sp:         dw 0
env_k_isr_sp:       dw 0
env_vec_armed:      db 0        ; SP when env_isr came in
env_isr_usp:        dw 0        ; the user's SP during an interrupt from user mode

if ($ & 1)
    db 0
endif

; -----------------------------------------------------------------------------

; The kernel stack of the syscalls. One for now: there is no scheduler yet,
; so a process only runs on top of its parent (LIFO). It sits in the free
; space after the vtable, so no ABI address moves.

SECTION DRV_KSTACK
env_kstack:         ds ENV_KSTACK_SIZE
env_kstack_top:
env_istack:         ds ENV_ISTACK_SIZE
env_istack_top:
env_isr_tmp:        ds 2        ; env_isr's first PUSH AF, before it knows the mode
env_isr_tmp_top:

; The other half of the gate: the user's OUT (F2h),A at FFFBh switches to
; the supervisor, which carries on here, in the kernel's page 3.
SECTION DRV_GATE
env_gate_k:
    jp env_syscall_impl

SECTION DRV_DATA

env_info_block:
    dw @name
    db 1, 2
    dw API_STATIC_BIT
    db 0, 0
@name:
    db "ALESTE LX ENV MANAGER v1.2", 0

if ($ & 1)
    db 0
endif

SECTION DRV_CODE

section DRV_CODE
env_arm_vectors:
    ld a, (env_vec_armed)
    or a
    ret nz
    inc a
    ld (env_vec_armed), a
    ld a, ENV_GATE % 256
    out (PORT_GATE_LO), a
    ld a, ENV_GATE / 256
    out (PORT_GATE_HI), a
    ld hl, (0x0039)
    ld (env_sys_isr), hl
    ld hl, env_isr
    ld (0x0039), hl
    ld hl, (0x0020)
    ld (env_sys_rst), hl
    ld a, (0x0022)
    ld (env_sys_rst + 2), a
    ld a, 0xC3
    ld (0x0020), a
    ld hl, env_rst_hook
    ld (0x0021), hl
    ret

env_disarm_vectors:
    ld a, (env_vec_armed)
    or a
    ret z
    xor a
    ld (env_vec_armed), a
    ld hl, (env_sys_isr)
    ld (0x0039), hl
    ld hl, (env_sys_rst)
    ld (0x0020), hl
    ld a, (env_sys_rst + 2)
    ld (env_sys_rst + 2), a
    ld (0x0022), a
    ret

env_detect_impl:
    ld a, 1
    and a
    ret

section OVL_ENV_P1
env_install_ovl:
    push hl
    push de
    push bc

    ld hl, env_table
    ld de, env_table + 1
    ld (hl), 0
    ld bc, (MAX_ENVS * ENV_DESC_SIZE) - 1
    ldir

    ld hl, env_htabs
    ld de, env_htabs + 1
    ld (hl), 0
    ld bc, (MAX_ENVS * HTAB_BYTES) - 1
    ldir

    xor a
    ld (env_current_id), a

    pop bc
    pop de
    pop hl
    xor a
    ret

section OVL_ENV_P1
env_uninstall_ovl:
    xor a
    ld (env_current_id), a
    ret

section OVL_ENV_P1
env_get_info_ovl:
    ld hl, env_info_block
    xor a
    ret

env_command_ovl:
    cp CMD_RESET
    jp z, env_install_ovl
    cp ENV_CMD_SELECT
    jr z, @cmd_select
    ld a, ERR_NOT_SUPPORTED
    scf
    ret

; ENV_CMD_SELECT: L = env id (0 = none). Makes it the current environment
; for the kernel (handle_to_phys, the next enter_user). Kernel use only.
@cmd_select:
    ld a, l
    or a
    jr z, @sel_set
    push ix
    push de
    push hl
    call get_env_ptr_by_id      ; IX = env, CF = bad id
    jr c, @sel_bad
    ld a, (ix + ENV_OFF_STATE)
    or a                        ; ENV_STATE_FREE
    jr z, @sel_bad
    pop hl
    pop de
    pop ix
    ld a, l
@sel_set:
    ld (env_current_id), a
    xor a
    ret
@sel_bad:
    pop hl
    pop de
    pop ix
    ld a, ERR_INVALID_PARAM
    scf
    ret
section DRV_CODE
env_cur_id_impl:
    ld a, (env_current_id)
    and a
    ret

; -------------------------------------------------------------------
; Syscall gateway, mapper v3 (hww, 9-12-2026).
;
; The supervisor and the user have a map each (EBh/ECh-EFh, FBh/FCh-FFh), so
; the user's 64 KB are all its own and the kernel's map is never touched by
; it. A program calls the kernel with CALL ENV_GATE (FFFBh): there, in its own
; memory, enter_user has written OUT (F2h),A, and the GATE register only
; accepts that OUT. The supervisor carries on at FFFDh of the kernel's page 3
; (DRV_GATE: JP here). The kernel reaches user memory through its page 1
; (PORT_WIN, put back before going back to the user).
;
; ABI: A = function; arguments in C (the first one), B, DE and HL.
; Result: A and F (CF = 1: error, A = ERR_*), and B, C, D, HL where the
; function says so. BC, DE and HL are not kept; IX, IY and the alternate
; registers are. The user's interrupt state is kept (no DI, no EI).
;
; MMU v4b (hww, 26-12-2026): every entry from the user adds 1 to the
; supervisor's INT_OFF depth, so the interrupts stay masked until the kernel
; is on its own stack and does OUT (E9h),A. The way back does OUT (E8h),A
; (masked again), arms the exit (OUT (F1h),A with bit 3 = 0) and the MMU
; leaves on the M1 of the final RET, whose return address is read from the
; user's stack with the user's map; that RET takes the 1 off again.
; -------------------------------------------------------------------
section DRV_CODE
env_syscall_impl:
    ld (env_usp), sp            ; supervisor already, interrupts masked (depth 1)
    ld sp, env_kstack_top
    ld (env_fn), a
    xor a
    ld (env_ctx), a             ; for the ISR: in the kernel now
    in a, (PORT_WIN)
    ld (env_sv_bank), a
    out (PORT_INT_ON), a        ; depth 0: interrupts as the user had them
    push ix
    push iy
    push hl
    push de
    call get_cur_env_ptr        ; IX = env (clobbers DE, HL)
    pop de
    pop hl
    jr c, @sc_back              ; no environment: A = ERR_INVALID_PARAM
    ld a, (env_fn)
    call syscall_dispatch
@sc_back:
    pop iy
    pop ix
    push af
    ld a, (env_sv_bank)
    out (PORT_WIN), a
    out (PORT_INT_OFF), a       ; masked until the RET
    xor a
    out (PORT_EXIT), a          ; arm the exit (bit 3 = 0)
    inc a
    ld (env_ctx), a
    pop af
    ld sp, (env_usp)
    ret                         ; the MMU leaves on the M1 of this RET

; -------------------------------------------------------------------
; +18 enter_user: runs the current environment (ENV_CMD_SELECT) in user
; mode from HL, with the SP of its record (create_sys: FFFBh, under the
; gate). Returns when it calls ENV_EXIT: A = its exit code, CF = 0 (CF = 1:
; no environment). Keeps BC, DE, IX and IY, and the caller's interrupt state;
; the program starts with that state too.
;
; While it runs, GATE = ENV_GATE and the caller's 0038h jumps to env_isr
; (env_isr passes the interrupts to the handler that was there: under
; LX-DOS, __dos_isr_gate, which must be in page 3). Both come back on exit.
; -------------------------------------------------------------------
; -------------------------------------------------------------------
; RST 30h (__env_user_call): запуск пользовательской функции из супервизора.
; Вход:  A = env_id (0 = текущая выбранная среда)
;        HL = точка входа (entry_point)
;        DE = пользовательский SP (0 = из дескриптора среды ENV_OFF_SP)
;        C = доп. флаги политики (0 = оставить текущие)
; Выход: A = exit code, CF = 0 (или CF = 1, A = ERR_*)
; -------------------------------------------------------------------
section code_compiler
env_user_call_impl:
    or a
    jr z, @uc_cur
    ld (env_current_id), a
@uc_cur:
    push hl                     ; сохранить entry_point
    push de                     ; сохранить custom SP
    push bc                     ; сохранить policy flags
    call get_cur_env_ptr        ; IX = env
    pop bc
    pop de
    jr c, @uc_bad
    ld a, c
    or a
    jr z, @uc_nopol
    ld (ix + ENV_OFF_POLICY), a
@uc_nopol:
    ld a, d
    or e
    jr z, @uc_nosp
    ld (ix + ENV_OFF_SP), e
    ld (ix + ENV_OFF_SP + 1), d
@uc_nosp:
    pop hl                      ; HL = entry_point
    jp env_enter_user_impl
@uc_bad:
    pop hl
    ret
section DRV_CODE

env_user_entry_tramp:
    dw env_user_entry_tramp + 2 ; адрес кода трамплина для RET
    ld sp, hl                   ; ставим стек пользователя из HL
    ex de, hl                   ; точка входа из DE -> HL
    jp (hl)                     ; прыжок в User-код

env_enter_user_impl:
    push ix
    push iy
    push bc
    push de
    push hl                     ; the entry point
    call get_cur_env_ptr        ; IX = env (clobbers DE, HL)
    pop de                      ; DE = entry point
    jp c, @eu_err
    ld a, i                     ; P/V = IFF
    di
    push af
    pop bc
    ld (ix + ENV_OFF_IFF), c
    ld hl, 0
    add hl, sp
    ld (ix + ENV_OFF_PSP), l
    ld (ix + ENV_OFF_PSP + 1), h
    ld (ix + ENV_OFF_STATE), ENV_STATE_RUNNING
    ; User trampoline at 0xFF40 (prepared by create_sys):
    ; RET pops 0xFF42, which executes: LD SP, HL / EX DE, HL / JP (HL)
    in a, (PORT_WIN)
    ld (env_sv_bank), a
    ; GATE and the interrupt vector, saved for the way back
    in a, (PORT_GATE_LO)
    ld (ix + ENV_OFF_PGATE), a
    in a, (PORT_GATE_HI)
    ld (ix + ENV_OFF_PGATE + 1), a
    ld a, ENV_GATE % 256
    out (PORT_GATE_LO), a
    ld a, ENV_GATE / 256
    out (PORT_GATE_HI), a
    ld hl, (0x0039)
    ld (env_sys_isr), hl
    ld hl, env_isr
    ld (0x0039), hl
    ld hl, (0x0020)             ; MMU v4b: RST 20h from the user lands here too
    ld (env_sys_rst), hl
    ld a, (0x0022)
    ld (env_sys_rst + 2), a
    ld a, 0xC3                  ; JP env_rst_hook
    ld (0x0020), a
    ld hl, env_rst_hook
    ld (0x0021), hl
    ld l, (ix + ENV_OFF_SP)
    ld h, (ix + ENV_OFF_SP + 1)
    call apply_cur_env_hw_map   ; the user's set (keeps DE, HL)
    ;FIX out (PORT_INT_OFF), a       ; masked until the RET (which takes it off)
    ld sp, env_user_entry_tramp ; -> 0xFF42: LD SP, HL / EX DE, HL / JP (HL)
    ld a, SYS_MODE_USER         ; default 0x26 (bit 5 = 1 for MMU v4c)
    bit 2, (ix + ENV_OFF_POLICY) ; ENV_POL_LOCK_PORTS?
    jr z, @eu_nop_lock
    or 0x10                     ; bit 4 = 1 (PORT_LOCK -> 0x36)
@eu_nop_lock:
    bit 3, (ix + ENV_OFF_POLICY) ; ENV_POL_NO_RST20_TRAP?
    jr z, @eu_f0_ok
    and 0xDF                    ; clear bit 5 -> 0x06 (legacy native RST 20h)
@eu_f0_ok:
    out (PORT_SYS_MODE), a
    ld a, 1
    ld (env_ctx), a
    out (PORT_INT_OFF), a       ; sup_depth++ so RET (-1) never underflows to NMI!
    xor a
    out (PORT_EXIT), a          ; arm the exit (bit 3 = 0) strictly right before RET!
@eu_go:
    ret                         ; -> user mode, at the entry point
@eu_err:
    pop de
    pop bc
    pop iy
    pop ix
    ret

; Back from ENV_EXIT to the caller of enter_user (IX = env, A = exit code).
; We are in a syscall, on the kernel stack.
env_return_to_parent:
    ld c, a
    ld a, (ix + ENV_OFF_PARENT)
    ld (env_current_id), a
    ld a, (env_sv_bank)
    out (PORT_WIN), a
    ld a, (ix + ENV_OFF_PGATE)
    out (PORT_GATE_LO), a
    ld a, (ix + ENV_OFF_PGATE + 1)
    out (PORT_GATE_HI), a
    ld hl, (env_sys_isr)
    ld (0x0039), hl
    ld hl, (env_sys_rst)
    ld (0x0020), hl
    ld a, (env_sys_rst + 2)
    ld (0x0022), a
    ld l, (ix + ENV_OFF_PSP)
    ld h, (ix + ENV_OFF_PSP + 1)
    ld sp, hl
    ld a, c
    and a                       ; CF = 0
    bit 2, (ix + ENV_OFF_IFF)   ; the caller's IFF (keeps CF)
    pop de
    pop bc
    pop iy
    pop ix
    ret z
    ei
    ret

; -------------------------------------------------------------------
; Interrupts. The MMU reads the vector of an interrupt taken in user mode
; with the supervisor's map, so they all come here (the caller's 0038h, see
; enter_user). From user mode the SP is the user's, which means nothing in
; our map: switch first, then look. From the kernel (a syscall with
; interrupts on, or a nested one in here) the stack is ours already.
; MMU v4b: an interrupt from the user adds 1 to the INT_OFF depth; it comes
; off (OUT (E9h),A) once on our stack, before the system's handler.
; -------------------------------------------------------------------
env_isr:
    ld (env_k_isr_sp), sp
    ld sp, env_isr_tmp_top
    push af
    ld a, (env_ctx)
    or a
    jr nz, @isr_u
    pop af                      ; kernel: back to its stack, to the system's handler
    ld sp, (env_k_isr_sp)
    jr env_isr_sys
@isr_u:
    xor a
    ld (env_ctx), a
    pop af
    push hl
    ld hl, (env_k_isr_sp)
    ld (env_isr_usp), hl
    pop hl
    push af
    ld a, (sched_active)
    or a
    jr z, @use_env_istk
    pop af
    ld sp, (sched_cur_ktop)
    jr @istk_ok
@use_env_istk:
    pop af
    ld sp, env_istack_top
@istk_ok:
    out (PORT_INT_ON), a        ; depth 0 (any A)
    push hl
    ld hl, (env_isr_usp)
    ld (env_isr_usp), hl
    ld hl, (__env_uirq)
    inc hl
    ld (__env_uirq), hl
    pop hl
    call env_isr_sys            ; EI + RETI back here
    push af
    ld a, (ovl_depth)
    or a
    jr nz, @skip_preempt
    ld a, (sched_need_resched)
    or a
    call nz, sched_isr_preempt
@skip_preempt:
    out (PORT_INT_OFF), a       ; masked until the RET
    xor a
    out (PORT_EXIT), a          ; arm the exit (bit 3 = 0)
    inc a
    ld (env_ctx), a
    pop af
    ld sp, (env_isr_usp)
    ret                         ; back to the user, interrupts on
; -------------------------------------------------------------------
; MMU v4b: RST 20h (RST_USER_HOOK) in user mode traps into the supervisor at
; 0020h (enter_user puts a JP here), with the interrupts masked (depth 1)
; and the user's SP. RST_SRC (E0h-E1h) has the return address, which is
; also on the user's stack. No service is defined yet, so it goes straight
; back: RST 20h is a no-op for the user (registers and flags kept). The
; interrupts stay masked all the way; the RET takes the depth back to 0.
; -------------------------------------------------------------------
env_isr_sys:                    ; jumps to the system's handler
    push hl
    ld hl, (env_sys_isr)
    ex (sp), hl
    ret

env_rst_hook:
    ld (env_usp), sp
    ld sp, env_kstack_top
    push hl
    push de
    push bc
    push af
    in a, (MMU_PORT_RST_SRC_LO)
    ld l, a
    in a, (MMU_PORT_RST_SRC_HI)
    ld h, a
    dec hl                      ; HL = адрес вызванного RST 20h (слот в VTABLE)
    ld de, MM_DRV_KSTACK
    or a
    sbc hl, de
    jp nc, @rst_deny            ; >= конца занятой DRV_VTABLE (включая 0xFF0C undefined_method) -> deny
    add hl, de
    ld de, MM_DRV_VTABLE
    or a
    sbc hl, de
    jp c, @rst_noop_bc          ; ниже 0xFAC0 -> no-op (ENVSYS step 19)
    push hl                     ; сохраняем offset
    ; Проверка строгой кратности 5: (offset % 5) == 0
    ld de, 5
@rst_mod5:
    or a
    sbc hl, de
    jr nc, @rst_mod5
    add hl, de
    ld a, l
    or a
    pop hl                      ; восстанавливаем offset
    jp nz, @rst_deny            ; вызов не по границе 5-байтового слота -> deny
    ld de, MM_DRV_VTABLE
    add hl, de                  ; HL = точный 5-байтовый слот DRV_VTABLE
    ; Проверка валидного опкода слота (0xC3 = JP или 0xEF = RST 28h; запрет 0xE9 = JP (HL))
    ld a, (hl)
    cp 0xC3
    jr z, @rst_op_ok
    cp 0xEF
    jp nz, @rst_deny
@rst_op_ok:
    ld (env_rst_slot), hl
    ; Проверка политики текущего окружения (ENV_OFF_POLICY)
    push ix
    call get_cur_env_ptr
    ld a, 0
    jr c, @rst_pol_ok
    ld a, (ix + ENV_OFF_POLICY)
@rst_pol_ok:
    pop ix
    bit 0, a                    ; ENV_POL_NO_TRAMP?
    jp nz, @rst_deny
    bit 1, a                    ; ENV_POL_NO_SYS_DRV?
    jr z, @rst_allow
    ; Запрет системных слотов (MMU/MMU_MGR/ENV: 0xFAC0..__env_vtable_end)
    ld hl, (env_rst_slot)
    ld de, __env_vtable_end
    or a
    sbc hl, de
    jr c, @rst_deny
@rst_allow:
    pop af
    pop bc
    pop de
    pop hl
    push hl
    push de
    push af
    ld hl, (env_rst_slot)
    xor a
    ld (env_ctx), a             ; в ядре (для ISR)
    ;out (PORT_INT_ON), a       ; keep masked while BANK_0 is ROM
    pop af
    pop de
    pop hl
    push af
    in a, (MMU_PORT_BANK_0)
    ld (env_rst_b0), a
    xor a
    out (MMU_PORT_BANK_0), a    ; Окно 0 = ROM (0x0028: jp ovl_call)
    pop af
    push ix
    push iy
    ld c, a
    in a, (PORT_WIN)
    ld b, a
    push bc
    ld a, 1
    ld (drv_origin), a          ; ORIGIN_USER на время вызова из 1 КБ трамплина
    ld a, c
    ld ix, (env_rst_slot)
    call @rst_call_ix
    push af
    xor a
    ld (drv_origin), a          ; восстанавливаем ORIGIN_SUPERVISOR
    pop af
    pop bc
    ld c, a
    ld a, b
    out (PORT_WIN), a
    ld a, c
    pop iy
    pop ix
    push af
    ld a, (env_rst_b0)
    out (MMU_PORT_BANK_0), a    ; восстанавливаем Окно 0
    ;out (PORT_INT_OFF), a      ; already masked
    xor a
    out (PORT_EXIT), a          ; взводим выход из супервизора (bit 3 = 0)
    inc a
    ld (env_ctx), a
    pop af
@rst_ret_u:
    ld sp, (env_usp)
    ret                         ; -> возврат в User-режим после CALL __drv_fn

@rst_call_ix:
    jp (ix)

@rst_noop_bc:
    pop af
    pop bc
    pop de
    pop hl
    push af
    xor a
    out (PORT_EXIT), a          ; arm the exit (bit 3 = 0)
    pop af
    jr @rst_ret_u

@rst_deny:
    pop af
    pop bc
    pop de
    pop hl
    xor a
    out (PORT_EXIT), a          ; arm the exit (bit 3 = 0)
    ld a, ERR_NOT_SUPPORTED
    scf                         ; CF = 1, A = ERR_NOT_SUPPORTED
    jr @rst_ret_u



; IX = env: its map to the user's set (FBh, FCh-FFh). Keeps BC, DE, HL.
apply_cur_env_hw_map:
    push bc
    ld a, (ix + ENV_OFF_USLOT)
    out (MMU_PORT_USER_SLOT), a
    ld a, (ix + ENV_OFF_UMAP)
    out (PORT_UBANK0), a
    ld a, (ix + ENV_OFF_UMAP + 1)
    out (PORT_UBANK0 + 1), a
    ld a, (ix + ENV_OFF_UMAP + 2)
    out (PORT_UBANK0 + 2), a
    ld a, (ix + ENV_OFF_UMAP + 3)
    out (PORT_UBANK0 + 3), a
    pop bc
    ret

; A = function, C = first argument, IX = env. Jumps to the function with
; A = C and BC, DE, HL as they came.
syscall_dispatch:
    push hl
    ld hl, sys_tab
@sd_lp:
    cp (hl)
    inc hl
    jr z, @sd_hit
    inc hl
    inc hl
    bit 7, (hl)                 ; end of the table: FFh
    jr z, @sd_lp
    pop hl
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@sd_hit:
    ld a, (hl)
    inc hl
    ld h, (hl)
    ld l, a
    ex (sp), hl                 ; the function on the stack, HL back
    ld a, c
    ret

sys_tab:
    db 0x01
    dw api_seg_alloc
if ENV_ENABLE_PLANNED
    db 0x02
    dw api_seg_alloc_n
endif
    db 0x03
    dw api_seg_free
    db 0x04
    dw api_seg_query
    db 0x05
    dw api_put_page
    db 0x06
    dw api_unput_page
    db 0x07
    dw api_get_page
    db 0x08
    dw api_mem_info
    db 0x10
    dw api_block_alloc
if ENV_ENABLE_PLANNED
    db 0x11
    dw api_block_write
    db 0x12
    dw api_block_read
    db 0x13
    dw api_block_fill
    db 0x14
    dw api_block_copy
    db 0x16
    dw api_blit
    db 0x17
    dw api_blit_wait
endif
    db 0x15
    dw api_seg_range_copy
    db 0x31
    dw api_env_exit
    db 0x32
    dw env_cur_id_impl
    db 0x33
    dw api_env_share
    db 0xFF

; -------------------------------------------------------------------
; API сегментов, страниц и блоков
; -------------------------------------------------------------------
api_seg_alloc:
    call htab_find_free_1
    ret c
    ld d, a

    ld a, (env_current_id)
    ld c, a
    call __mmu_mgr_alloc_seg
    ret c

    ld e, a
    ld a, d
    ld c, HFLAG_OWNED | 0x03
    call htab_write_entry
    ld a, d
    and a
    ret

; -------------------------------------------------------------------
; 0x15 SEG_RANGE_COPY: HL = user pointer to the descriptor of mmu_copy.asm,
; with handles of the calling env instead of segments. The source handles
; need read rights, the destination ones write rights. The handles become
; segments in env_sg_desc and __mmu_seg_range_copy does the rest.
; -> CF = 0, A = DMA requests | CF = 1, A = ERR_*
; -------------------------------------------------------------------
api_seg_range_copy:
    ex de, hl                       ; DE = user descriptor
    ld hl, env_sg_desc
    ld bc, SG_HDR + 2 * SG_MAX_CHAIN    ; the largest one: the chains always fit
    call copy_user_to_buf
    jr sg_translate

; +30 seg_copy: the same, with the descriptor in kernel memory. Keeps BC, DE, HL.
env_seg_copy_impl:
    push bc
    push de
    push hl
    push ix
    ld de, env_sg_desc
    ld bc, SG_HDR + 2 * SG_MAX_CHAIN
    ldir
    call get_cur_env_ptr
    call nc, sg_translate
    pop ix
    pop hl
    pop de
    pop bc
    ret

sg_translate:
    ld hl, env_sg_desc + SG_HDR
    ld a, (env_sg_desc + 0)
    ld d, HRIGHT_READ
    call sg_handles
    ret c
    ld a, (env_sg_desc + 1)
    ld d, HRIGHT_WRITE
    call sg_handles
    ret c
    ld hl, env_sg_desc
    jp __mmu_seg_range_copy

; HL -> A handles (1..SG_MAX_CHAIN), D = right needed: each handle -> its segment
sg_handles:
    ld b, a
    dec a
    cp SG_MAX_CHAIN
    ld a, ERR_INVALID_PARAM
    ccf
    ret c
@lp:
    push bc
    push de
    ld a, (hl)
    push hl
    call htab_read_entry            ; -> E = segment, C = flags
    pop hl
    jr c, @x
    ld (hl), e
    pop de
    ld a, c
    and d
    jr z, @prot
    inc hl
    pop bc
    djnz @lp
    and a
    ret
@prot:
    pop bc
    ld a, ERR_MEMORY_PROTECT
    scf
    ret
@x:
    pop de
    pop bc
    ret


if ENV_ENABLE_PLANNED ;; ------------------------------------------------------

api_seg_alloc_n:
    ; A = кол-во (1..8), B = hint, HL = буфер для handle'ов
    ; Упрощённая версия: всё или ничего, через последовательные SEG_ALLOC
    cp 1
    jr c, @san_bad
    cp 9
    jr nc, @san_bad
    ld (env_req_tmp + 0), a      ; count
    ld a, b
    ld (env_req_tmp + 1), a      ; hint
    ld (env_req_tmp + 2), hl     ; buffer (LD (nn),HL)
    ld a, (env_req_tmp + 0)
    ld b, a                      ; B = счётчик оставшихся
    ld hl, (env_req_tmp + 2)     ; HL = буфер
@san_loop:
    push bc
    push hl
    ld a, (env_req_tmp + 1)      ; hint
    ld b, a
    call api_seg_alloc
    pop hl
    pop bc
    jr c, @san_fail
    ld (hl), a                   ; сохранить handle
    inc hl
    djnz @san_loop
    xor a
    ret
@san_fail:
    ; Откат: освободить уже выделенные
    push af
    ld hl, (env_req_tmp + 2)
    ld a, (env_req_tmp + 0)
    sub b                        ; сколько выделено
    ld b, a
@san_roll:
    ld a, b
    or a
    jr z, @san_roll_done
    ld a, (hl)
    push hl
    push bc
    call api_seg_free
    pop bc
    pop hl
    inc hl
    djnz @san_roll
@san_roll_done:
    pop af
    scf
    ret
@san_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
endif ;; ------------------------------------------------------

api_seg_free:
    call htab_read_entry
    ret c
    ld a, c
    and HFLAG_OWNED
    jr z, @not_own
    ld a, c
    and HFLAG_POOL_PART
    jr nz, @not_own

    ld a, c
    and HFLAG_POOL_HEAD
    jr nz, @free_blk

    ld a, b
    call unmap_handle_if_mapped
    ld a, b
    call htab_clear_entry
    ld a, (env_current_id)
    ld c, a
    ld a, e
    jp __mmu_mgr_release_seg

@free_blk:
    ld d, 4
@blk_lp:
    ld a, b
    call htab_read_entry
    ld a, b
    call unmap_handle_if_mapped
    ld a, b
    call htab_clear_entry
    push bc
    push de
    ld a, (env_current_id)
    ld c, a
    ld a, e
    call __mmu_mgr_release_seg
    pop de
    pop bc
    inc b
    dec d
    jr nz, @blk_lp
    xor a
    ret

@not_own:
    ld a, ERR_NOT_OWNER
    scf
    ret

api_seg_query:
    call ovl_call
    db OVL_ID_ENV, 0
    dw api_seg_query_ovl
    ret

api_put_page:
    cp 4
    jr nc, @bad
    ld d, a
    ld e, b
    call bit_mask_from_idx
    and (ix + ENV_OFF_PINMASK)
    jr nz, @pin
    call self_page
    jr z, @self
    ld a, e
    call htab_read_entry
    ret c
    push bc
    ld c, d
    ld b, 0
    push ix
    pop hl
    add hl, bc
    push hl
    ld bc, ENV_OFF_UMAP
    add hl, bc
    ld (hl), e
    pop hl
    ld bc, ENV_OFF_HMAP
    add hl, bc
    pop bc
    ld (hl), b
    call apply_cur_env_hw_map
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
@pin:
    ld a, ERR_PINNED
    scf
    ret
@self:
    ld a, ERR_SELF_UNMAP
    scf
    ret

api_unput_page:
    cp 4
    jr nc, @bad
    ld d, a
    call bit_mask_from_idx
    and (ix + ENV_OFF_PINMASK)
    jr nz, @pin
    call self_page
    jr z, @self

    ld a, (ix + ENV_OFF_SYSBLK)
    or a
    jr z, @clr
    add a, d
    ld b, a
    ld a, d
    jp api_put_page
@clr:
    ld c, d
    ld b, 0
    push ix
    pop hl
    add hl, bc
    ld bc, ENV_OFF_HMAP
    add hl, bc
    ld (hl), 0
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret
@pin:
    ld a, ERR_PINNED
    scf
    ret
@self:
    ld a, ERR_SELF_UNMAP
    scf
    ret

api_get_page:
    cp 4
    jr nc, @bad
    ld c, a
    ld b, 0
    push ix
    pop hl
    add hl, bc
    ld bc, ENV_OFF_HMAP
    add hl, bc
    ld b, (hl)
    xor a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

api_mem_info:
    push hl
    ld hl, env_req_tmp
    ld a, MMU_MGR_CMD_INFO
    call __mmu_mgr_command
    pop de
    ld hl, env_req_tmp
    ld bc, 10
    jp copy_buf_to_user

; D = page -> Z if it holds the user's return address or stack (B4)
self_page:
    ld hl, (env_usp)
    ld a, h
    call @sp_pg
    ret z
    inc hl
    call peek_user              ; high byte of the return address
@sp_pg:
    rlca
    rlca
    and 0x03
    cp d
    ret

api_block_alloc:
    call ovl_call
    db OVL_ID_ENV, 0
    dw api_block_alloc_ovl
    ret

if ENV_ENABLE_PLANNED ;; ------------------------------------------------------
api_block_write:
    ; HL -> {block, offset16, z80_addr, len16}
    ex de, hl
    ld hl, env_req_tmp + 0
    ld bc, 8
    call copy_user_to_buf
    ret c
    ; Проверка: len16 <= 0x4000, иначе ERR_INVALID_PARAM
    ld hl, (env_req_tmp + 6)
    ld a, h
    or a
    jr nz, @bw_bad
    ld hl, (env_req_tmp + 4)     ; z80_addr
    ld a, h
    and 0xC0
    cp 0xC0
    jr nz, @bw_bad
    ; Здесь должен быть цикл копирования через Page 2; в шаге 1 — заглушка
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@bw_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

api_block_read:
    ; HL -> {block, offset16, z80_addr, len16}
    ex de, hl
    ld hl, env_req_tmp + 0
    ld bc, 8
    call copy_user_to_buf
    ret c
    ld hl, (env_req_tmp + 6)
    ld a, h
    or a
    jr nz, @br_bad
    ld hl, (env_req_tmp + 4)
    ld a, h
    and 0xC0
    cp 0xC0
    jr nz, @br_bad
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@br_bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

api_block_fill:
    ex de, hl
    ld hl, env_req_tmp + 10
    ld bc, 6
    call copy_user_to_buf
    ret c
    ld a, (env_req_tmp + 10)
    ld hl, (env_req_tmp + 11)
    call env_h2p_impl
    ret c
    ld a, l
    ld (env_req_tmp + 3), a
    ld a, h
    ld (env_req_tmp + 4), a
    ld a, e
    ld (env_req_tmp + 5), a
    ld hl, (env_req_tmp + 13)
    ld (env_req_tmp + 6), hl
    ld a, (env_req_tmp + 15)
    ld (env_req_tmp + 14), a
    ld hl, 1
    ld (env_req_tmp + 8), hl
    dec hl
    ld (env_req_tmp + 10), hl
    ld (env_req_tmp + 12), hl
    ld a, 1
    ld (env_req_tmp + 15), a
    ld hl, env_req_tmp
    call __dmaq_submit
    ret c
    jp __dmaq_wait

api_block_copy:
    ex de, hl
    ld hl, env_req_tmp + 8
    ld bc, 8
    call copy_user_to_buf
    ret c
    ld a, (env_req_tmp + 8)
    ld hl, (env_req_tmp + 9)
    call env_h2p_impl
    ret c
    ld a, l
    ld (env_req_tmp + 0), a
    ld a, h
    ld (env_req_tmp + 1), a
    ld a, e
    ld (env_req_tmp + 2), a
    ld a, (env_req_tmp + 11)
    ld hl, (env_req_tmp + 12)
    call env_h2p_impl
    ret c
    ld a, l
    ld (env_req_tmp + 3), a
    ld a, h
    ld (env_req_tmp + 4), a
    ld a, e
    ld (env_req_tmp + 5), a
    ld hl, (env_req_tmp + 14)
    ld (env_req_tmp + 6), hl
    ld hl, 1
    ld (env_req_tmp + 8), hl
    dec hl
    ld (env_req_tmp + 10), hl
    ld (env_req_tmp + 12), hl
    xor a
    ld (env_req_tmp + 14), a
    ld (env_req_tmp + 15), a
    ld hl, env_req_tmp
    call __dmaq_submit
    ret c
    jp __dmaq_wait

api_blit:
    ex de, hl
    ld hl, -16
    add hl, sp
    ld sp, hl
    ex de, hl
    ex de, hl
    ld bc, 16
    call copy_user_to_buf
    jr c, @err_sp
    ld hl, 0
    add hl, sp
    ld a, (hl)
    inc hl
    ld e, (hl)
    inc hl
    ld d, (hl)
    ex de, hl
    call env_h2p_impl
    jr c, @err_sp
    ld a, l
    ld (env_req_tmp + 0), a
    ld a, h
    ld (env_req_tmp + 1), a
    ld a, e
    ld (env_req_tmp + 2), a
    ld hl, 3
    add hl, sp
    ld a, (hl)
    inc hl
    ld e, (hl)
    inc hl
    ld d, (hl)
    ex de, hl
    call env_h2p_impl
    jr c, @err_sp
    ld a, l
    ld (env_req_tmp + 3), a
    ld a, h
    ld (env_req_tmp + 4), a
    ld a, e
    ld (env_req_tmp + 5), a
    ld hl, 6
    add hl, sp
    ld de, env_req_tmp + 6
    ld bc, 10
    ldir
    ld hl, 16
    add hl, sp
    ld sp, hl
    ld hl, env_req_tmp
    jp __dmaq_submit
@err_sp:
    ld hl, 16
    add hl, sp
    ld sp, hl
    ld a, ERR_INVALID_PARAM
    scf
    ret

api_blit_wait:
    jp __dmaq_wait
endif ;; ------------------------------------------------------------

; -------------------------------------------------------------------
; Окружения: ENV_SHARE / ENV_EXIT / create_sys / handle_to_phys
; -------------------------------------------------------------------
; ENV_SHARE: C = handle, B = env id. The handle table is a parameter now
; (IX), so this works on the receiver's table without touching the current
; environment.
api_env_share:
    call ovl_call
    db OVL_ID_ENV, 0
    dw api_env_share_ovl
    ret

; ENV_EXIT: C = exit code. Frees the environment's handles and its record
; and goes back to the caller of enter_user, which gets the exit code in A.
api_env_exit:
    ld (ix + ENV_OFF_EXIT), a
    ld b, 1
@clp:
    ld a, b
    call htab_read_entry
    jr c, @nxt
    ld a, b
    call htab_clear_entry
    ld a, (env_current_id)
    ld c, a
    ld a, e
    call __mmu_mgr_release_seg
@nxt:
    inc b
    ld a, b
    cp MAX_HANDLES
    jr c, @clp
    ld (ix + ENV_OFF_STATE), ENV_STATE_FREE
    ld a, (ix + ENV_OFF_EXIT)
    jp env_return_to_parent

env_h2p_impl:
    push ix
    push bc
    push hl
    ld b, a
    call get_cur_env_ptr        ; IX = env (clobbers DE, HL)
    pop hl
    push hl
    jr c, @bad
    ld a, h
    rlca
    rlca
    and 0x03
    ld d, a
    ld a, b
    call htab_read_entry
    jr c, @bad
    ld a, d
    or a
    jr z, @ok
    bit 6, c
    jr z, @bad
    ld a, b
    add a, d
    call htab_read_entry
    jr c, @bad
@ok:
    pop hl
    ld a, h
    and 0x3F
    ld h, a
    ld a, e
    call __mmu_seg_to_phys
    pop bc
    pop ix
    and a
    ret
@bad:
    pop hl
    pop bc
    pop ix
    ld a, ERR_INVALID_PARAM
    scf
    ret

; -------------------------------------------------------------------
; Внутренние хелперы
; -------------------------------------------------------------------
; -------------------------------------------------------------------
; User memory from the kernel (mapper v3): the kernel's page 1 (PORT_WIN) is
; the window. The syscall gate and enter_user put the kernel's own bank
; back before going to the user. IX = env.
; -------------------------------------------------------------------
; HL = user address -> HL = the same byte in the window (mapped). Keeps BC, DE.
uwin_map:
    push de
    ld a, h
    rlca
    rlca
    and 0x03
    ld e, a
    ld d, 0
    push hl
    push ix
    pop hl
    add hl, de
    ld de, ENV_OFF_UMAP
    add hl, de
    ld a, (hl)                  ; the segment of that page
    out (PORT_WIN), a
    pop hl
    ld a, h
    and 0x3F
    or 0x40
    ld h, a
    pop de
    ret

; HL = user address -> A = byte. Keeps BC, DE, HL.
peek_user:
    push hl
    call uwin_map
    ld a, (hl)
    pop hl
    ret

; HL = user address, A = byte. Keeps BC, DE, HL.
poke_user:
    push hl
    push af
    call uwin_map
    pop af
    ld (hl), a
    pop hl
    ret

; DE = user source, HL = kernel buffer, BC = count (> 0)
copy_user_to_buf:
    ex de, hl
    call peek_user
    ex de, hl
    ld (hl), a
    inc hl
    inc de
    dec bc
    ld a, b
    or c
    jr nz, copy_user_to_buf
    ret

; HL = kernel buffer, DE = user destination, BC = count (> 0). A = 0, CF = 0.
copy_buf_to_user:
    ld a, (hl)
    ex de, hl
    call poke_user
    ex de, hl
    inc hl
    inc de
    dec bc
    ld a, b
    or c
    jr nz, copy_buf_to_user
    ret

get_cur_env_ptr:
    ld a, (env_current_id)
    get_env_ptr_by_id:
    sub ENV_ID_BASE
    jr c, @inv
    cp MAX_ENVS
    jr nc, @inv
    ld l, a
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    ld d, h
    ld e, l
    add hl, hl
    add hl, de
    ld de, env_table
    add hl, de
    push hl
    pop ix
    and a
    ret
@inv:
    ld a, ERR_INVALID_PARAM
    scf
    ret

; A = handle, IX = env -> HL = &entry. Keeps BC and DE: callers keep the
; segment in E and the page index in D across this call.
htab_get_entry_ptr:
    or a
    jr z, @inv
    cp MAX_HANDLES
    jr nc, @inv
    push de
    ld l, (ix + ENV_OFF_HTAB)
    ld h, (ix + ENV_OFF_HTAB + 1)
    ld e, a
    ld d, 0
    add hl, de
    add hl, de
    pop de
    and a
    ret
@inv:
    ld a, ERR_INVALID_PARAM
    scf
    ret

htab_read_entry:
    ld b, a
    call htab_get_entry_ptr
    ret c
    ld e, (hl)
    inc hl
    ld c, (hl)
    ld a, c
    and HFLAG_VALID
    jr z, @emp
    and a
    ret
@emp:
    ld a, ERR_NOT_OWNER
    scf
    ret

htab_write_entry:
    push hl
    call htab_get_entry_ptr
    jr c, @err
    ld (hl), e
    inc hl
    ld (hl), c
    pop hl
    and a
    ret
@err:
    pop hl
    ret

htab_clear_entry:
    push de
    push bc
    ld e, 0
    ld c, e
    call htab_write_entry
    pop bc
    pop de
    ret

htab_find_free_1:
    ld b, 1
@lp:
    ld a, b
    call htab_get_entry_ptr
    ret c
    inc hl
    ld a, (hl)
    and HFLAG_VALID
    jr z, @fnd
    inc b
    ld a, b
    cp MAX_HANDLES
    jr c, @lp
    ld a, ERR_NO_HANDLE
    scf
    ret
@fnd:
    ld a, b
    and a
    ret

htab_find_free_block4:
    ld b, 4
@bl:
    ld a, b
    call htab_get_entry_ptr
    ret c
    inc hl
    ld a, (hl)
    and HFLAG_VALID
    jr nz, @nx
    inc hl
    inc hl
    ld a, (hl)
    and HFLAG_VALID
    jr nz, @nx
    inc hl
    inc hl
    ld a, (hl)
    and HFLAG_VALID
    jr nz, @nx
    inc hl
    inc hl
    ld a, (hl)
    and HFLAG_VALID
    jr z, @fnd
@nx:
    ld a, b
    add a, 4
    ld b, a
    cp MAX_HANDLES
    jr c, @bl
    ld a, ERR_NO_HANDLE
    scf
    ret
@fnd:
    ld a, b
    and a
    ret

unmap_handle_if_mapped:
    push bc
    push de
    push hl
    ld d, a
    ld b, 0
@lp:
    push ix
    pop hl
    ld a, ENV_OFF_HMAP
    add a, b
    ld e, a
    ld a, d
    ld d, 0
    add hl, de
    ld d, a
    ld a, (hl)
    cp d
    jr nz, @nx
    ld a, b
    push bc
    push de
    call api_unput_page
    pop de
    pop bc
@nx:
    inc b
    ld a, b
    cp 4
    jr c, @lp
@dn:
    pop hl
    pop de
    pop bc
    ret

; A = 0..3 -> A = 1 << A. (It used to test Z, which nobody had set: with
; A = 0, DJNZ went round 256 times and gave 0, so page 0 was never pinned.)
bit_mask_from_idx:
    ld b, a
    inc b
    ld a, 0x80
@sh:
    rlca
    djnz @sh
    ret
section OVL_ENV_P1
api_seg_query_ovl:
    call htab_read_entry
    ret c
    ld a, e
    call __mmu_sbank_of
    inc a
    ld b, a
    ld a, c
    and HFLAG_VALID
    ld c, a
    ld d, 0
    bit 6, c
    jr nz, @pool
    bit 5, c
    jr z, @ok
@pool:
    ld d, 1
    bit 4, c
    jr z, @ok
    ld d, 2
@ok:
    xor a
    ret

api_block_alloc_ovl:
    cp 2
    jr nc, @bad
    ld d, a
    call htab_find_free_block4
    ret c
    ld e, a
    ld a, (env_current_id)
    ld c, a
    call __mmu_mgr_alloc_block
    ret c
    push bc
    ld h, a
    ld l, e
    ld c, HFLAG_OWNED | HFLAG_POOL_HEAD | 0x03
    ld a, d
    or a
    jr z, @wh
    set 4, c
@wh:
    ld a, l
    ld e, h
    call htab_write_entry
    ld c, HFLAG_OWNED | HFLAG_POOL_PART | 0x03
    ld a, d
    or a
    jr z, @wt
    set 4, c
@wt:
    ld b, 3
@tl:
    inc l
    inc h
    ld a, l
    ld e, h
    call htab_write_entry
    djnz @tl
    pop bc
    ld a, l
    sub 3
    and a
    ret
@bad:
    ld a, ERR_INVALID_PARAM
    scf
    ret

api_env_share_ovl:
    ld d, b
    call htab_read_entry
    ret c
    push de
    ld a, d
    call get_env_ptr_by_id      ; IX = receiver (clobbers DE, HL)
    pop de
    ret c
    ld a, (ix + ENV_OFF_STATE)
    or a                        ; ENV_STATE_FREE
    jr z, @inv

    ; C = флаги исходной записи, E = сегмент
    bit 6, c                         ; HFLAG_POOL_HEAD?
    jr z, @share_1

    ; --- блок: 4 выровненные записи + retain на все 4 сегмента ---
    push bc
    push de
    call htab_find_free_block4
    pop de
    pop bc
    jr c, @fail
    ld b, a                          ; B = h (кратно 4)
    ld d, 4
@share_blk:
    ld a, c
    and (~HFLAG_OWNED) & 0xFF
    or HFLAG_SHARED
    ld c, a
    ld a, b
    call htab_write_entry
    ld a, e
    call __mmu_mgr_retain_seg
    inc b
    inc e
    dec d
    jr nz, @share_blk
    jr @share_ok

@share_1:
    push bc
    push de
    call htab_find_free_1
    pop de
    pop bc
    jr c, @fail
    ld b, a
    ld a, c
    and (~HFLAG_OWNED) & 0xFF
    or HFLAG_SHARED
    ld c, a
    ld a, b
    call htab_write_entry
    ld a, e
    call __mmu_mgr_retain_seg

@share_ok:
    ld a, b
    and a
    ret

@fail:
    ld a, ERR_NO_HANDLE
    scf
    ret
@inv:
    ld a, ERR_INVALID_PARAM
    scf
    ret

env_create_sys_impl:
    push bc
    push de
    push hl
    push ix
    ld ix, env_table
    ld b, 0
@fe:
    ld a, (ix + ENV_OFF_STATE)
    cp ENV_STATE_FREE
    jr z, @fnd
    ld de, ENV_DESC_SIZE
    add ix, de
    inc b
    ld a, b
    cp MAX_ENVS
    jr c, @fe
    pop ix
    pop hl
    pop de
    pop bc
    ld a, ERR_NO_MEMORY
    scf
    ret
@fnd:
    ld a, b
    add a, ENV_ID_BASE
    ld c, a
    push bc
    push ix
    ld b, 0
    call __mmu_mgr_alloc_block
    pop ix
    pop bc
    jp c, @afail
    ld d, a
    ld l, b                     ; its handle table: env_htabs + index * 64
    ld h, 0
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    add hl, hl
    push de
    ld de, env_htabs
    add hl, de
    pop de
    ld (ix + ENV_OFF_HTAB), l
    ld (ix + ENV_OFF_HTAB + 1), h
    ld (ix + ENV_OFF_STATE), ENV_STATE_READY
    ld a, (env_current_id)
    ld (ix + ENV_OFF_PARENT), a
    ld (ix + ENV_OFF_EXIT), 0
    ld (ix + ENV_OFF_IFF), 0
    ld (ix + ENV_OFF_USLOT), USER_SLOT_ALL_S3
    ld (ix + ENV_OFF_UMAP + 0), d
    inc d
    ld (ix + ENV_OFF_UMAP + 1), d
    inc d
    ld (ix + ENV_OFF_UMAP + 2), d
    inc d
    ld (ix + ENV_OFF_UMAP + 3), d
    dec d
    dec d
    dec d
    ld (ix + ENV_OFF_PINMASK), 0x09    ; pages 0 (code) and 3 (gate and stack)
    ld (ix + ENV_OFF_SYSBLK), 4
    ld (ix + ENV_OFF_SP), ENV_USER_STACK_TOP % 256   ; separate user stack in Window 2 (0xC000)
    ld (ix + ENV_OFF_SP + 1), ENV_USER_STACK_TOP / 256
    push bc
    ld a, 4
    ld e, d
    ld c, HFLAG_OWNED | HFLAG_POOL_HEAD | HFLAG_SYS | HFLAG_PINNED | 0x03
    call htab_write_entry
    ld a, 5
    inc d
    ld e, d
    ld c, HFLAG_OWNED | HFLAG_POOL_PART | HFLAG_SYS | 0x03
    call htab_write_entry
    ld a, 6
    inc d
    ld e, d
    ld c, HFLAG_OWNED | HFLAG_POOL_PART | HFLAG_SYS | 0x03
    call htab_write_entry
    ld a, 7
    inc d
    ld e, d
    ld c, HFLAG_OWNED | HFLAG_POOL_PART | HFLAG_SYS | 0x03
    call htab_write_entry
    ld (ix + ENV_OFF_HMAP + 0), 4
    ld (ix + ENV_OFF_HMAP + 1), 5
    ld (ix + ENV_OFF_HMAP + 2), 6
    ld (ix + ENV_OFF_HMAP + 3), 7      ; mapper v3: all 64 KB are its own
    ; Прошиваем 1 КБ пользовательский трамплин, трамплин входа и шлюз (0xFFFB) в странице 3 (Slot 3, D + 3)
    in a, (MMU_PORT_SUPER_SLOT)
    push af
    ld a, 0xFF
    out (MMU_PORT_SUPER_SLOT), a
    in a, (MMU_PORT_BANK_2)
    push af
    ld a, d
    out (MMU_PORT_BANK_2), a
    ld hl, 0x8000 + (MM_DRV_VTABLE & 0x3FFF)
    ld b, (MM_DRV_KSTACK - MM_DRV_VTABLE) / 5
@utr_loop:
    ld (hl), 0xE7               ; +0: VHOOK_USER: RST 20h (MMU v4b trap)
    inc hl
    ld (hl), 0xC9               ; +1: RET обратно в User-код
    inc hl
    ld (hl), 0                  ; +2: 0
    inc hl
    ld (hl), 0                  ; +3: 0
    inc hl
    ld (hl), 0                  ; +4: 0 (итого ровно 5 байт!)
    inc hl
    djnz @utr_loop
    ; Копируем 5-байтный трамплин входа (env_user_entry_tramp) из Page 3 ядра в Page 3 пользователя (Окно 2)
    ld hl, env_user_entry_tramp
    ld d, h
    ld e, l
    res 6, d                    ; 0xC000..0xFFFF -> 0x8000..0xBFFF (Окно 2)
    ld bc, 5
    ldir
    ; Шлюз системных вызовов на 0xFFFB (в Окне 2 = 0xBFFB): OUT (F2h), A
    ld hl, 0xBFFB
    ld (hl), 0xD3
    inc hl
    ld (hl), 0xF2
    pop af
    out (MMU_PORT_BANK_2), a
    pop af
    out (MMU_PORT_SUPER_SLOT), a
    pop bc
    ld a, c
    and a
    pop ix
    pop hl
    pop de
    pop bc
    ret
@afail:
    pop ix
    pop hl
    pop de
    pop bc
    ld a, ERR_NO_MEMORY
    scf
    ret

