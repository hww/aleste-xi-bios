; s8_rotate.asm - GPUDEMO2, escena 8: sprites que giran, con canales v2.
; Shaeon (Carlos Palmero), para el core AlesteLX_MiSTer y el emulador alestelx.
;
; Lo mismo que la escena 8 de GPUDEMO (sprites de 32x32 que giran en una
; caja de 46x46), pero el muestreo afin lo hace el canal: CH3 lee el sprite
; en 2D (PITCH 32) con posicion y paso en coma fija 16.16, X += cos e
; Y -= sin en cada lectura, asi que cada pixel son dos instrucciones (leer,
; escribir). Fuera del sprite, el recorte de CH3 (0-31 x 0-31) devuelve
; KEY = 0, y el color clave por hardware del destino no lo escribe. El
; destino (CH0) en 2D con recorte: la caja se dibuja entera. Por fila:
;   u = cos * dx + sin * dy + 16.5,   v = -sin * dx + cos * dy + 16.5
; (8.8 a 16.16: XI = u >> 8, XF = u << 8), con dx = -23 y dy de -23 a 22.
.org 0x20
        .include "../gpu/common.inc"
        .include "../gpu/gen32.inc"
        .include "../gpu/bgfill.inc"
        .include "scr2d.inc"
        MOV     BANK, #4
        MOV     MODE_PAGE1, R24
        MOV     MODE_PAGE2, R24
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DXI2, #1
        MOV     BANK, #0
        MOV     R12, R31
        TST     R22, #1
        JMP.EQ  draw
        MOV     YI2, #0
        MOV     XI2, ZERO
        MOV     R9, R20
ini:    MOV     R13, R18
        CALL    rnd
        MOV     DATA2, R14
        MOV     R13, R19
        CALL    rnd
        MOV     DATA2, R14
        MOV     R0, R12
        SHR     R0, #6
        AND     R0, #3
        MOV     DATA2, R0
        MOV     R0, R12         ; fase 0-63, velocidad 1-2
        SHR     R0, #3
        AND     R0, #63
        MOV     R1, R12
        AND     R1, #256
        ADD     R1, #256
        OR      R0, R1
        MOV     DATA2, R0
        SUB     R9, #1
        JMP.NE  ini
        FLUSH   2
draw:   MOV     R0, R16         ; CH3: el sprite (pagina P9 + 4)
        AND     R0, #-256
        OR      R0, R25
        ADD     R0, #4
        MOV     BANK, #4
        MOV     MODE_PAGE3, R0
        MOV     BANK, #1
        MOV     DXI3, #0
        MOV     BANK, #0
        MOV     YI1, #0
        MOV     XI1, ZERO
        MOV     YI2, #0
        MOV     XI2, ZERO
        LDI     R15, #23        ; media caja
        LDI     LOOP_TGT, #px
        MOV     R9, R20
spr:    MOV     R5, DATA1
        MOV     R6, DATA1
        MOV     R7, DATA1
        MOV     R8, DATA1
        .include "../gpu2/objmove.inc"
        MOV     DATA2, R5
        MOV     DATA2, R6
        MOV     DATA2, R7
        MOV     DATA2, R8
        ; angulo = (fase + cuadro * velocidad) & 63: seno y coseno de la tabla
        MOV     R0, R8
        SHR     R0, #8
        MUL     R0, R21
        ADD     R0, R8
        AND     R0, #63
        MOV     R1, R0
        ADD     R1, #16
        AND     R1, #63
        ADD     R0, R23
        ADD     R1, R23
        FLUSH   3
        MOV     BANK, #4
        MOV     MODE_PAGE3, R26      ; (la tabla de senos, en la pagina de los datos)
        MOV     BANK, #0
        MOV     YI3, #0
        MOV     XI3, R0
        MOV     R10, DATA3      ; sin
        MOV     YI3, #0
        MOV     XI3, R1
        MOV     R11, DATA3      ; cos
        ; CH3: el sprite en 2D (PITCH 32) con recorte a 0-31 (fuera lee KEY = 0)
        MOV     R0, R16
        AND     R0, #-256
        OR      R0, R25
        ADD     R0, #4
        LDI     R1, #0x1000     ; CLIP_ON
        OR      R0, R1
        MOV     BANK, #4
        MOV     MODE_PAGE3, R0
        LDI     R0, #32
        MOV     PITCH3, R0
        MOV     BANK, #2
        MOV     XMIN3, ZERO
        MOV     YMIN3, ZERO
        LDI     R0, #31
        MOV     XMAX3, R0
        MOV     YMAX3, R0
        ; paso por pixel: X += cos, Y -= sin (8.8 -> 16.16)
        MOV     BANK, #1
        MOV     R0, R11
        SAR     R0, #8
        MOV     DXI3, R0
        MOV     R0, R11
        MUL     R0, #256
        MOV     DXF3, R0
        MOV     R1, ZERO
        SUB     R1, R10         ; -sin
        MOV     R0, R1
        SAR     R0, #8
        MOV     DYI3, R0
        MOV     R0, R1
        MUL     R0, #256
        MOV     DYF3, R0
        MOV     BANK, #0
        ; primera fila (dx = dy = -23): u = -23 * (cos + sin) + 16.5,
        ; v = -23 * (cos - sin) + 16.5; por fila u += sin, v += cos
        MOV     R13, R11
        ADD     R13, R10
        MUL     R13, R15
        LDI     R0, #4224
        SUB     R0, R13
        MOV     R13, R0         ; u
        MOV     R14, R11
        SUB     R14, R10
        MUL     R14, R15
        LDI     R0, #4224
        SUB     R0, R14
        MOV     R14, R0         ; v
        MOV     R1, R5          ; esquina de la caja en pantalla
        SUB     R1, R15
        MOV     R2, R6
        SUB     R2, R15
        MOV     R8, R15         ; filas: 46
        ADD     R8, R15
        MOV     R7, R8          ; pixeles por fila
row:    MOV     R0, R13
        SAR     R0, #8
        MOV     XI3, R0
        MOV     R0, R13
        MUL     R0, #256
        MOV     XF3, R0
        MOV     R0, R14
        SAR     R0, #8
        MOV     YI3, R0
        MOV     R0, R14
        MUL     R0, #256
        MOV     YF3, R0
        MOV     YI0, R2
        MOV     XI0, R1
        MOV     LOOP_CNT, R7
px:     MOV     R0, DATA3
      L MOV     DATA0, R0       ; 0 o fuera del sprite: no se escribe
        ADD     R13, R10
        ADD     R14, R11
        ADD     R2, #1
        SUB     R8, #1
        JMP.NE  row
nexts:  SUB     R9, #1
        JMP.NE  spr
        FLUSH   0
        FLUSH   1
        FLUSH   2
        FLUSH   3
        .include "rst2.inc"
        HALT    0
        .include "../gpu/subs.inc"
