diff --git a/asm/sections.asm b/asm/sections.asm
index 00fd8b3..25e5f0f 100644
--- a/asm/sections.asm
+++ b/asm/sections.asm
@@ -47,6 +47,7 @@ PUBLIC OVL_ID_SCR
 defc OVL_ID_SCR = 2
 SECTION OVL_SCR_P1
 org 0xB24000
+dw 0
 
 SECTION DRV_KSTACK
 org 0xC0FF40
diff --git a/dos/p3de/p3d_sys.h b/dos/p3de/p3d_sys.h
index 1ec0ecb..a1dd100 100644
--- a/dos/p3de/p3d_sys.h
+++ b/dos/p3de/p3d_sys.h
@@ -90,30 +90,9 @@ static inline uint8_t p3d_sys_call_direct(uint8_t shader_id, const void *args16)
     return gpu_wait(50, &st);
 }
 
-static uint8_t p3d_app_stack[512];
-static uint16_t p3d_saved_sp;
-
-static uint16_t p3d_swap_sp(uint16_t new_sp) __z88dk_fastcall __naked {
-    (void)new_sp;
-    __asm
-        pop de
-        ld iy, 0
-        add iy, sp
-        ld sp, hl
-        push de
-        push iy
-        pop hl
-        ret
-    __endasm;
-}
-
 #define P3D_RUN_MAIN(fn) \
     int main(void) { \
-        int rc; \
-        p3d_saved_sp = p3d_swap_sp((uint16_t)(p3d_app_stack + sizeof(p3d_app_stack))); \
-        rc = fn(); \
-        p3d_swap_sp(p3d_saved_sp); \
-        return rc; \
+        return fn(); \
     }
     
 #endif
diff --git a/dos/p3de/p3lines.c b/dos/p3de/p3lines.c
index 9c50c22..21cee4b 100644
--- a/dos/p3de/p3lines.c
+++ b/dos/p3de/p3lines.c
@@ -41,8 +41,6 @@ static const uint8_t ship_edges[18][3] = {
 
 static int16_t star_x[32], star_y[32], star_z[32];
 
-static uint8_t app_stack[512];
-static uint16_t saved_sp;
 
 static uint16_t swap_sp(uint16_t new_sp) __z88dk_fastcall __naked {
     (void)new_sp;
@@ -226,10 +224,4 @@ static int real_main(void) {
     return 0;
 }
 
-int main(void) {
-    int rc;
-    saved_sp = swap_sp((uint16_t)(app_stack + sizeof(app_stack)));
-    rc = real_main();
-    swap_sp(saved_sp);
-    return rc;
-}
\ No newline at end of file
+P3D_RUN_MAIN(real_main)
\ No newline at end of file
diff --git a/drivers/display/display.asm b/drivers/display/display.asm
index af4b776..dd516d9 100644
--- a/drivers/display/display.asm
+++ b/drivers/display/display.asm
@@ -170,24 +170,44 @@ disp_status_impl:
     ret
 
 ; ---- display_pal_set(A = index, HL = 12-bit RGB value)
+; A  = индекс палитры (0..N)
+; HL = цвет в формате 12-bit RGB
 disp_pal_set_impl:
-    ld c, a
+    push af
+    push bc
+    push hl
+
+    ld c, a                     ; c = индекс
     in a, (MMU_PORT_MMIO_PAGE)
     push af
     ld a, MMIO_PAGE_PALETTE
     out (MMU_PORT_MMIO_PAGE), a
+
+    ; --- формат палитры: 12-bit (константа из ports_aleste.inc) ---
+    ld a, PALETTE_CTRL_MODE_12BIT
+    out (PALETTE_REG_CTRL), a
+
+    ; --- индекс ---
     ld a, c
     out (PALETTE_REG_INDEX), a
+
+    ; --- цвет: LO затем HI ---
     ld a, l
     out (PALETTE_REG_DATA_LO), a
     ld a, h
-    and 0x0F
+    and 0x0F                    ; 12-bit: старшие 4 бита
     out (PALETTE_REG_DATA_HI), a
+
     pop af
     out (MMU_PORT_MMIO_PAGE), a
+
+    pop hl
+    pop bc
+    pop af
     xor a
     ret
 
+
 ; ---- Top-half обработчик прерывания PIC линии 2 (VBlank) ----
 disp_vblank_isr:
     ld hl, (disp_frame_cnt)
@@ -349,14 +369,26 @@ disp_wait_vblank_ovl:
     xor a
     ret
 
-; ---- display_pal_load(A = first, C = count (0=256), HL = data ptr) ----
+; A  = первый индекс палитры
+; C  = количество записей
+; HL = указатель на массив цветов (по 2 байта: LO, HI)
 disp_pal_load_ovl:
-    ld e, a                     ; E = текущий индекс палитры
-    ld b, c                     ; B = счётчик (0 = 256)
+    push af
+    push bc
+    push de
+    push hl
+
+    ld e, a                     ; e = текущий индекс
+    ld b, c                     ; b = счётчик
+
     in a, (MMU_PORT_MMIO_PAGE)
     push af
     ld a, MMIO_PAGE_PALETTE
     out (MMU_PORT_MMIO_PAGE), a
+
+    ld a, PALETTE_CTRL_MODE_12BIT
+    out (PALETTE_REG_CTRL), a
+
 @pal_loop:
     ld a, e
     out (PALETTE_REG_INDEX), a
@@ -369,8 +401,14 @@ disp_pal_load_ovl:
     out (PALETTE_REG_DATA_HI), a
     inc e
     djnz @pal_loop
+
     pop af
     out (MMU_PORT_MMIO_PAGE), a
+
+    pop hl
+    pop de
+    pop bc
+    pop af
     xor a
     ret
 
