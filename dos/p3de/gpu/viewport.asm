; === FILE: gpu/viewport.asm ===
setup_viewport_ch1:
        MOV     R26, SHADOW             ; сохраняем адрес возврата из setup_viewport_ch1
        LDI     R0, #0                  ; Directory[0] = VIEWPORTS
        CALL    seek_table_desc

        MOV     ZERO, DATA0             ; +0: kind
        MOV     ZERO, DATA0             ; +2: flags
        MOV     ZERO, DATA0             ; +4: count
        MOV     R1, DATA0               ; +6: src_bank
        MOV     R0, DATA0               ; +8: src_offset (bytes)

        ; Word offset = (src_offset >> 1) + (R20 << 3)
        SHR     R0, #1
        MOV     R2, R20
        ADD     R2, R2
        ADD     R2, R2
        ADD     R2, R2
        ADD     R0, R2

        MOV     BANK, #4
        MOV     MODE_PAGE0, R1
        MOV     PITCH0, #0
        MOV     BANK, #0
        MOV     YI0, #0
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

        ; Читаем системное смещение региона org_x (0x0FEA) и org_y (0x0FEB) из SysArgs
        LDI     R0, #0x0FEA
        MOV     ROMA, R0
        MOV     R1, ROML                ; org_x
        MOV     R2, ROMH                ; org_y
        ADD     R10, R1                 ; min_x += org_x
        ADD     R11, R1                 ; max_x += org_x
        ADD     R12, R2                 ; min_y += org_y
        ADD     R13, R2                 ; max_y += org_y

        ; Apply hardware clip window to CH1
        MOV     BANK, #2
        MOV     XMIN1, R10
        MOV     XMAX1, R11
        MOV     YMIN1, R12
        MOV     YMAX1, R13

        MOV     SHADOW, R26             ; восстанавливаем адрес возврата
        RET
