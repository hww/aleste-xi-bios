; ============================================================================
; vec_table.asm — Shader Vector Table (0x0020..0x003F)
; Direct jump-only target for loader packet {0, shader_id}
; Exported symbols with '__' prefix are extracted automatically by geninc.
; ============================================================================
.org 0x0020

vec_table:
__SH_NOP:               JMP     epilogue_done           ; 0x0020: hardware reset / packet loader
__SH_CLEAR:             JMP     sh_clear                ; 0x0021: CLEAR
__SH_COPY:              JMP     sh_copy                 ; 0x0022: COPY
__SH_BLEND_LUT:         JMP     sh_blend_lut            ; 0x0023: BUILD_BLEND_LUT
__SH_LAYERS:            JMP     sh_layers               ; 0x0024: LAYERS
__SH_SPRITES:           JMP     sh_sprites              ; 0x0025: SPRITES
__SH_TEXT:              JMP     sh_text                 ; 0x0026: TEXT
__SH_PARTICLES:         JMP     sh_particles            ; 0x0027: PARTICLES (extension)
__SH_CALC_PARALLAX:     JMP     sh_calc_parallax        ; 0x0028: CALC_PARALLAX (reserved)
__SH_CALC_SHIFT_TABLE:  JMP     epilogue_done           ; 0x0029: CALC_SHIFT_TABLE (reserved)
__SH_CALC_CAMERA:       JMP     epilogue_done           ; 0x002A: CALC_CAMERA (reserved)
__SH_BUILD_DRAW_LIST:   JMP     epilogue_done           ; 0x002B: BUILD_DRAW_LIST (reserved)
__SH_LINES:             JMP     sh_lines                ; 0x002C: LINES (batch 2D lines)
                        JMP     epilogue_done           ; 0x002D: reserved
__SH_TRIANGLES:         JMP     sh_triangles            ; 0x002E: TRIANGLES (batch filled 2D triangles)
                        JMP     epilogue_done           ; 0x002F: reserved
__SH_TILEMAP:           JMP     sh_tilemap              ; 0x0030: TILEMAP (layer shader, called by sh_layers)
__SH_BITMAP:            JMP     sh_bitmap               ; 0x0031: BITMAP (layer shader, called by sh_layers)
__SH_FLOOR:             JMP     sh_floor                ; 0x0032: FLOOR / Mode 7 (layer shader, called by sh_layers)
__SH_DBG_LINE:          JMP     sh_dbg_line             ; 0x0033: DBG_LINE
__SH_COPY_LIST:         JMP     sh_copy_list            ; 0x0034
__SH_MATH_SCALAR:       JMP     sh_math_scalar          ; 0x0035
__SH_MATH_VEC3:         JMP     sh_math_vec3            ; 0x0036
__SH_MATH_STREAM:       JMP     sh_math_stream          ; 0x0037
                        JMP     epilogue_done           ; 0x0038
                        JMP     epilogue_done           ; 0x0039
                        JMP     epilogue_done           ; 0x003A
                        JMP     epilogue_done           ; 0x003B
                        JMP     epilogue_done           ; 0x003C
                        JMP     epilogue_done           ; 0x003D
                        JMP     epilogue_done           ; 0x003E
                        JMP     epilogue_done           ; 0x003F
