; =============================================================================
; GPU.ASM - LX GPU Packet-Transport Driver (Singleton, Resident + OVL_GPU_P1)
; =============================================================================

module gpu_driver

include "../../inc/hardware/ports_aleste.inc"
include "../../inc/hardware/memmap.inc"
include "../../inc/bios/errors.inc"

EXTERN __int_set_handler, __int_enable, __int_disable
EXTERN __dma_phys, __mmu_seg_to_phys
EXTERN ovl_call, OVL_ID_GPU

; ---- Флаги DriverInfo ----
defc API_HAS_IRQ_BIT    = 1 << 0
defc API_STATIC_BIT     = 1 << 1
defc API_USES_DMA_BIT   = 1 << 2

; ---- Недостающие коды ошибок (Spec v1.2 / GPU Spec v0.1) ----
defc ERR_WRONG_STATE    = 0x08
defc ERR_CONFIG         = 0x0A

; ---- Системные и специфичные команды command() ----
defc CMD_RESET          = 0x00
defc CMD_STATUS         = 0x01
defc CMD_GET_CAPABILITIES = 0x04
defc GPU_CMD_LOAD_FW    = 0x20
defc GPU_CMD_SET_HOOK   = 0x21
defc GPU_CMD_SET_LIMIT  = 0x22
defc GPU_CMD_GET_STATS  = 0x23

; ---- Аппаратные константы LX-GPU (MMIO Page 3, PIC Line 5) ----
defc MMIO_PAGE_GPU      = 0x03
defc GPU_REG_A0         = 0x00
defc GPU_REG_A1         = 0x01
defc GPU_REG_A2         = 0x02
defc GPU_REG_CMD        = 0x03
defc GPU_REG_STATUS     = 0x04
defc GPU_REG_IRQ_ACK    = 0x05

defc GPU_CMD_STOP       = 0x00
defc GPU_CMD_START      = 0x01
defc GPU_RES_MASK       = 0x7F
defc IRQ_LINE_GPU       = 5

; ---- Состояния и флаги статуса ----
defc GPU_STATE_ABSENT   = 0
defc GPU_STATE_PRESENT  = 1
defc GPU_STATE_READY    = 2

defc GPU_ST_BUSY        = 0x01
defc GPU_ST_DONE        = 0x02
defc GPU_ST_ERROR       = 0x04

; =============================================================================
; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE)
; =============================================================================
SECTION DRV_VTABLE
ALIGN 32

PUBLIC __gpu_vtable
PUBLIC __gpu_detect, __gpu_init, __gpu_deinit, __gpu_get_info, __gpu_command
PUBLIC __gpu_start, __gpu_poll, __gpu_call, __gpu_load, __gpu_wait, __gpu_status

__gpu_vtable:
__gpu_detect:       jp gpu_stub_detect      ; +0  mandatory
__gpu_init:         jp gpu_stub_init        ; +3  mandatory
__gpu_deinit:       jp gpu_stub_deinit      ; +6  mandatory
__gpu_get_info:     jp gpu_stub_get_info    ; +9  mandatory
__gpu_command:      jp gpu_stub_command     ; +12 mandatory
__gpu_start:        jp gpu_start_impl       ; +15 optional: E:HL = packet
__gpu_poll:         jp gpu_poll_impl        ; +18 optional: -> CF=0, B=status или ERR_BUSY
__gpu_call:         jp gpu_call_impl        ; +21 optional: A=entry, HL=payload, C=words
__gpu_load:         jp gpu_stub_load        ; +24 optional: E:HL = image packet (blocking)
__gpu_wait:         jp gpu_wait_impl        ; +27 optional: DE = timeout ticks
__gpu_status:       jp gpu_status_impl      ; +30 optional: -> A=flags, B=last_status

; =============================================================================
; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA — только горячее состояние)
; =============================================================================
SECTION DRV_DATA

gpu_state:          db GPU_STATE_ABSENT
gpu_busy:           db 0
gpu_flags:          db 0
gpu_last_irq:       db 0        ; последний код из IRQ <code>
gpu_irq_count:      dw 0        ; сколько раз GPU дёргал IRQ
gpu_last_status:    db 0        ; итоговый код из HALT <code>
gpu_hook:           dw 0
gpu_wait_limit:     dw 200

