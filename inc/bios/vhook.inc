; ==============================================================================
; VHOOK.INC - 5-байтовые хуки DRV_VTABLE и пользовательский трамплин (MMU v4b)
; ==============================================================================

DRV_VTABLE_ENTRY_SIZE equ 5

; Макрос 1: прямой вызов резидентного метода в супервизоре (5 байт)
MACRO VHOOK_DIRECT target_addr
    jp target_addr      ; 3 байта
    nop                 ; 1 байт
    nop                 ; 1 байт
ENDM

; Макрос 2: вызов оверлейного метода в супервизоре через RST 28h (опкод 0xEF, 5 байт)
MACRO VHOOK_OVL ovl_id, flags, target_addr
    defb 0xEF           ; RST 28h (0x0028 -> jp ovl_call)
    defb ovl_id         ; 1 байт (ID оверлея — раздельная директива для EXTERN релокации!)
    defb flags          ; 1 байт (флаги копирования аргументов)
    defw target_addr    ; 2 байта (адрес в оверлее)
ENDM

; Макрос 3: слот пользовательского трамплина в 1 КБ верхней памяти (5 байт)
MACRO VHOOK_USER
    defb 0xE7           ; RST 20h (MMU_PORT_RST_SRC = slot_addr + 1)
    ret                 ; 1 байт (0xC9) — возврат в User-код
    nop                 ; 1 байт
    nop                 ; 1 байт
    nop                 ; 1 байт
ENDM

; Макрос 4: вызов другого драйвера с локальным буфером (устанавливает ORIGIN_SUPERVISOR)
MACRO DRV_CALL_LOCAL slot_addr
    call drv_call_local
    defw slot_addr
ENDM
