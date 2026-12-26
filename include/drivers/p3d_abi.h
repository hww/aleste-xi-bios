// === FILE: p3d_abi.h ===
#ifndef P3D_ABI_H
#define P3D_ABI_H

#include "gpu_vec.h"
#include <stdint.h>
#include "gfx2d.h"
#include "drivers/p3d_abi.h"


#ifndef __SDCC
#pragma pack(push, 1)
#endif

/* --- Векторы шейдеров (соответствуют таблице векторов в fw/vec_table.asm) --- */
#define SH_NOP _SH_NOP
#define SH_COPY_LIST _SH_COPY_LIST
#define SH_CLEAR _SH_CLEAR
#define SH_TEXT _SH_TEXT
#define SH_COPY _SH_COPY
#define SH_LAYERS _SH_LAYERS
#define SH_SPRITES _SH_SPRITES
#define SH_PARTICLES _SH_PARTICLES
#define SH_CALC_PARALLAX _SH_CALC_PARALLAX
#define SH_CALC_SHIFT_TABLE _SH_CALC_SHIFT_TABLE
#define SH_CALC_CAMERA _SH_CALC_CAMERA
#define SH_BUILD_DRAW_LIST _SH_BUILD_DRAW_LIST
#define SH_LINES _SH_LINES
#define SH_TRIANGLES _SH_TRIANGLES
#define SH_TILEMAP _SH_TILEMAP
#define SH_BITMAP _SH_BITMAP
#define SH_FLOOR _SH_FLOOR
#define SH_DBG_LINE _SH_DBG_LINE
#define SH_MATH_SCALAR _SH_MATH_SCALAR
#define SH_MATH_VEC3 _SH_MATH_VEC3
#define SH_MATH_STREAM _SH_MATH_STREAM
#define SH_SPRITES_KEY _SH_SPRITES_KEY
#define SH_SPRITES_OPAQUE _SH_SPRITES_OPAQUE
#define SH_SPRITES_FLASH _SH_SPRITES_FLASH
#define SH_SPRITES_PAL _SH_SPRITES_PAL
#define SH_TILEMAP_SCROLL _SH_TILEMAP_SCROLL

/* --- Типы таблиц директории сцены (TableDesc.kind) ---
 * Примечание: в структурах ABI использовать uint16_t, т.к. SDCC сжимает enum
 * до 1 байта, если значения не превышают 255. */
typedef enum {
  TBL_VIEWPORTS = 1,
  TBL_LAYERS = 2,
  TBL_SPRITES = 3,
  TBL_FRAMES = 4,
  TBL_TILEMAP = 5,
  TBL_BITMAP = 6,
  TBL_SHIFTS = 7,
  TBL_TEXT = 8,
  TBL_FONT = 9,
  TBL_REMAP = 10,
  TBL_BLEND = 11,
  TBL_PALETTE = 12,
  TBL_SHADERS = 13,
  TBL_PARTICLES = 14,
  TBL_USER_BASE = 128 /* design-level: user-defined table kinds start here */
} P3dTableKind;

/* --- Форматы пикселей кадрового буфера (GpuClientArgs.fb_fmt) --- */
typedef enum {
  P3D_FB_FMT_8BPP = 0,
  P3D_FB_FMT_16BPP = 1,
  P3D_FB_FMT_4BPP = 2,
  P3D_FB_FMT_2BPP = 3,
  P3D_FB_FMT_1BPP = 4
} P3dFbFormat;

/* deprecated aliases */
#define FB_FMT_8BPP  P3D_FB_FMT_8BPP
#define FB_FMT_16BPP P3D_FB_FMT_16BPP
#define FB_FMT_4BPP  P3D_FB_FMT_4BPP
#define FB_FMT_2BPP  P3D_FB_FMT_2BPP
#define FB_FMT_1BPP  P3D_FB_FMT_1BPP

