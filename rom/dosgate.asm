; =============================================================================
; DOSGATE.ASM - Puertas entre los programas .COM y el LX-DOS (Aleste LX)
; Shaeon (Carlos Palmero), para el core AlesteLX_MiSTer.
;
; Mapas de memoria (slot 3 del supervisor):
;   LX-DOS     ventanas 0-2 = bancos C0h, C1h, C2h   ventana 3 = ROM (drivers)
;   programa   ventanas 0-2 = bancos D0h, D1h, D2h   ventana 3 = ROM (drivers)
; (MM_SYS_SEG y MM_TPA_SEG de inc/hardware/memmap.inc)
; La ventana 3 es la unica comun, asi que aqui (DRV_CODE) estan las puertas:
;
;   __dos_exec        (desde el LX-DOS) pone el mapa del programa y salta a
;                     0100h con SP = MM_TPA_TOP (C5A0h) y 0000h en la pila.
;                     Vuelve cuando el programa acaba (JP 0, RET a 0000h o
;                     BDOS 0).
;   __dos_bdos_gate   CALL 5 -> JP C5A0h -> aqui. Guarda C y DE, pone el mapa
;                     del LX-DOS y llama a la rutina que este haya dejado en
;                     __dos_bdos_vec (con la pila del LX-DOS); vuelve con
;                     HL, A = L y B = H, como CP/M.
;   __dos_bios_gate   la tabla del BIOS de CP/M (C5A3h) llega aqui con A = n
;                     de funcion y C = caracter; llama a __dos_bios_vec.
;   __dos_isr_gate    IM 1 con el programa en marcha (su 0038h salta aqui):
;                     pone el mapa del LX-DOS, despacha la interrupcion y
;                     vuelve a dejar el mapa como estaba.
;   __dos_wboot_gate  0000h del programa: vuelve al LX-DOS (tras __dos_exec).
;
; Pilas y puntos de entrada de CP/M: en DOS_TOP (C000h-CA3Fh de la ventana 3,
; memmap.inc), la unica ventana que no cambia cuando los drivers y overlays
; cambian las ventanas 1 y 2. Tres partes que no se pisan:
;   C000h-C59Fh  pila del programa (0006h = C5A0h)
;   C5A0h-C63Fh  JP BDOS, tabla del BIOS y sus entradas (las escribe bdos.c)
;   C640h-CA3Fh  pila del LX-DOS; las llamadas al BDOS van en ella (exec_sp)
; =============================================================================

module dosgate

include "../inc/hardware/memmap.inc"

defc SYS_BANK0  = MM_SYS_SEG
defc SYS_BANK1  = MM_SYS_SEG + 1
defc SYS_BANK2  = MM_SYS_SEG + 2
defc TPA_BANK0  = MM_TPA_SEG
defc TPA_BANK1  = MM_TPA_SEG + 1
defc TPA_BANK2  = MM_TPA_SEG + 2

EXTERN __int_lx_dispatch, sched_need_resched, sched_isr_preempt
EXTERN _ctrl_c_pressed

PUBLIC __dos_exec, __dos_bdos_gate, __dos_bios_gate, __dos_isr_gate, __dos_wboot_gate
PUBLIC __dos_bdos_vec, __dos_bios_vec, __dos_reg_c, __dos_reg_de, __dos_reg_a
PUBLIC __dos_xret, __dos_ret_a, __dos_ret_bc, __dos_ret_de, __dos_ret_hl, __dos_reg_hl, __dos_reg_b, __dos_reg_hl_b

; DOS_TOP reservado en la ROM: mkrom para la compilacion si algo mas cae aqui.
; E5h para ver hasta donde han llegado las pilas.
SECTION DOS_TOP
PUBLIC __dos_top
__dos_top:
    defs MM_STACK_TOP - MM_DOS_TOP, 0xE5

SECTION DRV_CODE

map_sys:
    ld a, SYS_BANK0
    out (0xEC), a
    ld a, SYS_BANK1
    out (0xED), a
    ld a, SYS_BANK2
    out (0xEE), a
    ret

; Nota: entre el cambio de mapa y el de SP no se usa la pila (la de un mapa
; no se ve desde el otro).

; ---- desde el LX-DOS: el programa ya esta en los bancos de la TPA
__dos_exec:
    di
    ld (exec_sp), sp
    ld a, TPA_BANK0
    out (0xEC), a
    ld a, TPA_BANK1
    out (0xED), a
    ld a, TPA_BANK2
    out (0xEE), a
                                ; (la pila del LX-DOS deja de verse: sin pila aqui)
    ld sp, MM_TPA_TOP           ; pila del programa, debajo de las entradas de CP/M
    ld hl, 0                    ; (la del LX-DOS, con exec_sp, esta encima: no se pisan)
    push hl                     ; RET del programa = 0000h = vuelta al LX-DOS
    ei
    jp 0x0100

