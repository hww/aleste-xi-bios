diff --git a/dos/main.c b/dos/main.c
index 43039ee..0acd9a7 100644
--- a/dos/main.c
+++ b/dos/main.c
@@ -15,6 +15,7 @@
 #include "drivers/kbd.h"
 #include "drivers/snd.h"
 #include "drivers/fdc.h"
+#include "drivers/display.h"
 #include "drivers/screen.h"
 #include "console.h"
 #include "fat.h"
@@ -312,6 +313,7 @@ void main(void) {
     //scr_palette(con_scr, 1, 0xFFF);
     //scr_activate(con_scr);
 
+    display_set_mode(DISPLAY_MODE_M16_640);
     con_init();
 
     con_puts("LX-DOS " LXDOS_VERSION " - Aleste LX");
diff --git a/drivers/display/display.asm b/drivers/display/display.asm
index dd516d9..4720270 100644
--- a/drivers/display/display.asm
+++ b/drivers/display/display.asm
@@ -1,6 +1,6 @@
 ; =============================================================================
 ; DISPLAY.ASM - LX Display Controller Driver (Singleton, Resident + OVL_GPU_P1)
-; Specification: LX BIOS GPU and Display Controller Drivers Specification v0.1
+; Specification: LX Display and Input Architecture (v0.1), Section 5
 ; =============================================================================
 
 module display_driver
@@ -11,7 +11,6 @@ include "inc/bios/errors.inc"
 
 EXTERN __crtc_set_mode
 EXTERN __int_set_handler, __int_enable, __int_disable
-EXTERN __dma_start, __dma_wait
 EXTERN ovl_call, OVL_ID_GPU
 
 ; ---- Флаги и команды ----
@@ -25,15 +24,24 @@ defc CMD_GET_CAPABILITIES   = 0x04
 defc CMD_SET_CONFIG         = 0x08
 defc CMD_GET_CONFIG         = 0x09
 
+PUBLIC DISP_CMD_BLANK, DISP_CMD_UNBLANK, DISP_CMD_SET_HOOK
+
 defc DISP_CMD_BLANK         = 0x20
 defc DISP_CMD_UNBLANK       = 0x21
 defc DISP_CMD_SET_HOOK      = 0x22
 
 ; ---- Аппаратные константы ----
 defc IRQ_LINE_VBLANK        = 2
-defc CRTC_MODE_64K8B        = 10        ; 320x200x256 линейный (как в vbuf_64k8b)
-defc VRAM_PAGE_0            = MM_GFX8_PAGE0 ; 0xFA
-defc VRAM_PAGE_1            = MM_GFX8_PAGE1 ; 0xFB
+defc DISPLAY_MODE_COUNT     = 9
+defc DISPLAY_MODE_M16_640   = 0
+defc DISPLAY_MODE_M64_320   = 8
+
+defc DISPLAY_FRONT          = 0
+defc DISPLAY_BACK           = 1
+
+defc SURF_CPU               = 0x01
+defc SURF_DMA               = 0x02
+defc SURF_GPU               = 0x04
 
 ; ---- Состояния и флаги статуса ----
 defc DISP_STATE_ABSENT      = 0
@@ -43,7 +51,7 @@ defc DISP_STATE_READY       = 2
 defc DISP_ST_FLIP_PENDING   = 0x01
 
 ; =============================================================================
-; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 11 записей = 33 байта)
+; РЕЗИДЕНТНАЯ ТАБЛИЦА ВЕКТОРОВ (DRV_VTABLE — 16 записей = 48 байт)
 ; =============================================================================
 SECTION DRV_VTABLE
 ALIGN 32
@@ -52,6 +60,8 @@ PUBLIC __display_vtable
 PUBLIC __display_detect, __display_init, __display_deinit, __display_get_info, __display_command
 PUBLIC __display_flip, __display_get_back, __display_wait_vblank
 PUBLIC __display_pal_set, __display_pal_load, __display_status
+PUBLIC __display_mode_count, __display_mode_info, __display_set_mode
+PUBLIC __display_get_mode, __display_surface
 
 __display_vtable:
 __display_detect:       jp disp_stub_detect         ; +0  mandatory
@@ -65,16 +75,23 @@ __display_wait_vblank:  jp disp_stub_wait_vblank    ; +21 optional: DE=timeout t
 __display_pal_set:      jp disp_pal_set_impl        ; +24 optional: A=index, HL=12-bit RGB
 __display_pal_load:     jp disp_stub_pal_load       ; +27 optional: A=first, C=count, HL=ptr
 __display_status:       jp disp_status_impl         ; +30 optional: -> A=flags, DE=frame_cnt
