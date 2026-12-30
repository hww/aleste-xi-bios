; crt0_dos.asm - Arranque de LXDOS.SYS (Aleste LX)
; Shaeon (Carlos Palmero). La ROM lo carga en los bancos 20h-21h y salta a
; 0000h con los bancos 20h-22h en las ventanas 0-2 y las interrupciones
; cerradas. La pila va arriba de la ventana 2; la 3 son los drivers residentes.


EXTERN _main
EXTERN __int_isr, __env_user_call

include "../../inc/hardware/memmap.inc"
INCLUDE "abi_id.inc"

SECTION code_crt_start
    di
    ld sp, MM_STACK_TOP
    jp start
    defm "LXDS"                 ; 0007h: cabecera que comprueba la ROM
    defw ABI_ID                 ; 000Bh: huella de la ABI de la ROM (build.sh)

; -- Заполняем до 0x0030    
    defs 0x0030 - $
    jp __env_user_call

; -- Заполняем до 0x0038    
    defs 0x0038 - $
    jp __int_isr                ; IM 1: el despachador de interrupciones de la ROM

; -- Заполняем до 0x0066    
    defs 0x0066 - $
dos_nmi:
    di
    halt
; -- 
start:
    ld a, MM_SYS_SEG
    out (0xEC), a
    inc a
    out (0xED), a
    inc a
    out (0xEE), a
    ; el BSS no va en el fichero (Makefile): a cero
    EXTERN __bss_compiler_head
    EXTERN __BSS_END_tail
    ld hl, __bss_compiler_head
    ld de, __bss_compiler_head + 1
    ld bc, __BSS_END_tail - __bss_compiler_head - 1
    ld (hl), 0
    ldir
    call _main
    halt
