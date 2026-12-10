.org 0x0020
vec_table:
__SH_NOP:               JMP     epilogue_done           
__SH_CLEAR:             JMP     sh_clear                
__SH_COPY:              JMP     sh_copy                 
                        JMP     epilogue_done            
__SH_LAYERS:            JMP     sh_layers               
__SH_SPRITES:           JMP     sh_sprites              
__SH_TEXT:              JMP     sh_text                 
__SH_PARTICLES:         JMP     sh_particles            
__SH_CALC_PARALLAX:     JMP     sh_calc_parallax        
__SH_CALC_SHIFT_TABLE:  JMP     epilogue_done           
__SH_CALC_CAMERA:       JMP     epilogue_done           
__SH_BUILD_DRAW_LIST:   JMP     epilogue_done           
__SH_LINES:             JMP     sh_lines                
                        JMP     epilogue_done           
__SH_TRIANGLES:         JMP     sh_triangles            
                        JMP     epilogue_done           
__SH_TILEMAP:           JMP     sh_tilemap              
__SH_BITMAP:            JMP     sh_bitmap               
__SH_FLOOR:             JMP     sh_floor                
__SH_DBG_LINE:          JMP     sh_dbg_line             
__SH_COPY_LIST:         JMP     sh_copy_list            
__SH_MATH_SCALAR:       JMP     sh_math_scalar          
__SH_MATH_VEC3:         JMP     sh_math_vec3            
__SH_MATH_STREAM:       JMP     sh_math_stream          
__SH_SPRITES_KEY:       JMP     spr_pipe_key
__SH_SPRITES_OPAQUE:    JMP     spr_pipe_opaque
__SH_SPRITES_FLASH:     JMP     spr_pipe_flash
__SH_SPRITES_PAL:       JMP     spr_pipe_pal
__SH_TILEMAP_SCROLL:    JMP     sh_tilemap_scroll      
                        JMP     epilogue_done           
                        JMP     epilogue_done           
                        JMP     epilogue_done           
