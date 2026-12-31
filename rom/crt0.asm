EXTERN _main
EXTERN __int_isr      ; despachador del driver de interrupciones (drivers/int)
EXTERN ovl_call       ; диспетчер оверлеев супервизора (RST 28h)
EXTERN __env_user_call ; вызов пользовательского окружения (RST 30h)
EXTERN nmi_entry       ; автономный обработчик NMI (0066h)
SECTION code_crt_start
; aleste.asm
; z80asm синтаксис

; =============== ВЕКТОРА ===============
; RST 00h
    di
    jp start

; Заполняем до 0x0028 (RST 20h перехватывается аппаратно MMU v4b в User-режиме)
    defs 0x0028 - $

; RST 28h: вызов оверлея супервизора (5-байтовый хук VHOOK_OVL)
    jp ovl_call

; Заполняем до 0x0030
    defs 0x0030 - $

; RST 30h: вызов пользовательской функции из супервизора
    jp __env_user_call

; Заполняем до 0x0038
    defs 0x0038 - $

; IM1 прерывание (0x0038): al driver de interrupciones (sin driver, ei/reti)
    jp __int_isr

; Заполняем до 0x0066
    defs 0x0066 - $

; NMI (0x0066)
    jp nmi_entry

; Заполняем до 0x0100
    defs 0x100 - $

; =============== ОСНОВНОЙ КОД ===============
start:
    ; Инициализация Aleste
    di
    ld sp, 0xBFF0         ; pila arriba de la ventana 2 (memoria de la BIOS; el video
                          ; se dibuja con la DMA y no ocupa ninguna ventana)
    ld a, 0x00
    out (0xEC), a
    ld a, 0x01
    out (0xED), a
    ld a, 0x02
    out (0xEE), a
    ld a, 0x03
    out (0xEF), a


    ; Вызов C main()
    call _main

    ; Завершение
    ld a, 0x01
    di
    halt
