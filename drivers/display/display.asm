; =============================================================================
; DISPLAY.ASM - LX Display Controller Driver (Singleton, Resident + OVL_GPU_P1)
; Specification: LX BIOS GPU and Display Controller Drivers Specification v0.1
; =============================================================================

module display_driver

include "inc/hardware/ports_aleste.inc"
include "inc/hardware/memmap.inc"
include "inc/bios/errors.inc"

EXTERN __crtc_set_mode
EXTERN __int_set_handler, __int_enable, __int_disable
EXTERN __dma_start, __dma_wait
EXTERN ovl_call, OVL_ID_GPU

; ---- Флаги и команды ----
defc API_HAS_IRQ_BIT        = 1 << 0
defc API_STATIC_BIT         = 1 << 1
defc ERR_WRONG_STATE        = 0x08

defc CMD_RESET              = 0x00
defc CMD_STATUS             = 0x01
defc CMD_GET_CAPABILITIES   = 0x04
defc CMD_SET_CONFIG         = 0x08
defc CMD_GET_CONFIG         = 0x09

defc DISP_CMD_BLANK         = 0x20
defc DISP_CMD_UNBLANK       = 0x21
defc DISP_CMD_SET_HOOK      = 0x22

; ---- Аппаратные константы ----
defc IRQ_LINE_VBLANK        = 2
defc CRTC_MODE_64K8B        = 10        ; 320x200x256 линейный (как в vbuf_64k8b)
defc VRAM_PAGE_0            = MM_GFX8_PAGE0 ; 0xFA
defc VRAM_PAGE_1            = MM_GFX8_PAGE1 ; 0xFB

; ---- Состояния и флаги статуса ----
defc DISP_STATE_ABSENT      = 0
defc DISP_STATE_PRESENT     = 1
defc DISP_STATE_READY       = 2

defc DISP_ST_FLIP_PENDING   = 0x01

; =============================================================================
; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 11 записей = 33 байта)
; =============================================================================
SECTION DRV_VTABLE
ALIGN 32

PUBLIC __display_vtable
PUBLIC __display_detect, __display_init, __display_deinit, __display_get_info, __display_command
PUBLIC __display_flip, __display_get_back, __display_wait_vblank
PUBLIC __display_pal_set, __display_pal_load, __display_status

__display_vtable:
__display_detect:       jp disp_stub_detect         ; +0  mandatory
__display_init:         jp disp_stub_init           ; +3  mandatory
__display_deinit:       jp disp_stub_deinit         ; +6  mandatory
__display_get_info:     jp disp_stub_get_info       ; +9  mandatory
__display_command:      jp disp_stub_command        ; +12 mandatory
__display_flip:         jp disp_flip_impl           ; +15 optional: запрос page flip на VBlank
__display_get_back:     jp disp_get_back_impl       ; +18 optional: -> E=first_bank, B=banks
__display_wait_vblank:  jp disp_stub_wait_vblank    ; +21 optional: DE=timeout ticks
__display_pal_set:      jp disp_pal_set_impl        ; +24 optional: A=index, HL=12-bit RGB
__display_pal_load:     jp disp_stub_pal_load       ; +27 optional: A=first, C=count, HL=ptr
__display_status:       jp disp_status_impl         ; +30 optional: -> A=flags, DE=frame_cnt

; =============================================================================
; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA — только 5 байт горячего состояния ISR!)
; =============================================================================
SECTION DRV_DATA

disp_front:         db VRAM_PAGE_0
disp_back:          db VRAM_PAGE_1
disp_flip_pend:     db 0
disp_frame_cnt:     dw 0

if ($ & 1)
    db 0
endif

; =============================================================================
; РЕЗИДЕНТНЫЙ КОД + КОНФИГУРАЦИЯ (DRV_CODE)
; =============================================================================
SECTION DRV_CODE

disp_stub_detect:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_detect_ovl

disp_stub_init:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_init_ovl

disp_stub_deinit:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_deinit_ovl

disp_stub_get_info:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_get_info_ovl

disp_stub_command:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_command_ovl

disp_stub_wait_vblank:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_wait_vblank_ovl

disp_stub_pal_load:
    call ovl_call
    db OVL_ID_GPU, 0
    dw disp_pal_load_ovl

; ---- display_flip(): планирует обмен буферов на следующем VBlank ----
disp_flip_impl:
    ld a, (disp_state)
    cp DISP_STATE_READY
    jr nz, @not_ready
    di
    ld a, (disp_flip_pend)
    or a
    jr nz, @busy_ei
    ld a, 1
    ld (disp_flip_pend), a
    ei
    xor a
    ret
