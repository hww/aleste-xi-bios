; scr2d.inc - GPUDEMO2: CH0 = el bufer de atras en 2D (PITCH = ancho de
; linea), con recorte a la zona visible (CLIP_ON, [0, ancho) x [0, alto)) y
; color clave 0 por hardware (ALU_CTL = PASS A, escribe si A != KEY): una
; escritura con mascara por pixel, sin leer el destino. DXI 1, sin paso en Y.
; Deja BANK = 0. Usa R0.
        MOV     BANK, #4
        LDI     R0, #0x1000     ; CLIP_ON
        OR      R0, R16
        MOV     MODE_PAGE0, R0
        MOV     PITCH0, R17
        MOV     BANK, #2
        MOV     XMIN0, ZERO
        MOV     YMIN0, ZERO
        MOV     R0, R18
        SUB     R0, #1
        MOV     XMAX0, R0
        MOV     R0, R19
        SUB     R0, #1
        MOV     YMAX0, R0
        MOV     BANK, #3
        MOV     KEY0, ZERO
        LDI     R0, #0x0800     ; REL = 2 (!=), CS = A?K, SX = A, OP = PASS
        MOV     ALU_CTL0, R0
        MOV     BANK, #1
        MOV     DXI0, #1
        MOV     DYI0, ZERO
        MOV     DXF0, ZERO
        MOV     DYF0, ZERO
        MOV     BANK, #0
        MOV     XF0, ZERO
        MOV     YF0, ZERO