; ---- Резидентные буферы пакета и активного дескриптора (в ОЗУ DRV_CODE) ----
ALIGN 2
gpu_pkt_buf:        ds 32

; ---- Дескриптор прошивки (структура GpuFwDesc, 18 байт) ----
; Метки: fw_<field> — суффикс = имя поля из p3d_abi.h
gpu_fw_desc:
fw_sig:             dw 0
fw_abi:             dw 0
fw_load_limit:      dw 0
fw_vec_base:        dw 0
fw_args_addr:       dw 0
fw_args_max:        dw 0
fw_image_off:       dw 0
fw_vec_count:       db 0
fw_user_first:      db 0
fw_image_bank:      db 0
fw_reserved:        db 0

; ---- Статистика ----
; Метки: stat_<field> — суффикс = имя поля
gpu_stats:
stat_started:       dw 0
stat_failed:        dw 0
stat_last:          db 0
stat_pad:           db 0
stat_longest:       dw 0

if ($ & 1)
    db 0
endif

; =============================================================================
; РЕЗИДЕНТНЫЙ КОД + РАБОЧИЙ БУФЕР (DRV_CODE)
; =============================================================================
SECTION DRV_CODE

gpu_stub_detect:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_detect_ovl

gpu_stub_init:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_init_ovl

gpu_stub_deinit:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_deinit_ovl

gpu_stub_get_info:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_get_info_ovl

gpu_stub_command:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_command_ovl

gpu_stub_load:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_load_ovl

gpu_stub_wait:
    call ovl_call
    db OVL_ID_GPU, 0
    dw gpu_wait_ovl

; ---- gpu_status(): -> A = flags (BUSY|DONE|ERROR), B = last_status
gpu_status_impl:
    ld a, (gpu_flags)
    ld c, a
    ld a, (gpu_busy)
    or a
    jr z, @not_busy
    set 0, c
@not_busy:
    ld a, (gpu_last_status)
    ld b, a
    ld a, c
    or a
    ret

; ---- gpu_poll(): -> CF=0, B=status (если завершено) или CF=1, A=ERR_BUSY
gpu_poll_impl:
    ld a, (gpu_busy)
    or a
    jr nz, @still_busy
    ld a, (gpu_last_status)
    ld b, a
    xor a
    ret
@still_busy:
    ld a, ERR_BUSY
    scf
    ret
    
; ---- gpu_wait(DE = timeout ticks): -> CF=0, A=0, B=last_status | CF=1, A=ERR_TIMEOUT
gpu_wait_impl:
    ld a, d
    or e
    jr nz, @has_to
    ld de, (gpu_wait_limit)
@has_to:
    ld bc, 2000
@spin:
    ld a, (gpu_busy)
    or a
    jr z, @done
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a
    in a, (GPU_REG_STATUS)
    bit 7, a
    jr z, @still_run
    and GPU_RES_MASK
    ld (gpu_last_status), a
    xor a
    ld (gpu_busy), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    jr @done
@still_run:
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    dec bc
    ld a, b
    or c
    jr nz, @spin
    dec de
    ld a, d
    or e
    jr nz, @has_to
    in a, (MMU_PORT_MMIO_PAGE)
    ld c, a
    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a
    ld a, GPU_CMD_STOP
    out (GPU_REG_CMD), a
    in a, (GPU_REG_IRQ_ACK)
    ld a, c
    out (MMU_PORT_MMIO_PAGE), a
    xor a
    ld (gpu_busy), a
    ld a, ERR_TIMEOUT
    scf
    ret
@done:
    ld a, (gpu_last_status)
    ld b, a
    xor a
    ret

; ---- gpu_start(E:HL = physical packet address)
gpu_start_impl:
    ld a, (gpu_state)
    cp GPU_STATE_PRESENT
    jr c, @wrong_state
    bit 0, l
    jr nz, @bad_param
    ld a, i
    jp pe, @iff_ok
    ld a, i