@busy_ei:
    ei
    ld a, ERR_BUSY
    scf
    ret
@not_ready:
    ld a, ERR_WRONG_STATE
    scf
    ret

; ---- display_get_back(): -> E = физ. 64К-страница заднего буфера (MM_GFX8_PAGE0/1), B = 4
; display.asm: get_back не отдаёт буфер, пока flip не выполнен
disp_get_back_impl:
    ld a, (disp_flip_pend)
    or a
    jr nz, @busy
    ld a, (disp_back)
    ld e, a
    ld b, 4
    xor a
    ret
@busy:
    ld a, ERR_BUSY
    scf
    ret

; ---- display_status(): -> A = flags (DISP_ST_FLIP_PENDING), DE = frame_cnt
disp_status_impl:
    di
    ld de, (disp_frame_cnt)
    ld a, (disp_flip_pend)
    ei
    or a                        ; CF = 0
    ret

; ---- display_pal_set(A = index, HL = 12-bit RGB value)
; A  = индекс палитры (0..N)
; HL = цвет в формате 12-bit RGB
disp_pal_set_impl:
    push af
    push bc
    push hl

    ld c, a                     ; c = индекс
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_PALETTE
    out (MMU_PORT_MMIO_PAGE), a

    ; --- формат палитры: 12-bit (константа из ports_aleste.inc) ---
    ld a, PALETTE_CTRL_MODE_12BIT
    out (PALETTE_REG_CTRL), a

    ; --- индекс ---
    ld a, c
    out (PALETTE_REG_INDEX), a

    ; --- цвет: LO затем HI ---
    ld a, l
    out (PALETTE_REG_DATA_LO), a
    ld a, h
    and 0x0F                    ; 12-bit: старшие 4 бита
    out (PALETTE_REG_DATA_HI), a

    pop af
    out (MMU_PORT_MMIO_PAGE), a

    pop hl
    pop bc
    pop af
    xor a
    ret


; ---- Top-half обработчик прерывания PIC линии 2 (VBlank) ----
disp_vblank_isr:
    ld hl, (disp_frame_cnt)
    inc hl
    ld (disp_frame_cnt), hl
    ld a, (disp_flip_pend)
    or a
    jr z, @no_flip
    ; Обмениваем front и back страницы и записываем новый front в CRTC R19
    ld a, (disp_front)
    ld b, a
    ld a, (disp_back)
    ld (disp_front), a
    ld c, a
    ld a, b
    ld (disp_back), a
    xor a
    ld (disp_flip_pend), a
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_HIGH_ADDRESS
    out (CRTC_PORT_ADDR), a
    ld a, c
    out (CRTC_PORT_DATA), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
@no_flip:
    ld hl, (disp_hook)
    ld a, h
    or l
    ret z
    ld de, (disp_frame_cnt)
    jp (hl)

; Состояние и конфигурация драйвера (в ОЗУ DRV_CODE)
disp_state:         db DISP_STATE_ABSENT
disp_hook:          dw 0
disp_mode:
    dw 320, 200                 ; width, height
    db 8, 2                     ; bpp = 8, buffers = 2
    db 0, 0                     ; flags, reserved

; =============================================================================
; КОД ИНИЦИАЛИЗАЦИИ И УПРАВЛЕНИЯ В ОВЕРЛЕЕ (OVL_GPU_P1)
; =============================================================================
SECTION OVL_GPU_P1

disp_info:
    dw disp_name
    db 1, 0
    dw API_STATIC_BIT | API_HAS_IRQ_BIT
    db IRQ_LINE_VBLANK, 0
disp_name:
    db "LX Display Driver", 0

disp_get_info_ovl:
    ld hl, disp_info
    xor a
    ret

disp_detect_ovl:
    ld a, (disp_state)
    or a
    jr nz, @ok
    ld a, DISP_STATE_PRESENT
    ld (disp_state), a
@ok:
    ld a, 1
    or a
    ret

disp_init_ovl:
    ld a, (disp_state)
    cp DISP_STATE_READY
    jr z, @ready
    call disp_detect_ovl
    ld a, VRAM_PAGE_0
    ld (disp_front), a
    ld a, VRAM_PAGE_1
    ld (disp_back), a
    xor a
    ld (disp_flip_pend), a
    ld hl, 0
    ld (disp_frame_cnt), hl
    ; Переключаем CRTC в линейный режим 320x200x8bpp и ставим R19 = VRAM_PAGE_0
    ld a, CRTC_MODE_64K8B
    call __crtc_set_mode
    ld a, VRAM_PAGE_0
    call disp_set_r19
    ; Регистрируем VBlank ISR на линии 2 PIC и разрешаем прерывание
    ld a, IRQ_LINE_VBLANK
    ld hl, disp_vblank_isr
    call __int_set_handler
    ld a, IRQ_LINE_VBLANK
    call __int_enable
    ld a, DISP_STATE_READY
    ld (disp_state), a