/* --- Флаги Layer.flags и GpuClientArgs.flags (R4 в шейдерах) --- */
#define P3D_LAYER_FLAG_ACTIVE              0x01u /* слой/элемент активен */
#define P3D_LAYER_FLAG_OPAQUE              0x02u /* 1 = непрозрачный вывод, 0 = ключ цвета 0 */
#define P3D_LAYER_FLAG_WRAP_X              0x04u /* зацикливание (тайлинг) по X (bitmap, tilemap) */
#define P3D_LAYER_FLAG_WRAP_Y              0x08u /* зацикливание (тайлинг) по Y (bitmap, tilemap) */
#define P3D_LAYER_FLAG_TM_SCROLL_VERT      0x20u /* sh_tilemap_scroll: 1 = поколоночный Y-скролл, 0 = построчный X-скролл */
#define P3D_LAYER_FLAG_TM_SCROLL_PER_LINE  0x40u /* sh_tilemap_scroll (X): 1 = сдвиг на каждую строку, 0 = на 8 строк */
#define P3D_LAYER_FLAG_TM_PASS_HIGH        0x80u /* sh_tilemap: 1 = проход переднего плана (P3D_TILE_FLAG_PRIO), 0 = фон */

/* deprecated aliases */
#define LAYER_ENABLE      P3D_LAYER_FLAG_ACTIVE
#define LAYER_OPAQUE      P3D_LAYER_FLAG_OPAQUE
#define LAYER_WRAP_X      P3D_LAYER_FLAG_WRAP_X
#define LAYER_WRAP_Y      P3D_LAYER_FLAG_WRAP_Y
#define TM_SCROLL_VERT    P3D_LAYER_FLAG_TM_SCROLL_VERT
#define TM_SCROLL_PER_LINE P3D_LAYER_FLAG_TM_SCROLL_PER_LINE
#define TM_PASS_HIGH      P3D_LAYER_FLAG_TM_PASS_HIGH

/* --- Специальное значение отсутствующей таблицы сдвигов (Layer.shift_tbl) --- */
#define P3D_SHIFT_TBL_NONE 0xFFu
#define SHIFT_TBL_NONE     P3D_SHIFT_TBL_NONE /* deprecated */

/* --- Флаги и упаковка слова ячейки тайлмапа (TBL_TILEMAP, sh_tilemap.asm) ---
 * Биты 0/1 (FLIP_X/FLIP_Y) — design-level, в текущей прошивке не реализованы. */
#define P3D_TILE_FLAG_PRIO   0x0004u /* приоритет тайла (передний план, сравнивается с P3D_LAYER_FLAG_TM_PASS_HIGH) */
#define P3D_TILE_FLAG_OPAQUE 0x0008u /* индивидуальная непрозрачность тайла (перекрывается P3D_LAYER_FLAG_OPAQUE) */

/* deprecated aliases */
#define TILE_FLAG_HIGH     P3D_TILE_FLAG_PRIO
#define TILE_FLAG_OPAQUE   P3D_TILE_FLAG_OPAQUE

/* Упаковка размера тайла в TableDesc.param0 для TBL_TILEMAP
 * (младший ниббл = log2(w), старший = log2(h)) */
#define P3D_TM_TILE_W_LOG2_MASK  0x000Fu
#define P3D_TM_TILE_H_LOG2_SHIFT 4
#define P3D_TM_TILE_SIZE_PACK(log2_w, log2_h) \
  ((uint16_t)(((log2_w) & 0x0Fu) | (((log2_h) & 0x0Fu) << 4)))

/* deprecated aliases */
#define TM_TILE_W_LOG2_MASK  P3D_TM_TILE_W_LOG2_MASK
#define TM_TILE_H_LOG2_SHIFT P3D_TM_TILE_H_LOG2_SHIFT
#define TM_TILE_SIZE_PACK    P3D_TM_TILE_SIZE_PACK

/* --- Флаги и поля Sprite.arg / Particle.arg (sh_sprites.asm, sh_particles.asm) ---
 * Particle.arg использует ту же раскладку, что Sprite.arg, плюс
 * P3D_PARTICLE_ARG_INACTIVE = 0xFFFF для пропуска неактивной частицы. */
#define P3D_SPR_ARG_PAL_MASK 0x00FFu /* цвет заливки (FLASH) или базовое смещение палитры (PAL) */
#define P3D_SPR_ARG_FLIP_X   0x4000u /* отражение по горизонтали */
#define P3D_SPR_ARG_FLIP_Y   0x8000u /* отражение по вертикали */
#define P3D_PARTICLE_ARG_INACTIVE 0xFFFFu