@iff_ok:
    push af                     ; P/V = прежний IFF2
    di
    ld a, (gpu_busy)
    or a
    jr nz, @busy_restore
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a
    ld a, l
    out (GPU_REG_A0), a
    ld a, h
    out (GPU_REG_A1), a
    ld a, e
    out (GPU_REG_A2), a
    ld a, 1
    ld (gpu_busy), a
    xor a
    ld (gpu_flags), a
    ld hl, (stat_started)
    inc hl
    ld (stat_started), hl
    ld a, GPU_CMD_START
    out (GPU_REG_CMD), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    pop af
    jp po, @ret_ok
    ei
@ret_ok:
    xor a
    ret
@busy_restore:
    pop af
    jp po, @ret_busy
    ei
@ret_busy:
    ld a, ERR_BUSY
    scf
    ret
@bad_param:
    ld a, ERR_INVALID_PARAM
    scf
    ret
@wrong_state:
    ld a, ERR_WRONG_STATE
    scf
    ret

; ---- gpu_call(A = entry_idx, HL = payload ptr, C = payload words)
gpu_call_impl:
    ld b, a                     ; B = entry_addr (прямой адрес в ROM, напр. 0x0022)
    ld a, (gpu_state)
    cp GPU_STATE_READY
    jr nz, @not_ready
    ld a, (gpu_busy)
    or a
    jr nz, @call_busy
    bit 0, c                    ; проверка чётности числа 16-бит слов
    jr nz, @bp_odd
    ld a, (fw_args_max)
    cp c
    jr c, @bp_max
    push hl
    ld l, c
    ld h, 0
    ld (gpu_pkt_buf + 0), hl    ; load_words
    ld hl, (fw_args_addr)
    ld (gpu_pkt_buf + 2), hl    ; load_addr (0x0FE0)
    ld l, b
    ld h, 0
    ld (gpu_pkt_buf + 4), hl    ; entry_addr = B (напрямую, без сложения!)
    pop hl
    ld a, c
    or a
    jr z, @no_copy
    add a, a
    ld c, a
    ld b, 0
    ld de, gpu_pkt_buf + 6
    ldir
@no_copy:
    ld hl, gpu_pkt_buf
    call __dma_phys
    jp gpu_start_impl
@not_ready:
    ld a, ERR_WRONG_STATE
    scf
    ret
@call_busy:
    ld a, ERR_BUSY
    scf
    ret
; ---- временная диагностика
@bp_entry:
    ld a, 0x71
    scf
    ret
@bp_odd:
    ld a, 0x72
    scf
    ret
@bp_max:
    ld a, 0x73
    scf
    ret


; ---- Top-half обработчик прерывания PIC линии 5
gpu_isr:
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    push hl                     ; <-- сохраняем HL прерванного кода

    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a

    in a, (GPU_REG_IRQ_ACK)
    ld (gpu_last_irq), a

    ld hl, (gpu_irq_count)
    inc hl
    ld (gpu_irq_count), hl

    in a, (GPU_REG_STATUS)
    bit 7, a
    jr z, @done_isr
    and GPU_RES_MASK
    ld (gpu_last_status), a
    xor a
    ld (gpu_busy), a

@done_isr:
    pop hl                      ; <-- восстанавливаем HL перед выходом
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    ret



; =============================================================================
; КОД И ВСТРОЕННАЯ ПРОШИВКА В ОВЕРЛЕЕ (OVL_GPU_P1, окно 1 — 0x4000..0x7FFF)
; =============================================================================
SECTION OVL_GPU_P1

gpu_info:
    dw gpu_name
    db 1, 0
    dw API_STATIC_BIT | API_HAS_IRQ_BIT | API_USES_DMA_BIT
    db IRQ_LINE_GPU, 0
gpu_name:
    db "LX GPU Packet Driver", 0

    ALIGN 2
__gpu_default_fw:
__gpu_default_fw_signature:  dw 0x5033                   ; signature 'P3'
__gpu_default_fw_version:    dw 0x0100                   ; abi_version 1.0
__gpu_default_fw_load_limit: dw 0x0FE0                   ; load_limit
__gpu_default_fw_vec_base:   dw 0x0020                   ; vec_base
__gpu_default_fw_args_addr:  dw 0x0FE0                   ; args_addr
__gpu_default_fw_args_max:   dw 12                       ; args_max (12 слов = 24 байта)
__gpu_default_fw_image_off:  dw __gpu_default_fw_blob    ; image_off
__gpu_default_fw_vec_count:  db 32                       ; vec_count
__gpu_default_fw_user_first: db 2                        ; user_first
__gpu_default_fw_image_bank: db 0                        ; image_bank (0 = образ в оверлее)
__gpu_default_fw_reserved:   db 0

    ALIGN 2

    ;; It is package with size, dst and run address
    ;; and the label is: __gpu_default_fw_blob: 
    include "../../build/p3de_fw.inc"