+__display_mode_count:   jp disp_mode_count_impl     ; +33 -> A=9
+__display_mode_info:    jp disp_stub_mode_info      ; +36 A=id, HL=out
+__display_set_mode:     jp disp_stub_set_mode       ; +39 A=id
+__display_get_mode:     jp disp_get_mode_impl       ; +42 -> A=cur_mode
+__display_surface:      jp disp_stub_surface        ; +45 A=which, HL=out
 
 ; =============================================================================
-; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA — только 5 байт горячего состояния ISR!)
+; РЕЗИДЕНТНЫЕ ДАННЫЕ (DRV_DATA)
 ; =============================================================================
 SECTION DRV_DATA
 
-disp_front:         db VRAM_PAGE_0
-disp_back:          db VRAM_PAGE_1
+disp_front:         db MM_TEXT_PAGE
+disp_back:          db MM_TEXT_PAGE
 disp_flip_pend:     db 0
 disp_frame_cnt:     dw 0
+disp_cur_mode:      db DISPLAY_MODE_M16_640
+disp_buffers:       db 1
 
 if ($ & 1)
     db 0
@@ -120,11 +137,38 @@ disp_stub_pal_load:
     db OVL_ID_GPU, 0
     dw disp_pal_load_ovl
 
-; ---- display_flip(): планирует обмен буферов на следующем VBlank ----
+disp_stub_mode_info:
+    call ovl_call
+    db OVL_ID_GPU, 0
+    dw disp_mode_info_ovl
+
+disp_stub_set_mode:
+    call ovl_call
+    db OVL_ID_GPU, 0
+    dw disp_set_mode_ovl
+
+disp_stub_surface:
+    call ovl_call
+    db OVL_ID_GPU, 0
+    dw disp_surface_ovl
+
+disp_mode_count_impl:
+    ld a, DISPLAY_MODE_COUNT
+    or a
+    ret
+
+disp_get_mode_impl:
+    ld a, (disp_cur_mode)
+    or a
+    ret
+
 disp_flip_impl:
     ld a, (disp_state)
     cp DISP_STATE_READY
     jr nz, @not_ready
+    ld a, (disp_buffers)
+    cp 2
+    jr c, @no_flip_needed
     di
     ld a, (disp_flip_pend)
     or a
@@ -132,6 +176,7 @@ disp_flip_impl:
     ld a, 1
     ld (disp_flip_pend), a
     ei
+@no_flip_needed:
     xor a
     ret
 @busy_ei:
@@ -144,8 +189,6 @@ disp_flip_impl:
     scf
     ret
 
-; ---- display_get_back(): -> E = физ. 64К-страница заднего буфера (MM_GFX8_PAGE0/1), B = 4
-; display.asm: get_back не отдаёт буфер, пока flip не выполнен
 disp_get_back_impl:
     ld a, (disp_flip_pend)
     or a
@@ -160,55 +203,40 @@ disp_get_back_impl:
     scf
     ret
 
-; ---- display_status(): -> A = flags (DISP_ST_FLIP_PENDING), DE = frame_cnt
 disp_status_impl:
     di
     ld de, (disp_frame_cnt)
     ld a, (disp_flip_pend)
     ei
-    or a                        ; CF = 0
+    or a
     ret
 
-; ---- display_pal_set(A = index, HL = 12-bit RGB value)
-; A  = индекс палитры (0..N)
-; HL = цвет в формате 12-bit RGB
 disp_pal_set_impl:
     push af
     push bc
     push hl
-
-    ld c, a                     ; c = индекс
+    ld c, a
     in a, (MMU_PORT_MMIO_PAGE)
     push af
     ld a, MMIO_PAGE_PALETTE
     out (MMU_PORT_MMIO_PAGE), a
-
-    ; --- формат палитры: 12-bit (константа из ports_aleste.inc) ---
     ld a, PALETTE_CTRL_MODE_12BIT
     out (PALETTE_REG_CTRL), a
-
-    ; --- индекс ---
     ld a, c
     out (PALETTE_REG_INDEX), a
-
-    ; --- цвет: LO затем HI ---
     ld a, l
     out (PALETTE_REG_DATA_LO), a
     ld a, h