/* deprecated aliases */
#define SPR_PAL_MASK  P3D_SPR_ARG_PAL_MASK
#define SPR_FLIP_X    P3D_SPR_ARG_FLIP_X
#define SPR_FLIP_Y    P3D_SPR_ARG_FLIP_Y
#define PART_INACTIVE P3D_PARTICLE_ARG_INACTIVE

/* --- Флаги Line2D.color и Tri2D.color (sh_lines.asm, sh_triangles.asm) --- */
#define P3D_PRIM_COLOR_MASK 0x7FFFu /* маска индекса цвета */
#define P3D_PRIM_HIDDEN     0x8000u /* если бит установлен — примитив пропускается */

/* deprecated aliases */
#define PRIM_COLOR_MASK P3D_PRIM_COLOR_MASK
#define PRIM_HIDDEN     P3D_PRIM_HIDDEN

/* --- Флаги TableDesc.flags для TBL_TEXT и упаковка ячейки текста (sh_text.asm) --- */
#define P3D_TEXT_FLAG_TRANSPARENT_BG 0x0001u /* 1 = прозрачный фон глифа, 0 = заливка цветом фона */
#define P3D_TEXT_CHAR_MASK 0x00FFu
#define P3D_TEXT_BG_SHIFT  8
#define P3D_TEXT_BG_MASK   0x0F00u
#define P3D_TEXT_FG_SHIFT  12
#define P3D_TEXT_FG_MASK   0xF000u
#define P3D_TEXT_CELL_PACK(ch, fg, bg) \
  ((uint16_t)(((ch) & 0xFFu) | (((bg) & 0x0Fu) << 8) | (((fg) & 0x0Fu) << 12)))

/* deprecated aliases */
#define TEXT_TRANSPARENT_BG P3D_TEXT_FLAG_TRANSPARENT_BG
#define TEXT_CHAR_MASK      P3D_TEXT_CHAR_MASK
#define TEXT_BG_SHIFT       P3D_TEXT_BG_SHIFT
#define TEXT_BG_MASK        P3D_TEXT_BG_MASK
#define TEXT_FG_SHIFT       P3D_TEXT_FG_SHIFT
#define TEXT_FG_MASK        P3D_TEXT_FG_MASK
#define TEXT_CELL_PACK      P3D_TEXT_CELL_PACK

/* --- Базовые структуры сцены и дескрипторов --- */

typedef struct {
  uint16_t signature;
  uint8_t version;
  uint8_t bank_id;
  uint8_t dir_count;
  uint8_t flags; /* b0: contains a shader pack */
  uint16_t dir_offset; /* default 0x0020 */
  uint8_t remap_tbl;   /* directory index of active REMAP table (0xFF = none) */
  uint8_t blend_tbl;   /* directory index of active BLEND table (0xFF = none) */
  uint8_t shaders_tbl; /* directory index of default SHADERS table (0xFF = none) */
  uint8_t _r[21];      /* добиваем BankHeader до 32 байт (слово 0x0010 = начало Directory) */
} BankHeader;

typedef struct {
  uint16_t kind;       /* P3dTableKind */
  uint16_t flags;      /* TBL_TEXT: P3D_TEXT_FLAG_TRANSPARENT_BG */
  uint16_t count;      /* количество элементов в таблице */
  uint16_t src_bank;   /* банк данных таблицы */
  uint16_t src_offset; /* байтовое смещение данных в src_bank */
  uint16_t dst_bank;   /* банк пикселей (TBL_TILEMAP, TBL_PARTICLES) */
  uint16_t dst_offset; /* байтовое смещение в dst_bank */
  uint16_t w;          /* ширина (в пикселях, тайлах или символах) */
  uint16_t h;          /* высота (в пикселях, тайлах или строках) */
  uint16_t aux;        /* TBL_TEXT: индекс TBL_FONT; TBL_PARTICLES: байт. смещение FrameDesc */
  uint16_t param0;     /* TBL_TILEMAP: P3D_TM_TILE_SIZE_PACK; TBL_TEXT: pal_base; TBL_FONT: first_char */
  uint16_t param1;     /* TBL_TILEMAP: битовая маска индекса тайла */
  uint16_t _reserved[4];
} TableDesc;