gpu_get_info_ovl:
    ld hl, gpu_info
    xor a
    ret

gpu_detect_ovl:
    in a, (MMU_PORT_MMIO_PAGE)
    ld c, a
    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a
    in a, (GPU_REG_STATUS)
    ld b, a
    ld a, c
    out (MMU_PORT_MMIO_PAGE), a
    ld a, b
    cp 0xFF
    jr z, @absent
    ld a, (gpu_state)
    or a
    jr nz, @ok
    ld a, GPU_STATE_PRESENT
    ld (gpu_state), a
@ok:
    ld a, 1
    or a
    ret
@absent:
    xor a
    ret

gpu_init_ovl:
    ld a, (gpu_state)
    cp GPU_STATE_READY
    jr z, @already_ready
    call gpu_detect_ovl
    or a
    jr z, @no_dev
    ld a, IRQ_LINE_GPU
    ld hl, gpu_isr
    call __int_set_handler
    ld a, IRQ_LINE_GPU
    call __int_enable
    ld hl, __gpu_default_fw
    jp gpu_load_fw_desc
@already_ready:
    xor a
    ret
@no_dev:
    ld a, ERR_NO_DEVICE
    scf
    ret

; -----------------------------------------------------------------------------
; gpu_load_fw_desc
;   HL = адрес дескриптора прошивки (__gpu_default_fw)
;   Пакет прошивки (__gpu_default_fw_blob) уже собран ассемблером:
;   {total_words, rom_addr, entry, data...}.
;   Поскольку мы уже внутри оверлея (окно 1, 0x4000..0x7FFF), __dma_phys
;   сам переводит адрес HL в точный 24-битный физический адрес E:HL
;   с учётом реального сегмента оверлея (ovl_seg_table[OVL_ID_GPU]).
; -----------------------------------------------------------------------------
gpu_load_fw_desc:
    ld a, (gpu_busy)
    or a
    jr nz, @fw_busy

    ; --- проверить сигнатуру дескриптора ---
    ld e, (hl)
    inc hl
    ld d, (hl)
    inc hl
    ld a, e
    cp 0x33
    jr nz, @bad_cfg
    ld a, d
    cp 0x50
    jr nz, @bad_cfg
    inc hl
    ld a, (hl)
    cp 1
    jr nz, @bad_cfg

    ; --- скопировать дескриптор в gpu_fw_desc (для gpu_call_impl) ---
    dec hl
    dec hl
    dec hl
    push hl
    ld de, gpu_fw_desc
    ld bc, 18
    ldir
    pop hl

    ; --- взять image_off (fw_desc + 12) ---
    ld de, 12
    add hl, de
    ld e, (hl)
    inc hl
    ld d, (hl)              ; DE = image_off (адрес Z80 в окне 1: 0x4000..0x7FFF)

    ; --- перевести (порт MMU_PORT_BANK_1 + DE) в 0xEC:xxxx ---
    in a, (MMU_PORT_BANK_1) ; младшие 2 бита = номер 16К-банка в 0xEC0000
    rrca
    rrca
    and 0xC0                ; [15:14] внутри 64К-страницы 0xEC
    ld b, a
    ld a, d
    and 0x3F                ; [13:0] смещения в окне 1
    or b
    ld h, a
    ld l, e                 ; HL = младшие 16 бит физического адреса
    ld e, ((MM_OVL_SEG >> 2) | 0xC0)    ; физическая 64К-страница оверлеев (0xEC)


    ; --- запустить прошивку ---
    call gpu_start_impl
    ret c

    ; --- дождаться завершения ---
    ld de, 0
    call gpu_wait_ovl
    ret c
    ld a, GPU_STATE_READY
    ld (gpu_state), a
    xor a
    ret

@fw_busy:
    ld a, ERR_BUSY
    scf
    ret
@bad_cfg:
    ld a, ERR_CONFIG
    scf
    ret


; -----------------------------------------------------------------------------
; gpu_load_ovl — используется вектором __gpu_load (gpu_stub_load)
;   E:HL = физ. адрес пакета (передаётся вызывающим)
; -----------------------------------------------------------------------------
gpu_load_ovl:
    call gpu_start_impl
    ret c
    ld de, 0
    jp gpu_wait_ovl

; -----------------------------------------------------------------------------
; gpu_wait_ovl — ожидание завершения (bit 7 в GPU_REG_STATUS)
;   DE != 0 — таймаут в тиках, DE == 0 — gpu_wait_limit
; -----------------------------------------------------------------------------
gpu_wait_ovl:
    ld a, d
    or e
    jr nz, @has_to
    ld de, (gpu_wait_limit)
@has_to:
    ld bc, 2000
@spin:
    ld a, (gpu_busy)
    or a
    jr z, @done
    in a, (MMU_PORT_MMIO_PAGE)
    push af
    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a
    in a, (GPU_REG_STATUS)
    bit 7, a
    jr z, @still_run
    and GPU_RES_MASK
    ld (gpu_last_status), a
    xor a
    ld (gpu_busy), a
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    jr @done
@still_run:
    pop af
    out (MMU_PORT_MMIO_PAGE), a
    dec bc
    ld a, b
    or c
    jr nz, @spin
    dec de
    ld a, d
    or e
    jr nz, @has_to
    call gpu_hw_reset
    ld a, ERR_TIMEOUT
    scf
    ret
@done:
    ld a, (gpu_last_status)
    ld b, a
    xor a
    ret

; -----------------------------------------------------------------------------
; gpu_hw_reset — STOP + IRQ ACK
; -----------------------------------------------------------------------------
gpu_hw_reset:
    in a, (MMU_PORT_MMIO_PAGE)
    ld c, a
    ld a, MMIO_PAGE_GPU
    out (MMU_PORT_MMIO_PAGE), a
    ld a, GPU_CMD_STOP
    out (GPU_REG_CMD), a
    in a, (GPU_REG_IRQ_ACK)
    ld a, c
    out (MMU_PORT_MMIO_PAGE), a
    xor a
    ld (gpu_busy), a
    ret

; -----------------------------------------------------------------------------
; gpu_deinit_ovl
; -----------------------------------------------------------------------------
gpu_deinit_ovl:
    ld a, IRQ_LINE_GPU
    call __int_disable
    ld a, IRQ_LINE_GPU
    ld hl, 0
    call __int_set_handler
    ld hl, 0
    ld (gpu_hook), hl
    call gpu_hw_reset
    ld a, GPU_STATE_PRESENT
    ld (gpu_state), a
    xor a
    ret

; -----------------------------------------------------------------------------
; gpu_command_ovl
; -----------------------------------------------------------------------------
gpu_command_ovl:
    cp CMD_RESET
    jr z, @cmd_reset
    cp CMD_STATUS
    jr z, @cmd_status
    cp CMD_GET_CAPABILITIES
    jr z, @cmd_caps
    cp GPU_CMD_LOAD_FW
    jr z, @cmd_load_fw
    cp GPU_CMD_SET_HOOK
    jr z, @cmd_set_hook
    cp GPU_CMD_SET_LIMIT
    jr z, @cmd_set_limit
    cp GPU_CMD_GET_STATS
    jr z, @cmd_get_stats
    ld a, ERR_NOT_SUPPORTED
    scf
    ret
@cmd_reset:
    call gpu_hw_reset
    xor a
    ret
@cmd_status:
    jp gpu_status_impl
@cmd_caps:
    ex de, hl
    ld hl, gpu_fw_desc
    ld bc, 18
    ldir
    xor a
    ret
@cmd_load_fw:
    jp gpu_load_fw_desc
@cmd_set_hook:
    ld a, i
    push af
    di
    ld (gpu_hook), hl
    pop af
    jp po, @hook_no_ei
    ei
@hook_no_ei:
    xor a
    ret

@cmd_set_limit:
    ld (gpu_wait_limit), de
    xor a
    ret
@cmd_get_stats:
    ex de, hl
    ld hl, gpu_stats
    ld bc, 8
    ldir
    xor a
    ret