-    and 0x0F                    ; 12-bit: старшие 4 бита
+    and 0x0F
     out (PALETTE_REG_DATA_HI), a
-
     pop af
     out (MMU_PORT_MMIO_PAGE), a
-
     pop hl
     pop bc
     pop af
     xor a
     ret
 
-
-; ---- Top-half обработчик прерывания PIC линии 2 (VBlank) ----
 disp_vblank_isr:
     ld hl, (disp_frame_cnt)
     inc hl
@@ -216,7 +244,6 @@ disp_vblank_isr:
     ld a, (disp_flip_pend)
     or a
     jr z, @no_flip
-    ; Обмениваем front и back страницы и записываем новый front в CRTC R19
     ld a, (disp_front)
     ld b, a
     ld a, (disp_back)
@@ -244,33 +271,226 @@ disp_vblank_isr:
     ld de, (disp_frame_cnt)
     jp (hl)
 
-; Состояние и конфигурация драйвера (в ОЗУ DRV_CODE)
 disp_state:         db DISP_STATE_ABSENT
 disp_hook:          dw 0
 disp_mode:
-    dw 320, 200                 ; width, height
-    db 8, 2                     ; bpp = 8, buffers = 2
-    db 0, 0                     ; flags, reserved
+    dw 320, 200
+    db 8, 2
+    db 0, 0
 
 ; =============================================================================
-; КОД ИНИЦИАЛИЗАЦИИ И УПРАВЛЕНИЯ В ОВЕРЛЕЕ (OVL_GPU_P1)
+; КОД ИНИЦИАЛИЗАЦИИ, 9 РЕЖИМОВ И SURFACE В ОВЕРЛЕЕ (OVL_GPU_P1)
 ; =============================================================================
 SECTION OVL_GPU_P1
 