typedef struct {
  int16_t min_x, max_x;
  int16_t min_y, max_y;
  int16_t cam_x, cam_y;
  uint8_t cam_fx, cam_fy;
  uint8_t flags;    /* design-level: не используется в текущей прошивке (fw/viewport.asm) */
  uint8_t bg_color;
} Viewport;

typedef struct {
  int16_t x, y;
  uint16_t frame_addr; /* словный адрес FrameDesc в банке спрайтов */
  uint16_t shader;     /* полный 16-битный адрес вектора SH_SPRITES_* (0x0037..0x003A) */
  uint16_t arg;        /* P3D_SPR_ARG_FLIP_X | P3D_SPR_ARG_FLIP_Y | (color/pal & P3D_SPR_ARG_PAL_MASK) */
} Sprite;

typedef struct {
  uint16_t offset;
  uint16_t stride;
  uint16_t w;
  uint16_t h;
  int16_t ax;
  int16_t ay;
} FrameDesc;

typedef struct {
  uint8_t flags;     /* P3D_LAYER_FLAG_* | P3D_LAYER_FLAG_TM_* (см. p3d_layer_flags) */
  uint8_t shader;    /* младший байт адреса вектора: SH_TILEMAP & 0xFF = 0x30, без вычитания 0x20; полный адрес = 0x00 | shader */
  uint8_t vp;        /* индекс Viewport */
  uint8_t map;       /* индекс таблицы данных (TBL_TILEMAP / TBL_BITMAP / и т.д.) */
  uint8_t shift_tbl; /* индекс таблицы сдвигов TBL_SHIFTS или P3D_SHIFT_TBL_NONE (0xFF) */
  uint8_t remap;
  uint8_t blend;
  uint8_t pal_base;
  uint16_t par_x, par_y; /* коэффициенты параллакса Q8.8 */
  int16_t scroll_x, scroll_y;
  uint8_t kparam[16];
} Layer;

typedef struct {
  int16_t x0, y0, x1, y1;
  uint16_t color; /* цвет | P3D_PRIM_HIDDEN */
  uint16_t _pad;
} Line2D;

typedef struct {
  int16_t x0, y0, x1, y1, x2, y2;
  uint16_t color; /* цвет | P3D_PRIM_HIDDEN */
  uint16_t _pad;
} Tri2D;

typedef struct {
  int16_t x, y;
} Particle2D;

typedef struct {
  int16_t x, y;
  uint16_t arg; /* та же раскладка, что Sprite.arg, плюс P3D_PARTICLE_ARG_INACTIVE = 0xFFFF */
} Particle;

typedef struct {
  uint8_t src_bank;
  uint8_t dst_bank;
  uint16_t src_offset;
  uint16_t dst_offset;
  uint16_t word_count;
} CopyBlockDesc;

typedef struct {
  uint16_t u_left;
  uint16_t v_row;
  uint16_t du_dx;
} FloorRowDesc;

/* --- Аргументы вызова шейдеров (ROM 0x0FE0..0x0FEB, словные адреса) --- */

/* Клиентский блок вызова (16 байт = 8 слов, ROM 0x0FE0..0x0FE7) */
typedef struct {
  uint8_t table;    /* индекс таблицы в директории */
  uint8_t viewport; /* индекс Viewport */
  uint16_t first;   /* начальный индекс элемента */
  uint16_t count;   /* количество элементов */
  uint16_t param;   /* старший байт = индекс таблицы данных (map); младший байт = индекс вьюпорта (при вызове из sh_layers) */
  uint8_t flags;    /* та же маска, что Layer.flags (p3d_layer_flags); shift_tbl — в Layer.shift_tbl, при прямом вызове sh_bitmap/sh_floor/sh_tilemap_scroll не инициализируется */
  uint8_t _r0;
  uint16_t _r1;
  uint16_t fb_pitch; /* шаг строки / ширина буфера в пикселях (0 = 320) */
  uint16_t fb_fmt;   /* P3dFbFormat: 0 = 8 bpp, 1 = 16 bpp, 2..4 = 4/2/1 bpp */
} GpuClientArgs;

