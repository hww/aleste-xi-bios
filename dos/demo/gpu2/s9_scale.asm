; s9_scale.asm - GPUDEMO2, escena 9: sprites que crecen y menguan, con canales v2.
; Shaeon (Carlos Palmero), para el core AlesteLX_MiSTer y el emulador alestelx.
;
; Lo mismo que la escena 9 de GPUDEMO (el sprite de 32x32 a 32 tamanos, de
; 16 a 96 pixeles), pero la escala la hace el canal: CH3 lee el sprite en 2D
; (PITCH 32) con paso fraccionario en X (DXI.DXF = 32 / lado, de 8.8 a
; 16.16), asi que cada pixel son dos instrucciones (leer, escribir), con el
; color clave por hardware del destino. El destino (CH0) en 2D con recorte:
; la caja se dibuja entera y lo que cae fuera de la pantalla no se escribe.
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
        MOV     R0, R12
        SHR     R0, #3
        AND     R0, #31
        MOV     DATA2, R0
        SUB     R9, #1
        JMP.NE  ini
        FLUSH   2
draw:   MOV     YI1, #0
        MOV     XI1, ZERO
        MOV     YI2, #0
        MOV     XI2, ZERO
        LDI     R15, #16        ; rebote con el centro a 16 del borde
        LDI     LOOP_TGT, #px
        MOV     R9, R20
spr:    MOV     R5, DATA1
        MOV     R6, DATA1
        MOV     R7, DATA1
        MOV     R8, DATA1
        .include "../gpu/objmove.inc"
        MOV     DATA2, R5
        MOV     DATA2, R6
        MOV     DATA2, R7
        MOV     DATA2, R8
        ; escala = tabla[(fase + cuadro / 2) & 31]: lado y paso
        MOV     R0, R21
        SHR     R0, #1
        ADD     R0, R8
        AND     R0, #31
        ADD     R0, R0
        ADD     R0, R23
        FLUSH   3
        MOV     BANK, #4
        MOV     MODE_PAGE3, R26
        MOV     BANK, #1
        MOV     DXI3, #1
        MOV     DXF3, ZERO      ; (el paso del sprite anterior)
        MOV     BANK, #0
        MOV     YI3, #0
        MOV     XI3, R0
        MOV     XF3, ZERO
        MOV     R10, DATA3      ; lado
        MOV     R11, DATA3      ; paso (8.8)
        MOV     R0, R16         ; CH3: el sprite en 2D (PITCH 32)
        AND     R0, #-256
        OR      R0, R25
        ADD     R0, #4
        MOV     BANK, #4
        MOV     MODE_PAGE3, R0
        LDI     R0, #32
        MOV     PITCH3, R0
        MOV     BANK, #1        ; paso en X = paso (8.8 -> 16.16)
        MOV     R0, R11
        SHR     R0, #8
        MOV     DXI3, R0
        MOV     R0, R11
        MUL     R0, #256
        MOV     DXF3, R0
        MOV     BANK, #0
        MOV     R13, R10        ; esquina de la caja en pantalla
        SHR     R13, #1
        MOV     R1, R5
        SUB     R1, R13
        MOV     R2, R6
        SUB     R2, R13
        MOV     R4, ZERO        ; v (8.8)
        MOV     R8, R10         ; filas
row:    MOV     R0, R4          ; fila del sprite: v >> 8, desde la columna 0
        SHR     R0, #8
        MOV     YI3, R0
        MOV     XI3, ZERO
        MOV     XF3, ZERO
        MOV     YI0, R2
        MOV     XI0, R1
        MOV     LOOP_CNT, R10
px:     MOV     R0, DATA3
      L MOV     DATA0, R0       ; la ALU no escribe el 0
        ADD     R4, R11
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