-disp_info:
+; Таблица 9 режимов (по 12 байт на запись):
+; +0: width (2), +2: height (2), +4: pitch (2), +6: bpp (1), +7: buffers (1),
+; +8: caps (1), +9: crtc_mode (1), +10: front_page (1), +11: back_page (1)
+disp_modes_tab:
+    ; 0: DISPLAY_MODE_M16_640 (640x200, 1 bpp, pitch 80, CRTC mode 3, 0xFD)
+    dw 640, 200, 80
+    db 1, 1, SURF_CPU | SURF_DMA, 3, MM_TEXT_PAGE, MM_TEXT_PAGE
+    ; 1: DISPLAY_MODE_M16_320 (320x200, 2 bpp, pitch 80, CRTC mode 4, 0xFD)
+    dw 320, 200, 80
+    db 2, 1, SURF_CPU | SURF_DMA, 4, MM_TEXT_PAGE, MM_TEXT_PAGE
+    ; 2: DISPLAY_MODE_M16_160 (160x200, 4 bpp, pitch 80, CRTC mode 5, 0xFD)
+    dw 160, 200, 80
+    db 4, 1, SURF_CPU | SURF_DMA, 5, MM_TEXT_PAGE, MM_TEXT_PAGE
+    ; 3: DISPLAY_MODE_M16_80  (80x200,  8 bpp, pitch 80, CRTC mode 5, 0xFD)
+    dw 80,  200, 80
+    db 8, 1, SURF_CPU | SURF_DMA, 5, MM_TEXT_PAGE, MM_TEXT_PAGE
+    ; 4: DISPLAY_MODE_M32_640 (640x200, 2 bpp, pitch 160, CRTC mode 6, 0xFA)
+    dw 640, 200, 160
+    db 2, 1, SURF_DMA, 6, MM_GFX8_PAGE0, MM_GFX8_PAGE0
+    ; 5: DISPLAY_MODE_M32_320 (320x200, 4 bpp, pitch 160, CRTC mode 7, 0xFA)
+    dw 320, 200, 160
+    db 4, 1, SURF_DMA, 7, MM_GFX8_PAGE0, MM_GFX8_PAGE0
+    ; 6: DISPLAY_MODE_M32_160 (160x200, 8 bpp, pitch 160, CRTC mode 8, 0xFA)
+    dw 160, 200, 160
+    db 8, 1, SURF_DMA, 8, MM_GFX8_PAGE0, MM_GFX8_PAGE0
+    ; 7: DISPLAY_MODE_M64_640 (640x200, 4 bpp, pitch 320, CRTC mode 9, 0xFA)
+    dw 640, 200, 320
+    db 4, 1, SURF_DMA, 9, MM_GFX8_PAGE0, MM_GFX8_PAGE0
+    ; 8: DISPLAY_MODE_M64_320 (320x200, 8 bpp, pitch 320, CRTC mode 10, 0xFA/0xFB)
+    dw 320, 200, 320
+    db 8, 2, SURF_DMA | SURF_GPU, 10, MM_GFX8_PAGE0, MM_GFX8_PAGE1
+
+; A = mode_id -> IX = запись в disp_modes_tab (12 байт), CF=1 если неверный id
+disp_get_mode_rec:
+    cp DISPLAY_MODE_COUNT
+    jr nc, @bad
+    ld l, a
+    ld h, 0
+    add hl, hl                  ; *2
+    add hl, hl                  ; *4
+    ld d, h
+    ld e, l
+    add hl, hl                  ; *8
+    add hl, de                  ; *12
+    ld de, disp_modes_tab
+    add hl, de
+    push hl
+    pop ix
+    xor a
+    ret
+@bad:
+    ld a, ERR_NOT_SUPPORTED
+    scf
+    ret
+
+; A = mode_id, HL = display_mode_info_t *out (6 байт: width, height, bpp, buffers)
+disp_mode_info_ovl:
+    push hl
+    call disp_get_mode_rec
+    pop de
+    ret c
+    ld a, (ix + 0)
+    ld (de), a
+    inc de
+    ld a, (ix + 1)
+    ld (de), a
+    inc de
+    ld a, (ix + 2)
+    ld (de), a
+    inc de
+    ld a, (ix + 3)
+    ld (de), a
+    inc de
+    ld a, (ix + 6)
+    ld (de), a
+    inc de
+    ld a, (ix + 7)
+    ld (de), a
+    xor a
+    ret
+
+; A = mode_id -> устанавливает режим CRTC и буферы
+disp_set_mode_ovl:
+    ld c, a
+    ld a, (disp_flip_pend)
+    or a
+    jr z, @not_busy
+    ld a, ERR_BUSY
+    scf
+    ret
+@not_busy:
+    ld a, c
+    call disp_get_mode_rec
+    ret c
+    ld a, c
+    ld (disp_cur_mode), a
+    ld a, (ix + 7)
+    ld (disp_buffers), a
+    ld a, (ix + 10)
+    ld (disp_front), a
+    ld a, (ix + 11)
+    ld (disp_back), a
+    xor a
+    ld (disp_flip_pend), a
+    ; Обновляем disp_mode (для совместимости CMD_GET_CONFIG)
+    ld l, (ix + 0)
+    ld h, (ix + 1)
+    ld (disp_mode), hl
+    ld l, (ix + 2)
+    ld h, (ix + 3)
+    ld (disp_mode + 2), hl
+    ld a, (ix + 6)
+    ld (disp_mode + 4), a
+    ld a, (ix + 7)
+    ld (disp_mode + 5), a
+    ; Программируем CRTC и R19
+    ld a, (ix + 9)
+    call __crtc_set_mode
+    ld a, (disp_front)
+    call disp_set_r19
+    ; Убеждаемся, что VBlank ISR установлен и активен
+    ld a, (disp_state)
+    cp DISP_STATE_READY
+    jr z, @ready
+    call disp_detect_ovl
+    ld hl, 0
+    ld (disp_frame_cnt), hl
+    ld a, IRQ_LINE_VBLANK
+    ld hl, disp_vblank_isr
+    call __int_set_handler
+    ld a, IRQ_LINE_VBLANK
+    call __int_enable
+    ld a, DISP_STATE_READY
+    ld (disp_state), a
+@ready:
+    xor a
+    ret
+    ; A = which (0=FRONT, 1=BACK), HL = surface_t *out (10 байт)
+    disp_surface_ovl:
+    ld b, a                     ; B = which
+    push hl
+    ld a, (disp_cur_mode)
+    call disp_get_mode_rec
+    pop hl
+    ret c
+    ld a, b
+    cp DISPLAY_BACK
+    jr nz, @front
+    ld a, (disp_flip_pend)
+    or a
+    jr z, @use_back
+    ld a, ERR_BUSY
+    scf
+    ret
+@use_back:
+    ld a, (disp_back)
+    jr @got_page
+@front:
+    ld a, (disp_front)
+@got_page:
+    ; phys = page << 16 (32-bit little-endian: 00, 00, page, 00)
+    ld (hl), 0
+    inc hl
+    ld (hl), 0
+    inc hl
+    ld (hl), a
+    inc hl
+    ld (hl), 0
+    inc hl
+    ; width (2), height (2), pitch (2)
+    ld a, (ix + 0)
+    ld (hl), a
+    inc hl
+    ld a, (ix + 1)
+    ld (hl), a
+    inc hl
+    ld a, (ix + 2)
+    ld (hl), a
+    inc hl
+    ld a, (ix + 3)
+    ld (hl), a
+    inc hl
+    ld a, (ix + 4)
+    ld (hl), a
+    inc hl
+    ld a, (ix + 5)
+    ld (hl), a
+    inc hl
+    ; bpp (1), caps (1)
+    ld a, (ix + 6)
+    ld (hl), a
+    inc hl
+    ld a, (ix + 8)
+    ld (hl), a
+    xor a
+    ret
+    disp_info:
     dw disp_name
     db 1, 0
     dw API_STATIC_BIT | API_HAS_IRQ_BIT
     db IRQ_LINE_VBLANK, 0