/* Системный блок вызова (8 байт = 4 слова, ROM 0x0FE8..0x0FEB, заполняется Screen Manager) */
typedef struct {
  uint8_t fb_page;    /* первый банк заднего буфера */
  uint8_t table_page; /* банк таблиц сцены */
  uint8_t screen;     /* идентификатор экрана */
  uint8_t flags;      /* design-level: не используется в текущей прошивке */
  int16_t org_x;      /* смещение области по X */
  int16_t org_y;      /* смещение области по Y */
} SysArgs;

/* Полный блок аргументов вызова шейдера (24 байта = 12 слов, ROM 0x0FE0..0x0FEB) */
typedef struct {
  uint8_t table;
  uint8_t viewport;
  uint16_t first;
  uint16_t count;
  uint16_t param;
  uint8_t flags;
  uint8_t _r0;
  uint16_t _r1;
  uint16_t fb_pitch;
  uint16_t fb_fmt; /* P3dFbFormat */
  /* Системный блок (SysArgs, 8 байт): */
  uint8_t fb_page;
  uint8_t table_page;
  uint8_t screen;
  uint8_t sys_flags;
  int16_t org_x;
  int16_t org_y;
} GpuArgs;

/* Дескриптор прошивки GPU (18 байт, раздел 4.7 спецификации драйвера GPU) */
typedef struct {
  uint16_t signature;   /* 0x5033 ('P3') */
  uint16_t abi_version; /* (major << 8) | minor */
  uint16_t load_limit;  /* первый адрес инструкций, который нельзя перезаписывать */
  uint16_t vec_base;    /* адрес инструкции вектора 0 (0x0020) */
  uint16_t args_addr;   /* адрес загрузки аргументов (0x0FE0) */
  uint16_t args_max;    /* максимальная длина аргументов в словах (12 слов = 24 байта) */
  uint16_t image_off;   /* смещение пакета прошивки в image_bank */
  uint8_t vec_count;    /* общее число векторов в таблице */
  uint8_t user_first;   /* первый вектор, доступный приложениям (2: после NOP и COPY_LIST) */
  uint8_t image_bank;   /* банк пакета прошивки */
  uint8_t _r;
} GpuFwDesc;

typedef struct {
  uint16_t load_words;
  uint16_t load_addr;
  uint16_t entry_addr;
  GpuArgs args;
} GpuShaderPacket;

typedef struct {
  BankHeader hdr;
  TableDesc dir;
  Viewport vp;
} P3dSceneBlock;

/* --- Опкоды и структуры математических шейдеров (SH_MATH_SCALAR / VEC3 / STREAM) --- */
typedef enum {
  P3D_OP_SCALAR_ADD = 0,
  P3D_OP_SCALAR_SUB,
  P3D_OP_SCALAR_SMUL32,
  P3D_OP_SCALAR_UMUL32,
  P3D_OP_SCALAR_SDIV16,
  P3D_OP_SCALAR_UDIV16,
  P3D_OP_SCALAR_FDIV16,
  P3D_OP_SCALAR_FIX8_MUL,
  P3D_OP_SCALAR_SMAC32,
  P3D_OP_SCALAR_ABS16,
  P3D_OP_SCALAR_CLAMP16,
  P3D_OP_SCALAR_SINCOS
} P3dScalarOp;

typedef enum {
  P3D_OP_VEC3_ADD = 0,
  P3D_OP_VEC3_SUB,
  P3D_OP_VEC3_SCALE,
  P3D_OP_VEC3_DOT,
  P3D_OP_VEC3_CROSS,
  P3D_OP_VEC3_LEN2,
  P3D_OP_VEC3_SINCOS,
  P3D_OP_VEC3_ROT3
} P3dVec3Op;

typedef enum {
  P3D_OP_STREAM_ADD = 0,
  P3D_OP_STREAM_SUB,
  P3D_OP_STREAM_MUL_Q8,
  P3D_OP_STREAM_MUL_LO,
  P3D_OP_STREAM_DIV,
  P3D_OP_STREAM_SCALE,
  P3D_OP_STREAM_MAC,
  P3D_OP_STREAM_ABS,
  P3D_OP_STREAM_CLAMP,
  P3D_OP_STREAM_DOT,
  P3D_OP_STREAM_DIST2
} P3dStreamOp;

