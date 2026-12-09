; ============================================================================
; main.asm — Top-level firmware image for LX-GPU (Revision 7, Channels v2.1)
; ============================================================================
; Memory layout:
;   0x0000..0x001F  Shader Vector Table (vec_table.asm)
;   0x0020..        Core Dispatcher & Helpers (main_loop.asm, viewport.asm)
;   ...             Core Shaders (sh_clear.asm, sh_text.asm, sh_sprites.asm)
;   0x0FE0..0x0FFF  Reserved Packet Bootloader (bootloader.asm)
; ============================================================================

;.include "abi.inc"

.include "vec_table.asm"

.include "main_loop.asm"
.include "viewport.asm"
.include "math.inc"

.include "sh_clear.asm"
.include "sh_copy.asm"
.include "sh_copy_list.asm"
.include "sh_layers.asm"
.include "sh_sprites.asm"

.include "sh_text.asm"
.include "sh_particles.asm"
.include "sh_tilemap.asm"
.include "sh_bitmap.asm"
.include "sh_floor.asm"
.include "sh_blend_lut.asm"
.include "sh_dbg.asm"
.include "sh_calc_parallax.asm"
.include "sh_lines.asm"
.include "sh_triangles.asm"
.include "sh_math_scalar.asm"
.include "sh_math_vec3.asm"
.include "sh_math_stream.asm"