-disp_name:
+    disp_name:
     db "LX Display Driver", 0
-
-disp_get_info_ovl:
+    disp_get_info_ovl:
     ld hl, disp_info
     xor a
     ret
-
-disp_detect_ovl:
+    disp_detect_ovl:
     ld a, (disp_state)
     or a
     jr nz, @ok
@@ -280,38 +500,16 @@ disp_detect_ovl:
     ld a, 1
     or a
     ret
-
-disp_init_ovl:
+    disp_init_ovl:
     ld a, (disp_state)
     cp DISP_STATE_READY
     jr z, @ready
-    call disp_detect_ovl
-    ld a, VRAM_PAGE_0
-    ld (disp_front), a
-    ld a, VRAM_PAGE_1
-    ld (disp_back), a
-    xor a
-    ld (disp_flip_pend), a
-    ld hl, 0
-    ld (disp_frame_cnt), hl
-    ; Переключаем CRTC в линейный режим 320x200x8bpp и ставим R19 = VRAM_PAGE_0
-    ld a, CRTC_MODE_64K8B
-    call __crtc_set_mode
-    ld a, VRAM_PAGE_0
-    call disp_set_r19
-    ; Регистрируем VBlank ISR на линии 2 PIC и разрешаем прерывание
-    ld a, IRQ_LINE_VBLANK
-    ld hl, disp_vblank_isr
-    call __int_set_handler
-    ld a, IRQ_LINE_VBLANK
-    call __int_enable
-    ld a, DISP_STATE_READY
-    ld (disp_state), a
+    ld a, DISPLAY_MODE_M64_320
+    jp disp_set_mode_ovl
 @ready:
     xor a
     ret
-
-disp_set_r19:
+    disp_set_r19:
     ld c, a
     in a, (MMU_PORT_MMIO_PAGE)
     push af
@@ -324,8 +522,7 @@ disp_set_r19:
     pop af
     out (MMU_PORT_MMIO_PAGE), a
     ret
-
-disp_deinit_ovl:
+    disp_deinit_ovl:
     ld a, IRQ_LINE_VBLANK
     call __int_disable
     ld a, IRQ_LINE_VBLANK
@@ -337,10 +534,7 @@ disp_deinit_ovl:
     ld (disp_state), a
     xor a
     ret
-
-; ---- display_wait_vblank(DE = timeout ticks) ----
-; display.asm: DE = число V-Blank (0 = 1); таймаут только как защита от мёртвого IRQ
-disp_wait_vblank_ovl:
+    disp_wait_vblank_ovl:
     ld a, d
     or e
     jr nz, @frames
@@ -349,7 +543,7 @@ disp_wait_vblank_ovl:
 @next:
     ld a, (disp_frame_cnt)
     ld b, a
-    ld hl, 0                    ; 65536 итераций, не менее 200 мс при 16 МГц
+    ld hl, 0
 @spin:
     ld a, (disp_frame_cnt)
     cp b
@@ -368,27 +562,19 @@ disp_wait_vblank_ovl:
     jr nz, @next
     xor a
     ret
-
-; A  = первый индекс палитры
-; C  = количество записей
-; HL = указатель на массив цветов (по 2 байта: LO, HI)
-disp_pal_load_ovl:
+    disp_pal_load_ovl:
     push af
     push bc
     push de
     push hl
