; objmove2.inc - GPUDEMO2: mueve el objeto (R5, R6) +-R28 en cada eje segun R7
        TST     R7, #1
        JMP.NE  mv_xl
        ADD     R5, R28
        MOV     R0, R18
        SUB     R0, R15
        CMP     R5, R0
        JMP.LT  mv_y
        MOV     R5, R0
        XOR     R7, #1
        JMP     mv_y
mv_xl:  SUB     R5, R28
        MOV     R0, ZERO
        SUB     R0, R15
        CMP     R5, R0
        JMP.GT  mv_y
        MOV     R5, R0
        XOR     R7, #1
mv_y:   TST     R7, #2
        JMP.NE  mv_yu
        ADD     R6, R28
        MOV     R0, R19
        SUB     R0, R15
        CMP     R6, R0
        JMP.LT  mv_end
        MOV     R6, R0
        XOR     R7, #2
        JMP     mv_end
mv_yu:  SUB     R6, R28
        MOV     R0, ZERO
        SUB     R0, R15
        CMP     R6, R0
        JMP.GT  mv_end
        MOV     R6, R0
        XOR     R7, #2
mv_end:

