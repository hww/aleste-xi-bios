#ifndef P3D_ABI_H
#define P3D_ABI_H

#include <stdint.h>

#pragma pack(push, 1)

typedef struct {
    uint16_t signature;     /* 0x5033 ('3P') */
    uint8_t  version;
    uint8_t  bank_id;
    uint8_t  dir_count;
    uint8_t  flags;
    uint16_t dir_offset;
    uint8_t  remap_tbl;
    uint8_t  blend_tbl;
    uint8_t  shaders_tbl;
    uint8_t  _r[5];
} BankHeader;

typedef struct {
    uint16_t kind;
    uint16_t flags;
    uint16_t count;
    uint16_t src_bank;
    uint16_t src_offset;
    uint16_t dst_bank;
    uint16_t dst_offset;
    uint16_t w;
    uint16_t h;
    uint16_t aux;
    uint16_t param0;
    uint16_t param1;
    uint16_t _reserved[4];
} TableDesc;

typedef struct {
    int16_t  min_x, max_x;
    int16_t  min_y, max_y;
    int16_t  cam_x, cam_y;
    uint8_t  cam_fx, cam_fy;
    uint8_t  flags;
    uint8_t  bg_color;
} Viewport;

typedef struct {
    int16_t  x, y;
    uint16_t frame;
    uint8_t  shader;
    uint8_t  arg;
} Sprite;

typedef struct {
    uint16_t offset;
    uint16_t stride;
    uint8_t  w, h;
    uint8_t  ax, ay;
} FrameDesc;

typedef struct {
    uint8_t  flags;
    uint8_t  shader;
    uint8_t  vp;
    uint8_t  map;
    uint8_t  shift_tbl;
    uint8_t  remap;
    uint8_t  blend;
    uint8_t  pal_base;
    uint16_t par_x, par_y;
    int16_t  scroll_x, scroll_y;
    uint8_t  kparam[16];
} Layer;

typedef struct {
    int16_t  x0, y0, x1, y1;
    uint16_t color, _pad;
} Line2D;

typedef struct {
    int16_t  x0, y0, x1, y1, x2, y2;
    uint16_t color, _pad;
} Tri2D;

typedef struct {
    uint8_t  table;
    uint8_t  viewport;
    uint16_t first;
    uint16_t count;
    uint16_t param;
    uint8_t  flags;
    uint8_t  fb_page;
    uint16_t table_page;
    uint16_t _r[2];
} GpuArgs;

/* Прямой пакет запуска в 0x0FE0 для sh_math_scalar (16 байт) */
typedef struct {
    uint16_t op;         /* +0: код операции (OP_SMUL, OP_SDIV, OP_SINCOS...) */
    int16_t  arg0;       /* +2: первый аргумент (или угол) */
    int16_t  arg1;       /* +4: второй аргумент */
    int16_t  arg2;       /* +6: третий аргумент (для MAC / CLAMP) */
    uint16_t dst_bank;   /* +8: банк памяти, куда положить результат */
    uint16_t dst_offset; /* +10: смещение в байтах (2 слова: res_lo, res_hi) */
    uint16_t _pad[2];    /* +12..15: выравнивание */
} ScalarMathArgs;

/* Прямой пакет запуска в 0x0FE0 для sh_math_vec3 (16 байт) */
typedef struct {
    uint16_t op;         /* +0: VEC_ROT3, VEC_DOT3, VEC_CROSS3, VEC_PROJ3... */
    uint16_t count;      /* +2: 1 вектор или N вершин подряд */
    uint16_t src_bank;   /* +4: банк входных векторов (ax, ay, az, aw, bx, by, bz, bw) */
    uint16_t src_offset; /* +6: смещение в байтах */
    uint16_t dst_bank;   /* +8: банк результата (rx, ry, rz, rw) */
    uint16_t dst_offset; /* +10: смещение в байтах */
    uint16_t param0;     /* +12: доп. параметр (например, дистанция камеры для проекции) */
    uint16_t _pad;
} Vec3MathArgs;

typedef struct {
    uint16_t op;         /* +0: код операции (OP_VEC_*) */
    uint16_t count;      /* +2: количество элементов N */
    uint16_t a_bank;     /* +4: поток A — банк */
    uint16_t a_offset;   /* +6: поток A — смещение в байтах */
    int16_t  a_stride;   /* +8: поток A — шаг в байтах (например, 2 или sizeof(Entity)) */
    uint16_t b_bank;     /* +10: поток B — банк */
    uint16_t b_offset;   /* +12: поток B — смещение в байтах */
    int16_t  b_stride;   /* +14: поток B — шаг в байтах */
    uint16_t c_bank;     /* +16: поток C — банк */
    uint16_t c_offset;   /* +18: поток C — смещение в байтах */
    int16_t  c_stride;   /* +20: поток C — шаг в байтах */
    uint16_t dst_bank;   /* +22: поток DST — банк */
    uint16_t dst_offset; /* +24: поток DST — смещение в байтах */
    int16_t  dst_stride; /* +26: поток DST — шаг в байтах */
    int16_t  scalar;     /* +28: скалярная константа (для VEC_SCALE / VEC_CLAMP min) */
    int16_t  scalar2;    /* +30: доп. скаляр (для VEC_CLAMP max / сдвига) */
} MathJob;

#pragma pack(pop)

#endif /* P3D_ABI_H */
