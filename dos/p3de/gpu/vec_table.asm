; ============================================================================
; vec_table.asm — Shader Vector Table (0x0000..0x001F)
; Direct jump-only target for loader packet {0, shader_id}
; ============================================================================
.org 0x0020

vec_table:
        JMP     bootloader              ; ID 0: hardware reset / packet loader
        JMP     sh_clear                ; ID 1: CLEAR
        JMP     sh_copy                 ; ID 2: COPY
        JMP     sh_blend_lut            ; ID 3: BUILD_BLEND_LUT
        JMP     sh_layers               ; ID 4: LAYERS
        JMP     sh_sprites              ; ID 5: SPRITES
        JMP     sh_text                 ; ID 6: TEXT
        JMP     sh_particles            ; ID 7: PARTICLES (extension)
        JMP     epilogue_done           ; ID 8: CALC_PARALLAX (reserved)
        JMP     epilogue_done           ; ID 9: CALC_SHIFT_TABLE (reserved)
        JMP     epilogue_done           ; ID 10: CALC_CAMERA (reserved)
        JMP     epilogue_done           ; ID 11: BUILD_DRAW_LIST (reserved)
        JMP     epilogue_done           ; ID 12: reserved
        JMP     epilogue_done           ; ID 13: reserved
        JMP     epilogue_done           ; ID 14: reserved
        JMP     epilogue_done           ; ID 15: reserved
        JMP     sh_tilemap              ; ID 16: TILEMAP (layer shader, called by sh_layers)
        JMP     sh_bitmap               ; ID 17: BITMAP (layer shader, called by sh_layers)
        JMP     sh_floor                ; ID 18: FLOOR / Mode 7 (layer shader, called by sh_layers)
        JMP     epilogue_done           ; ID 19..31: reserved / user shaders
        JMP     epilogue_done           ; ID 20
        JMP     epilogue_done           ; ID 21
        JMP     epilogue_done           ; ID 22
        JMP     epilogue_done           ; ID 23
        JMP     epilogue_done           ; ID 24
        JMP     epilogue_done           ; ID 25
        JMP     epilogue_done           ; ID 26
        JMP     epilogue_done           ; ID 27
        JMP     epilogue_done           ; ID 28
        JMP     epilogue_done           ; ID 29
        JMP     epilogue_done           ; ID 30
        JMP     epilogue_done           ; ID 31
