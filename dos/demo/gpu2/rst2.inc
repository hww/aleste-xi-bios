; rst2.inc - GPUDEMO2: deja los cuatro canales como los esperan los
; microprogramas de v1 (overlay, copia, las escenas que no cambian): modo
; lineal (PITCH 0), ALU_CTL 0 (PASS A, siempre), KEY 0, sin paso en Y ni
; fracciones, sin recorte (MODE_PAGE = P0 en CH0). Antes del HALT.
        MOV     BANK, #4
        MOV     MODE_PAGE0, R16
        MOV     PITCH0, ZERO
        MOV     PITCH1, ZERO
        MOV     PITCH2, ZERO
        MOV     PITCH3, ZERO
        MOV     BANK, #3
        MOV     ALU_CTL0, ZERO
        MOV     ALU_CTL1, ZERO
        MOV     ALU_CTL2, ZERO
        MOV     ALU_CTL3, ZERO
        MOV     KEY0, ZERO
        MOV     KEY1, ZERO
        MOV     KEY2, ZERO
        MOV     KEY3, ZERO
        MOV     BANK, #1
        MOV     DYI0, ZERO
        MOV     DYI1, ZERO
        MOV     DYI2, ZERO
        MOV     DYI3, ZERO
        MOV     DXF0, ZERO
        MOV     DXF1, ZERO
        MOV     DXF2, ZERO
        MOV     DXF3, ZERO
        MOV     DYF0, ZERO
        MOV     DYF1, ZERO
        MOV     DYF2, ZERO
        MOV     DYF3, ZERO
        MOV     BANK, #0
        MOV     XF0, ZERO
        MOV     XF1, ZERO
        MOV     XF2, ZERO
        MOV     XF3, ZERO
        MOV     YF0, ZERO
        MOV     YF1, ZERO
        MOV     YF2, ZERO
        MOV     YF3, ZERO
