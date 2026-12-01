; s5_sprites.asm - GPUDEMO2, escena 5: sprites con color clave, con canales v2.
; Shaeon (Carlos Palmero), para el core AlesteLX_MiSTer y el emulador alestelx.
;
; Lo mismo que la escena 5 de GPUDEMO (bolas que rebotan y salen media bola
; por los bordes), pero con lo que dan los canales v2:
; - el destino en 2D (PITCH): cada fila del sprite es XI0 = x, YI0 = y, sin
;   multiplicar ni partir el indice;
; - recorte por hardware (CLIP_ON) de seguro, pero las filas y columnas
;   que caen fuera se quitan antes (una vez por sprite): un pixel recortado
;   por el canal cuesta lo mismo que uno dibujado, y con 128x128 casi una
;   cuarta parte de la bola esta fuera;
; - color clave por hardware (ALU_CTL: escribe si A != KEY, KEY = 0): dos
;   instrucciones por pixel (leer el sprite, escribirlo) y una escritura con
;   mascara, sin leer el destino en los pixeles transparentes.
; Creacion de las bolas, objetos y movimiento: como en GPUDEMO.
.org 0x20
        .include "../gpu/common.inc"
        MOV     R15, R23        ; desplazamiento del sombreado
        SHR     R15, #8
        AND     R23, #0xFF      ; lado
        MOV     BANK, #4
        MOV     MODE_PAGE3, R26      ; CH3: tabla
        MOV     BANK, #1
        MOV     DXI3, #0
        MOV     BANK, #0
        MOV     R12, R31
        TST     R22, #2
        JMP.EQ  noimg
        ; ---- crear las cuatro bolas
        MOV     BANK, #1
        MOV     DXI3, #1       ; la tabla se lee seguida
        MOV     BANK, #0
        MOV     R9, ZERO        ; bola
gimg:   MOV     R0, R16         ; CH0 en la pagina P9 + bola, formato del destino
        AND     R0, #-256
        ADD     R0, R25
        ADD     R0, R9
        MOV     BANK, #4
        MOV     MODE_PAGE0, R0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     XI0, ZERO
        MOV     R2, ZERO        ; y
gy:     MOV     R1, ZERO        ; x
gx:     MOV     R3, R1          ; dx = 2x + 1 - lado
        ADD     R3, R1
        ADD     R3, #1
        SUB     R3, R23
        MOV     R4, R2          ; dy
        ADD     R4, R2
        ADD     R4, #1
        SUB     R4, R23
        MOV     R5, R3          ; d2 = dx^2 + dy^2
        MUL     R5, R3
        MOV     R6, R4
        MUL     R6, R4
        ADD     R5, R6
        MOV     R6, R23         ; dentro si d2 < lado^2
        MUL     R6, R23
        MOV     R7, ZERO        ; transparente
        CMP     R5, R6
        JMP.CS  gput
        MOV     R5, R23         ; brillo: distancia a (lado/3, lado/3)
        ADD     R3, R5          ; dx + lado*2/3 (en unidades de medio pixel)
        SHR     R5, #1
        SUB     R3, R5
        ADD     R4, R23
        SUB     R4, R5
        MUL     R3, R3
        MUL     R4, R4
        ADD     R3, R4
        SHR     R3, R15         ; tono 0 (claro) .. 15+
        CMP     R3, #15
        JMP.CC  g1
        LDI     R3, #15
g1:     MOV     R0, R9          ; tabla: base de la bola
        MUL     R0, #4
        ADD     R0, R30
        MOV     YI3, #0
        MOV     XI3, R0
        MOV     R7, DATA3       ; 8 bpp: base de la rampa; 4 bpp: oscuro
        MOV     R0, R16
        SHR     R0, #8
        CMP     R0, #1
        JMP.NE  g4
        ADD     R7, #15         ; 8 bpp: base + 15 - tono
        SUB     R7, R3
        JMP     gput
g4:     CMP     R3, #10         ; 4 bpp: oscuro, medio o claro
        JMP.CS  gput
        MOV     R7, DATA3
        CMP     R3, #2
        JMP.CS  gput
        MOV     R7, DATA3
gput:   MOV     DATA0, R7
        ADD     R1, #1
        CMP     R1, R23
        JMP.NE  gx
        ADD     R2, #1
        CMP     R2, R23
        JMP.NE  gy
        FLUSH   0
        ADD     R9, #1
        CMP     R9, #4
        JMP.NE  gimg
noimg:  .include "../gpu/bgfill.inc"
        .include "scr2d.inc"
        MOV     BANK, #4
        MOV     MODE_PAGE1, R24      ; CH1/CH2: objetos
        MOV     MODE_PAGE2, R24
        MOV     BANK, #1
        MOV     DXI1, #1
        MOV     DXI2, #1
        MOV     BANK, #0
        TST     R22, #1
        JMP.EQ  draw
        ; ---- crear N sprites
        MOV     YI2, #0
        MOV     XI2, ZERO
        MOV     R9, R20
ini:    MOV     R13, R18        ; x: -lado/2 .. ancho - lado/2
        CALL    rnd
        MOV     R0, R23
        SHR     R0, #1
        SUB     R14, R0
        MOV     DATA2, R14
        MOV     R13, R19        ; y
        CALL    rnd
        SUB     R14, R0
        MOV     DATA2, R14
        MOV     R0, R12
        SHR     R0, #6
        AND     R0, #3
        MOV     DATA2, R0       ; direccion
        MOV     R0, R12
        SHR     R0, #9
        AND     R0, #3
        MOV     DATA2, R0       ; bola
        SUB     R9, #1
        JMP.NE  ini
        FLUSH   2
        ; ---- mover y dibujar
draw:   LDI     LOOP_TGT, #sp
        MOV     YI1, #0
        MOV     XI1, ZERO
        MOV     YI2, #0
        MOV     XI2, ZERO
        MOV     R9, R20
        MOV     R15, R23        ; R15 = lado / 2
        SHR     R15, #1
spr:    MOV     R5, DATA1       ; x
        MOV     R6, DATA1       ; y
        MOV     R7, DATA1       ; direccion
        MOV     R8, DATA1       ; bola
        ; x: +-R28 y rebote en [-lado/2, ancho - lado/2]
        TST     R7, #1
        JMP.NE  xl
        ADD     R5, R28
        MOV     R0, R18
        SUB     R0, R15
        CMP     R5, R0
        JMP.LT  ydir
        MOV     R5, R0
        XOR     R7, #1
        JMP     ydir
xl:     SUB     R5, R28
        MOV     R0, ZERO
        SUB     R0, R15
        CMP     R5, R0
        JMP.GT  ydir
        MOV     R5, R0
        XOR     R7, #1
ydir:   TST     R7, #2
        JMP.NE  yu
        ADD     R6, R28
        MOV     R0, R19
        SUB     R0, R15
        CMP     R6, R0
        JMP.LT  mvd
        MOV     R6, R0
        XOR     R7, #2
        JMP     mvd
yu:     SUB     R6, R28
        MOV     R0, ZERO
        SUB     R0, R15
        CMP     R6, R0
        JMP.GT  mvd
        MOV     R6, R0
        XOR     R7, #2
mvd:    MOV     DATA2, R5
        MOV     DATA2, R6
        MOV     DATA2, R7
        MOV     DATA2, R8
        MOV     R0, R16         ; CH3: la bola (pagina P9 + bola, formato del destino)
        AND     R0, #-256
        ADD     R0, R25
        ADD     R0, R8
        MOV     BANK, #4
        MOV     MODE_PAGE3, R0
        MOV     BANK, #1
        MOV     DXI3, #1
        MOV     BANK, #0
        ; recorte de filas y columnas enteras (barato, una vez por sprite): las
        ; que caen fuera ni se recorren; el recorte del canal queda de seguro
        MOV     R3, ZERO        ; sx: primera columna del sprite
        MOV     R1, R5          ; x0 en pantalla
        CMP     R1, #0
        JMP.GE  k1
        SUB     R3, R1
        MOV     R1, ZERO
k1:     MOV     R10, R5         ; x1
        ADD     R10, R23
        CMP     R10, R18
        JMP.LE  k2
        MOV     R10, R18
k2:     SUB     R10, R1         ; ancho visible
        JMP.LE  nexts
        MOV     R4, ZERO        ; sy
        MOV     R2, R6          ; y0
        CMP     R2, #0
        JMP.GE  k3
        SUB     R4, R2
        MOV     R2, ZERO
k3:     MOV     R11, R6         ; y1
        ADD     R11, R23
        CMP     R11, R19
        JMP.LE  k4
        MOV     R11, R19
k4:     SUB     R11, R2         ; filas visibles
        JMP.LE  nexts
        MOV     R13, R4         ; primer pixel de la bola: sy * lado + sx
        MUL     R13, R23
        ADD     R13, R3
srow:   MOV     YI3, #0
        MOV     XI3, R13
        MOV     YI0, R2
        MOV     XI0, R1
        MOV     LOOP_CNT, R10
sp:     MOV     R0, DATA3
      L MOV     DATA0, R0       ; la ALU no escribe el 0
        ADD     R13, R23
        ADD     R2, #1
        SUB     R11, #1
        JMP.NE  srow
nexts:  SUB     R9, #1
        JMP.NE  spr
        FLUSH   0
        FLUSH   1
        FLUSH   2
        FLUSH   3
        .include "rst2.inc"
        HALT    0
        .include "../gpu/subs.inc"