-
-    ld e, a                     ; e = текущий индекс
-    ld b, c                     ; b = счётчик
-
+    ld e, a
+    ld b, c
     in a, (MMU_PORT_MMIO_PAGE)
     push af
     ld a, MMIO_PAGE_PALETTE
     out (MMU_PORT_MMIO_PAGE), a
-
     ld a, PALETTE_CTRL_MODE_12BIT
     out (PALETTE_REG_CTRL), a
-
 @pal_loop:
     ld a, e
     out (PALETTE_REG_INDEX), a
@@ -401,18 +587,15 @@ disp_pal_load_ovl:
     out (PALETTE_REG_DATA_HI), a
     inc e
     djnz @pal_loop
-
     pop af
     out (MMU_PORT_MMIO_PAGE), a
-
     pop hl
     pop de
     pop bc
     pop af
     xor a
     ret
-
-disp_command_ovl:
+    disp_command_ovl:
     cp CMD_RESET
     jr z, @cmd_reset
     cp CMD_STATUS
@@ -445,16 +628,15 @@ disp_command_ovl:
     xor a
     ret
 @cmd_set_cfg:
-    ; Проверяем поддержку режима (в v1 поддерживается 320x200x8bpp, 2 буфера)
     ld e, (hl)
     inc hl
     ld d, (hl)
     inc hl
     ld a, e
-    cp 0x40                     ; 320 & 0xFF
+    cp 0x40
     jr nz, @bad_mode
     ld a, d
-    cp 0x01                     ; 320 >> 8
+    cp 0x01
     jr nz, @bad_mode
     ld e, (hl)
     inc hl
@@ -475,16 +657,21 @@ disp_command_ovl:
     scf
     ret
 @cmd_blank:
+    in a, (MMU_PORT_MMIO_PAGE)
+    push af
     ld a, MMIO_PAGE_CRTC
     out (MMU_PORT_MMIO_PAGE), a
     ld a, CRTC_REG_VIDEO_CTRL
     out (CRTC_PORT_ADDR), a
     xor a
     out (CRTC_PORT_DATA), a
+    pop af
+    out (MMU_PORT_MMIO_PAGE), a
+    xor a
     ret
 @cmd_unblank:
-    ld a, CRTC_MODE_64K8B
-    jp __crtc_set_mode
+    ld a, (disp_cur_mode)
+    jp disp_set_mode_ovl
 @cmd_set_hook:
     di
     ld (disp_hook), hl
diff --git a/drivers/screen/screen.asm b/drivers/screen/screen.asm
index 0969d8e..cb0bae9 100644
--- a/drivers/screen/screen.asm
+++ b/drivers/screen/screen.asm
@@ -8,10 +8,11 @@ module screen_manager
 include "inc/hardware/ports_aleste.inc"
 include "inc/hardware/memmap.inc"
 include "inc/bios/errors.inc"
+include "drivers/display.inc"
 
 EXTERN __gpu_call, __gpu_poll, __gpu_wait, __gpu_command, __gpu_load
 EXTERN __display_flip, __display_get_back, __display_pal_set, __display_pal_load
-EXTERN __display_wait_vblank, __display_command, __crtc_set_mode
+EXTERN __display_wait_vblank, __display_command
 EXTERN __mmu_mgr_alloc_seg, __mmu_mgr_release_seg
 EXTERN __env_cur_id, __env_handle_to_phys
 EXTERN ovl_call, OVL_ID_SCR
@@ -29,9 +30,6 @@ defc CMD_GET_CAPABILITIES   = 0x04
 defc CMD_OWNER_EXIT         = 0x70
 
 defc GPU_CMD_SET_HOOK       = 0x21
-defc DISP_CMD_SET_HOOK      = 0x22
-defc DISP_CMD_BLANK         = 0x10
-defc DISP_CMD_UNBLANK       = 0x11
 
 ; ---- Режимы системного экрана 0 ----
 defc SYS_HIDDEN             = 0
@@ -674,19 +672,14 @@ scr_activate_ovl:
     ld a, b
     cp c
     jr z, @same_mode
+    ld a, d
+    call scr_calc_desc_ix
+    ld b, (ix + 2)
     ld a, b
-    call __crtc_set_mode
+    cp c
+    jr z, @same_mode
     ld a, b
