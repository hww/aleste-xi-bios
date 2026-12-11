.org 0x0020
vec_table:
; --- Системные векторы (< user_first = 2, доступны только ядру и Screen Manager) ---
__SH_NOP:               JMP     epilogue_done           ; [0]
__SH_COPY_LIST:         JMP     sh_copy_list            ; [1] пакетное копирование блоков (привилегированный)

; --- Пользовательские векторы (>= user_first = 2) ---
__SH_CLEAR:             JMP     sh_clear                ; [2]
__SH_TEXT:              JMP     sh_text                 ; [3] P3D_ENTRY_TEXT для системного экрана и приложений
__SH_COPY:              JMP     sh_copy                 ; [4]
__SH_LAYERS:            JMP     sh_layers               ; [5]
__SH_SPRITES:           JMP     sh_sprites              ; [6]
__SH_PARTICLES:         JMP     sh_particles            ; [7]
__SH_CALC_PARALLAX:     JMP     sh_calc_parallax        ; [8]
__SH_CALC_SHIFT_TABLE:  JMP     epilogue_done           ; [9]
__SH_CALC_CAMERA:       JMP     epilogue_done           ; [10]
__SH_BUILD_DRAW_LIST:   JMP     epilogue_done           ; [11]
__SH_LINES:             JMP     sh_lines                ; [12]
                        JMP     epilogue_done           ; [13]
__SH_TRIANGLES:         JMP     sh_triangles            ; [14]
                        JMP     epilogue_done           ; [15]
__SH_TILEMAP:           JMP     sh_tilemap              ; [16]
__SH_BITMAP:            JMP     sh_bitmap               ; [17]
__SH_FLOOR:             JMP     sh_floor                ; [18]
__SH_DBG_LINE:          JMP     sh_dbg_line             ; [19]
__SH_MATH_SCALAR:       JMP     sh_math_scalar          ; [20]
__SH_MATH_VEC3:         JMP     sh_math_vec3            ; [21]
__SH_MATH_STREAM:       JMP     sh_math_stream          ; [22]
__SH_SPRITES_KEY:       JMP     spr_pipe_key            ; [23]
__SH_SPRITES_OPAQUE:    JMP     spr_pipe_opaque         ; [24]
__SH_SPRITES_FLASH:     JMP     spr_pipe_flash          ; [25]
__SH_SPRITES_PAL:       JMP     spr_pipe_pal            ; [26]
__SH_TILEMAP_SCROLL:    JMP     sh_tilemap_scroll       ; [27]
                        JMP     epilogue_done           ; [28]
                        JMP     epilogue_done           ; [29]
                        JMP     epilogue_done           ; [30]
                        JMP     epilogue_done           ; [31]