; ---- 0000h del programa. Con Ctrl+C (dos_ctrl_c_abort) _ctrl_c_pressed se
; queda a 1: el LX-DOS lo mira al volver (bdos.c) y lo pone a 0.
dos_ctrl_c_abort:
__dos_wboot_gate:
    di
    ld a, SYS_BANK0
    out (0xEC), a
    ld a, SYS_BANK1
    out (0xED), a
    ld a, SYS_BANK2
    out (0xEE), a
    ld sp, (exec_sp)
    ei
    ret                         ; vuelve de __dos_exec

; ---- CALL 5 (via BF00h): C = funcion, DE = parametro
__dos_bdos_gate:
    di
    ld (prog_sp), sp
    ld (__dos_reg_de), de
    ld (__dos_reg_hl), hl
    ld a, b
    ld (__dos_reg_b), a
    ld a, c
    ld (__dos_reg_c), a
    or a
    jp z, __dos_wboot_gate      ; funcion 0: fin del programa
    ld a, SYS_BANK0             ; mapa del LX-DOS, sin tocar la pila
    out (0xEC), a
    ld a, SYS_BANK1
    out (0xED), a
    ld a, SYS_BANK2
    out (0xEE), a
    ld sp, (exec_sp)            ; pila del LX-DOS, debajo de su llamada a __dos_exec
    ei
    push ix                     ; los del programa (el C del LX-DOS usa IX)
    push iy
    ld hl, (__dos_bdos_vec)
    call jp_hl                  ; -> HL
    pop iy
    pop ix
gate_back:
    di
    ex de, hl                   ; resultado a DE mientras cambia el mapa
    ld a, TPA_BANK0
    out (0xEC), a
    ld a, TPA_BANK1
    out (0xED), a
    ld a, TPA_BANK2
    out (0xEE), a
    ld sp, (prog_sp)
    ld a, (__dos_xret)
    or a
    jr nz, gate_xret
    ex de, hl
    ld a, l
    ld b, h
    ld de, (__dos_reg_de)       ; DE se conserva (algunos programas lo esperan)
    ei
    ret
; Vuelta con todos los registros (funciones de MSX-DOS que devuelven A, BC,
; DE y HL a la vez): los deja el LX-DOS en __dos_ret_* y pone __dos_xret
gate_xret:
    xor a
    ld (__dos_xret), a
    ld bc, (__dos_ret_bc)
    ld de, (__dos_ret_de)
    ld hl, (__dos_ret_hl)
    ld a, (__dos_ret_a)
    ei
    ret

; ---- tabla del BIOS de CP/M: A = funcion, C = caracter
__dos_bios_gate:
    di
    ld (prog_sp), sp
    ld (__dos_reg_a), a
    ld a, c
    ld (__dos_reg_c), a
    ld a, (__dos_reg_a)
    cp 1
    jp z, __dos_wboot_gate      ; WBOOT
    ld a, SYS_BANK0
    out (0xEC), a
    ld a, SYS_BANK1
    out (0xED), a
    ld a, SYS_BANK2
    out (0xEE), a
    ld sp, (exec_sp)
    ei
    push ix
    push iy
    ld hl, (__dos_bios_vec)
    call jp_hl
    pop iy
    pop ix
    jr gate_back

; ---- IM 1 con el programa en marcha
__dos_isr_gate:
    ld (isr_sp), sp
    ld sp, isr_stack_top
    push af
    in a, (0xEC)                ; mapa de ahora (el del programa o el del LX-DOS)
    push af
    in a, (0xED)
    push af
    in a, (0xEE)
    push af
    call map_sys
    call __int_lx_dispatch      ; las rutinas del LX-DOS y de la ROM se ven

    ld a, (_ctrl_c_pressed)
    or a
    jp nz, dos_ctrl_c_abort

    pop af
    out (0xEE), a
    pop af
    out (0xED), a
    pop af
    out (0xEC), a
    ld a, (sched_need_resched)
    or a
    jr nz, @gate_preempt
    pop af
    ld sp, (isr_sp)
    ei
    ret
@gate_preempt:
    pop af
    ld sp, (isr_sp)
    ei
    jp sched_isr_preempt

jp_hl:
    jp (hl)

SECTION DRV_DATA

__dos_bdos_vec: dw 0
__dos_bios_vec: dw 0
__dos_reg_c:    db 0
__dos_reg_a:    db 0
__dos_reg_de:   dw 0
__dos_reg_hl_b:                 ; (el mismo, byte a byte, para el C)
__dos_reg_hl:   dw 0            ; HL y B del programa (funciones de bloque y absolutas)
__dos_reg_b:    db 0
__dos_xret:     db 0
__dos_ret_a:    db 0
__dos_ret_bc:   dw 0
__dos_ret_de:   dw 0
__dos_ret_hl:   dw 0
exec_sp:        dw 0
prog_sp:        dw 0
isr_sp:         dw 0
isr_stack:      ds 256
isr_stack_top:

if ($ & 1)
    db 0
endif