/* deprecated aliases for math opcodes */
#define OP_SCALAR_ADD     P3D_OP_SCALAR_ADD
#define OP_SCALAR_SUB     P3D_OP_SCALAR_SUB
#define OP_SCALAR_SMUL32  P3D_OP_SCALAR_SMUL32
#define OP_SCALAR_UMUL32  P3D_OP_SCALAR_UMUL32
#define OP_SCALAR_SDIV16  P3D_OP_SCALAR_SDIV16
#define OP_SCALAR_UDIV16  P3D_OP_SCALAR_UDIV16
#define OP_SCALAR_FDIV16  P3D_OP_SCALAR_FDIV16
#define OP_SCALAR_FIX8_MUL P3D_OP_SCALAR_FIX8_MUL
#define OP_SCALAR_SMAC32  P3D_OP_SCALAR_SMAC32
#define OP_SCALAR_ABS16   P3D_OP_SCALAR_ABS16
#define OP_SCALAR_CLAMP16 P3D_OP_SCALAR_CLAMP16
#define OP_SCALAR_SINCOS  P3D_OP_SCALAR_SINCOS
#define OP_VEC3_ADD       P3D_OP_VEC3_ADD
#define OP_VEC3_SUB       P3D_OP_VEC3_SUB
#define OP_VEC3_SCALE     P3D_OP_VEC3_SCALE
#define OP_VEC3_DOT       P3D_OP_VEC3_DOT
#define OP_VEC3_CROSS     P3D_OP_VEC3_CROSS
#define OP_VEC3_LEN2      P3D_OP_VEC3_LEN2
#define OP_VEC3_SINCOS    P3D_OP_VEC3_SINCOS
#define OP_VEC3_ROT3      P3D_OP_VEC3_ROT3
#define OP_STREAM_ADD     P3D_OP_STREAM_ADD
#define OP_STREAM_SUB     P3D_OP_STREAM_SUB
#define OP_STREAM_MUL_Q8  P3D_OP_STREAM_MUL_Q8
#define OP_STREAM_MUL_LO  P3D_OP_STREAM_MUL_LO
#define OP_STREAM_DIV     P3D_OP_STREAM_DIV
#define OP_STREAM_SCALE   P3D_OP_STREAM_SCALE
#define OP_STREAM_MAC     P3D_OP_STREAM_MAC
#define OP_STREAM_ABS     P3D_OP_STREAM_ABS
#define OP_STREAM_CLAMP   P3D_OP_STREAM_CLAMP
#define OP_STREAM_DOT     P3D_OP_STREAM_DOT
#define OP_STREAM_DIST2   P3D_OP_STREAM_DIST2

typedef struct {
  uint16_t op; /* P3dScalarOp */
  int16_t arg0;
  int16_t arg1;
  int16_t arg2;
  uint16_t dst_bank;
  uint16_t dst_offset;
  uint16_t _r0;
  uint16_t _r1;
} ScalarMathArgs;

typedef struct {
  uint16_t op; /* P3dVec3Op */
  uint16_t count;
  uint16_t src_bank;
  uint16_t src_offset;
  uint16_t dst_bank;
  uint16_t dst_offset;
  uint16_t _r0;
  uint16_t _r1;
} Vec3MathArgs;

typedef struct {
  int16_t ax, ay, az, aw;
  int16_t bx, by, bz, bw;
} Vec3Pair;

typedef struct {
  int16_t rx, ry, rz, rw;
} Vec3Out;

typedef struct {
  uint16_t job_bank;
  uint16_t job_offset;
  uint16_t _r[6];
} StreamMathArgs;

typedef struct {
  uint16_t op; /* P3dStreamOp */
  uint16_t count;
  uint16_t a_bank, a_offset, a_stride;
  uint16_t b_bank, b_offset, b_stride;
  uint16_t c_bank, c_offset, c_stride;
  uint16_t dst_bank, dst_offset, dst_stride;
  int16_t scalar;
  int16_t scalar2;
} MathJob;

void gpu_bind_surface(GpuClientArgs *args, const surface_t *s);

#ifndef __SDCC
#pragma pack(pop)
#endif

#endif /* P3D_ABI_H */