@ready:
    xor a
    ret

disp_set_r19:
    ld c, a
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_HIGH_ADDRESS
    out (CRTC_PORT_ADDR), a
    ld a, c
    out (CRTC_PORT_DATA), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    ret

disp_deinit_ovl:
    ld a, IRQ_LINE_VBLANK
    call __int_disable
    ld a, IRQ_LINE_VBLANK
    ld hl, 0
    call __int_set_handler
    ld hl, 0
    ld (disp_hook), hl
    ld a, DISP_STATE_PRESENT
    ld (disp_state), a
    xor a
    ret

; ---- display_wait_vblank(DE = timeout ticks) ----
; display.asm: DE = число V-Blank (0 = 1); таймаут только как защита от мёртвого IRQ
disp_wait_vblank_ovl:
    ld a, d
    or e
    jr nz, @frames
    ld de, 1
@frames:
@next:
    ld a, (disp_frame_cnt)
    ld b, a
    ld hl, 0                    ; 65536 итераций, не менее 200 мс при 16 МГц
@spin:
    ld a, (disp_frame_cnt)
    cp b
    jr nz, @got
    dec hl
    ld a, h
    or l
    jr nz, @spin
    ld a, ERR_TIMEOUT
    scf
    ret
@got:
    dec de
    ld a, d
    or e
    jr nz, @next
    xor a
    ret

; A  = первый индекс палитры
; C  = количество записей
; HL = указатель на массив цветов (по 2 байта: LO, HI)
disp_pal_load_ovl:
    push af
    push bc
    push de
    push hl

    ld e, a                     ; e = текущий индекс
    ld b, c                     ; b = счётчик

    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_PALETTE
    out (MMU_PORT_MMIO_PAGE), a

    ld a, PALETTE_CTRL_MODE_12BIT
    out (PALETTE_REG_CTRL), a

@pal_loop:
    ld a, e
    out (PALETTE_REG_INDEX), a
    ld a, (hl)
    inc hl
    out (PALETTE_REG_DATA_LO), a
    ld a, (hl)
    inc hl
    and 0x0F
    out (PALETTE_REG_DATA_HI), a
    inc e
    djnz @pal_loop

    pop af
    out (MMU_PORT_MMIO_PAGE), a

    pop hl
    pop de
    pop bc
    pop af
    xor a
    ret

disp_command_ovl:
    cp CMD_RESET
    jr z, @cmd_reset
    cp CMD_STATUS
    jr z, @cmd_status
    cp CMD_GET_CAPABILITIES
    jr z, @cmd_caps
    cp CMD_SET_CONFIG
    jr z, @cmd_set_cfg
    cp CMD_GET_CONFIG
    jr z, @cmd_get_cfg
    cp DISP_CMD_BLANK
    jr z, @cmd_blank
    cp DISP_CMD_UNBLANK
    jr z, @cmd_unblank
    cp DISP_CMD_SET_HOOK
    jr z, @cmd_set_hook
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_reset:
    jp disp_init_ovl
@cmd_status:
    jp disp_status_impl
@cmd_caps:
@cmd_get_cfg:
    ex de, hl
    ld hl, disp_mode
    ld bc, 8
    ldir
    xor a
    ret
@cmd_set_cfg:
    ; Проверяем поддержку режима (в v1 поддерживается 320x200x8bpp, 2 буфера)
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld a, e
    cp 0x40                     ; 320 & 0xFF
    jr nz, @bad_mode
    ld a, d
    cp 0x01                     ; 320 >> 8
    jr nz, @bad_mode
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld a, e
    cp 200
    jr nz, @bad_mode
    ld a, d
    or a
    jr nz, @bad_mode
    ld a, (hl)
    cp 8
    jr nz, @bad_mode
    jp disp_init_ovl
@bad_mode:
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_blank:
    ld a, MMIO_PAGE_CRTC
    out (MMU_PORT_MMIO_PAGE), a
    ld a, CRTC_REG_VIDEO_CTRL
    out (CRTC_PORT_ADDR), a
    xor a
    out (CRTC_PORT_DATA), a
    ret
@cmd_unblank:
    ld a, CRTC_MODE_64K8B
    jp __crtc_set_mode
@cmd_set_hook:
    di
    ld (disp_hook), hl
    ei
    xor a
    ret