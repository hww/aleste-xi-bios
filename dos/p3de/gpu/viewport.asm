; ============================================================================
; viewport.asm — Load Viewport[R20] and configure CH1 hardware clip rectangle
; Outputs: R10=min_x, R11=max_x, R12=min_y, R13=max_y, R14=cam_x, R15=cam_y, R17=bg|flags
; ============================================================================
setup_viewport_ch1:
        ; Read Directory[0] (VIEWPORTS) at byte offset 0x0020 (word 0x0010)
        MOV     BANK, #4
        MOV     MODE_PAGE0, R31
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
        MOV     R0, R29
        ADD     R0, #0x0020
        SHR     R0, #1
        MOV     XI0, R0


        MOV     ZERO, DATA0             ; skip kind, flags
        MOV     ZERO, DATA0             ; skip count
        MOV     R0, DATA0               ; offset (bytes)
        MOV     R1, DATA0               ; [data_bank:8 | bank:8]
        AND     R1, #0x00FF

        ; Word offset = (offset >> 1) + (R20 << 3)
        SHR     R0, #1
        MOV     R2, R20
        ADD     R2, R2
        ADD     R2, R2
        ADD     R2, R2
        ADD     R0, R2

        MOV     MODE_PAGE0, R1
        MOV     XI0, R0

        ; Read 16-byte Viewport
        MOV     R10, DATA0              ; min_x
        MOV     R11, DATA0              ; max_x
        MOV     R12, DATA0              ; min_y
        MOV     R13, DATA0              ; max_y
        MOV     R14, DATA0              ; cam_x
        MOV     R15, DATA0              ; cam_y
        MOV     ZERO, DATA0             ; skip cam_fx, cam_fy
        MOV     R17, DATA0              ; [bg_color:8 | flags:8]

        ; Apply hardware clip window to CH1
        MOV     BANK, #2
        MOV     XMIN1, R10
        MOV     XMAX1, R11
        MOV     YMIN1, R12
        MOV     YMAX1, R13
        RET