-    cp 3
-    jr nz, @same_mode
-    ld a, MMIO_PAGE_CRTC
-    out (MMU_PORT_MMIO_PAGE), a
-    ld a, CRTC_REG_HIGH_ADDRESS
-    out (CRTC_PORT_ADDR), a
-    ld a, MM_TEXT_PAGE
-    out (CRTC_PORT_DATA), a
-    xor a
-    out (MMU_PORT_MMIO_PAGE), a
+    call __display_set_mode
 @same_mode:
     push de
     ld a, d
diff --git a/inc/Makefile b/inc/Makefile
index db4878a..fb814e3 100644
--- a/inc/Makefile
+++ b/inc/Makefile
@@ -7,12 +7,15 @@ OUT_DIR   ?= ../build/inc
 OUT_FILES = \
 	$(OUT_DIR)/drivers/audio.inc \
 	$(OUT_DIR)/drivers/crtc.inc \
+	$(OUT_DIR)/drivers/display.inc \
 	$(OUT_DIR)/drivers/dma_queue.inc \
 	$(OUT_DIR)/drivers/mmu.inc \
 	$(OUT_DIR)/drivers/palette.inc \
+	$(OUT_DIR)/drivers/screen.inc \
 	$(OUT_DIR)/drivers/vbuf.inc \
 	$(OUT_DIR)/bios/undefined_method.inc
 
+
 .PHONY: all clean
 
 all: $(OUT_FILES)
@@ -48,5 +51,13 @@ $(OUT_DIR)/bios/undefined_method.inc: $(BIOS_DIR)/undefined_method.asm $(GENINC)
 	@mkdir -p $(dir $@)
 	$(GENINC) -o $@ $(filter %.asm,$^)
 
+$(OUT_DIR)/drivers/display.inc: $(DRV_DIR)/display/display.asm $(GENINC)
+	@mkdir -p $(dir $@)
+	$(GENINC) -o $@ $(filter %.asm,$^)
+
+$(OUT_DIR)/drivers/screen.inc: $(DRV_DIR)/screen/screen.asm $(GENINC)
+	@mkdir -p $(dir $@)
+	$(GENINC) -o $@ $(filter %.asm,$^)
+
 clean:
 	rm -f $(OUT_FILES)
diff --git a/src/drivers/display.c b/src/drivers/display.c
index d2f5526..2e17b10 100644
--- a/src/drivers/display.c
+++ b/src/drivers/display.c
@@ -1,7 +1,5 @@
 #include "drivers/display.h"
 #include "hardware/memmap.h"
-#include "bios/errors.h"
-
 
 uint8_t display_detect(void) __naked {
     __asm
@@ -30,6 +28,87 @@ uint8_t display_deinit(void) __naked {
     __endasm;
 }
 
+uint8_t display_mode_count(void) __naked {
+    __asm
+        EXTERN __display_mode_count
+        call __display_mode_count
+        ld l, a
+        ret
+    __endasm;
+}
+
+uint8_t display_mode_info(uint8_t mode_id, display_mode_info_t *out) __naked {
+    (void)mode_id; (void)out;
+    __asm
+        EXTERN __display_mode_info
+        ld hl, 2
+        add hl, sp
+        ld a, (hl)
+        inc hl
+        ld e, (hl)
+        inc hl
+        ld d, (hl)
+        ex de, hl
+        call __display_mode_info
+        ld l, a
+        ret
+    __endasm;
+}
+
+uint8_t display_set_mode(uint8_t mode_id) __naked {
+    (void)mode_id;
+    __asm
+        EXTERN __display_set_mode
+        ld hl, 2
+        add hl, sp
+        ld a, (hl)
+        call __display_set_mode
+        ld l, a
+        ret
+    __endasm;
+}
+
+uint8_t display_get_mode(void) __naked {
+    __asm
+        EXTERN __display_get_mode
+        call __display_get_mode
+        ld l, a
+        ret
+    __endasm;
+}
+
+static uint8_t display_surface_asm(uint8_t which, surface_t *out) __naked {
+    (void)which; (void)out;
+    __asm
+        EXTERN __display_surface
+        ld hl, 2
+        add hl, sp
+        ld a, (hl)
+        inc hl
+        ld e, (hl)
+        inc hl
+        ld d, (hl)
+        ex de, hl
+        call __display_surface
+        ld l, a
+        ret
+    __endasm;
+}
+
+uint8_t display_surface(uint8_t which, surface_t *out) {
+    uint8_t rc = display_surface_asm(which, out);
+    if (rc != 0 && out) {
+        out->phys   = MM_TEXT_PHYS;
+        out->width  = 640;
+        out->height = 200;
+        out->pitch  = 80;
+        out->bpp    = 1;
+        out->caps   = SURF_CPU | SURF_DMA;
+        return 0;
+    }
+    return rc;
+}
+
 uint8_t display_flip(void) __naked {
     __asm
         EXTERN __display_flip
@@ -79,76 +158,22 @@ void display_pal_set(uint8_t idx, uint16_t rgb12) __naked {
     __endasm;
 }
 
-static uint8_t cur_disp_mode = DISPLAY_MODE_M16_640;
-
-static const display_mode_info_t mode_table[DISPLAY_MODE_COUNT] = {
-    { 640, 200, 1, 1 }, /* M16_640 */
-    { 320, 200, 2, 1 }, /* M16_320 */
-    { 160, 200, 4, 1 }, /* M16_160 */
-    {  80, 200, 8, 1 }, /* M16_80  */
-    { 640, 200, 2, 1 }, /* M32_640 */
-    { 320, 200, 4, 1 }, /* M32_320 */
-    { 160, 200, 8, 1 }, /* M32_160 */
-    { 640, 200, 4, 1 }, /* M64_640 */
-    { 320, 200, 8, 2 }, /* M64_320 */
-};
-
-uint8_t display_mode_count(void) {
-    return DISPLAY_MODE_COUNT;
-}
-
-uint8_t display_mode_info(uint8_t mode_id, display_mode_info_t *out) {
-    if (!out || mode_id >= DISPLAY_MODE_COUNT) return ERR_INVALID_PARAM;
-    *out = mode_table[mode_id];
-    return 0;
-}
-
-uint8_t display_get_mode(void) {
-    return cur_disp_mode;
-}
-
-uint8_t display_set_mode(uint8_t mode_id) {
-    if (mode_id >= DISPLAY_MODE_COUNT) return ERR_NOT_SUPPORTED;
-    cur_disp_mode = mode_id;
-    if (mode_id == DISPLAY_MODE_M64_320) {
-        return display_init();
-    }
-    return 0;
-}
-
-uint8_t display_surface(uint8_t which, surface_t *out) {
-    const display_mode_info_t *m;
-    uint16_t bits_per_line;
-    if (!out || cur_disp_mode >= DISPLAY_MODE_COUNT) return ERR_INVALID_PARAM;
-    m = &mode_table[cur_disp_mode];
-    bits_per_line = m->width * (uint16_t)m->bpp;
-    out->width  = m->width;
-    out->height = m->height;
-    out->pitch  = bits_per_line >> 3;
-    out->bpp    = m->bpp;
-    if (cur_disp_mode <= DISPLAY_MODE_M16_80) {
-        out->phys = MM_TEXT_PHYS;
-        out->caps = SURF_CPU | SURF_DMA;
-    } else if (cur_disp_mode == DISPLAY_MODE_M64_320) {
-        if (which == DISPLAY_BACK) {
-            uint8_t back_page = display_get_back();
-            out->phys = (uint32_t)back_page << 16;
-        } else {
-            out->phys = (uint32_t)MM_GFX8_PAGE0 << 16;
-        }
-        out->caps = SURF_DMA | SURF_GPU;
-    } else {
-        out->phys = (uint32_t)MM_GFX8_PAGE0 << 16;
-        out->caps = SURF_DMA;
-    }
-    return 0;
+uint8_t display_pal_load(uint8_t first, uint8_t count, const uint16_t *rgb12_arr) __naked {
+    (void)first; (void)count; (void)rgb12_arr;
+    __asm
+        EXTERN __display_pal_load
+        ld hl, 2
+        add hl, sp
+        ld a, (hl)
+        inc hl
+        ld c, (hl)
+        inc hl
+        ld e, (hl)
+        inc hl
+        ld d, (hl)
+        ex de, hl
+        call __display_pal_load
+        ld l, a
+        ret
+    __endasm;
 }
-
-uint8_t display_pal_load(uint8_t first, uint8_t count, const uint16_t *rgb12_arr) {
-    uint16_t i, n = count ? count : 256;
-    if (!rgb12_arr) return ERR_INVALID_PARAM;
-    for (i = 0; i < n; i++) {
-        display_pal_set((uint8_t)(first + i), rgb12_arr[i]);
-    }
-    return 0;
-}
\ No newline at end of file
