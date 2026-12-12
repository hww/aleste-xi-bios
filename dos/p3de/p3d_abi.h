// === FILE: p3d_abi.h ===
#ifndef P3D_ABI_H
#define P3D_ABI_H
#include <stdint.h>

#ifndef __SDCC
#pragma pack(push, 1)
#endif

/* Флаги в старших битах Sprite.arg */
#define SPR_FLIP_X  0x4000u
#define SPR_FLIP_Y  0x8000u

typedef struct {
    uint16_t signature;     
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
    uint16_t frame_addr;
    uint16_t shader;
    uint16_t arg;
} Sprite;

typedef struct {
    uint16_t offset;
    uint16_t stride;
    uint16_t w;
    uint16_t h;
    int16_t  ax;
    int16_t  ay;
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
    int16_t  x, y;
} Particle2D;

typedef struct {
    int16_t  x, y;
    uint16_t arg;
} Particle;

typedef struct {
    uint8_t  src_bank;
    uint8_t  dst_bank;
    uint16_t src_offset;
    uint16_t dst_offset;
    uint16_t word_count;
} CopyBlockDesc;

typedef struct {
    uint16_t u_left;
    uint16_t v_row;
    uint16_t du_dx;
} FloorRowDesc;

/* Клиентский блок вызова (16 байт = 8 слов, ROM 0x0FE0..0x0FE7) */
typedef struct {
    uint8_t  table;
    uint8_t  viewport;
    uint16_t first;
    uint16_t count;
    uint16_t param;
    uint8_t  flags;
    uint8_t  _r0;
    uint16_t _r1;
    uint16_t fb_pitch;   /* ширина кадрового буфера (0 = 320) */
    uint16_t fb_fmt;     /* формат пикселей: 0 = 8 bpp, 1 = 16 bpp, 2..4 = 4/2/1 bpp */
} GpuClientArgs;

/* Системный блок вызова (8 байт = 4 слова, ROM 0x0FE8..0x0FEB, заполняется Screen Manager) */
typedef struct {
    uint8_t  fb_page;    /* первый банк заднего буфера */
    uint8_t  table_page; /* банк таблиц сцены */
    uint8_t  screen;     /* идентификатор экрана */
    uint8_t  flags;      /* системные флаги */
    int16_t  org_x;      /* смещение области по X (0 в v1) */
    int16_t  org_y;      /* смещение области по Y (0 в v1) */
} SysArgs;

/* Полный блок аргументов вызова шейдера (24 байта = 12 слов) */
typedef struct {
    uint8_t  table;
    uint8_t  viewport;
    uint16_t first;
    uint16_t count;
    uint16_t param;
    uint8_t  flags;
    uint8_t  _r0;
    uint16_t _r1;
    uint16_t fb_pitch;
    uint16_t fb_fmt;
    /* Системный блок (SysArgs, 8 байт): */
    uint8_t  fb_page;
    uint8_t  table_page;
    uint8_t  screen;
    uint8_t  sys_flags;
    int16_t  org_x;
    int16_t  org_y;
} GpuArgs;

/* Дескриптор прошивки GPU (18 байт, раздел 4.7 спецификации драйвера GPU) */
typedef struct {
    uint16_t signature;   /* 0x5033 ('P3') */
    uint16_t abi_version; /* (major << 8) | minor */
    uint16_t load_limit;  /* первый адрес инструкций, который нельзя перезаписывать */
    uint16_t vec_base;    /* адрес инструкции вектора 0 (0x0020) */
    uint16_t args_addr;   /* адрес загрузки аргументов (0x0FE0) */
    uint16_t args_max;    /* максимальная длина аргументов в словах (12) */
    uint16_t image_off;   /* смещение пакета прошивки в image_bank */
    uint8_t  vec_count;   /* общее число векторов в таблице */
    uint8_t  user_first;  /* первый вектор, доступный приложениям (2: после NOP и COPY_LIST) */
    uint8_t  image_bank;  /* банк пакета прошивки */
    uint8_t  _r;
} GpuFwDesc;

typedef struct {
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    GpuArgs  args;
} GpuShaderPacket;

/* Вынести в общий заголовок ABI (например, include/drivers/gpu_abi.h) */
typedef struct {
    BankHeader hdr;
    TableDesc  dir;
    Viewport   vp;
} P3dSceneBlock;


/* Коды операций SH_MATH_SCALAR */
enum {
    OP_SCALAR_ADD       = 0,  /* arg0 + arg1 */
    OP_SCALAR_SUB       = 1,  /* arg0 - arg1 */
    OP_SCALAR_SMUL32    = 2,  /* (int32_t)arg0 * arg1 -> lo, hi */
    OP_SCALAR_UMUL32    = 3,  /* (uint32_t)arg0 * arg1 -> lo, hi */
    OP_SCALAR_SDIV16    = 4,  /* arg0 / arg1 -> q, rem */
    OP_SCALAR_UDIV16    = 5,  /* (uint16_t)arg0 / arg1 -> q, rem */
    OP_SCALAR_FDIV16    = 6,  /* ((uint32_t)arg0 << 16) / arg1 -> frac, rem */
    OP_SCALAR_FIX8_MUL  = 7,  /* (arg0 * arg1) >> 8 */
    OP_SCALAR_SMAC32    = 8,  /* (int32_t)arg0 * arg1 + arg2 -> lo, hi */
    OP_SCALAR_ABS16     = 9,  /* |arg0| */
    OP_SCALAR_CLAMP16   = 10, /* clamp(arg0, arg1, arg2) */
    OP_SCALAR_SINCOS    = 11  /* arg0 (0..255) -> sin, cos (Q8.8) */
};

/* Пакет запуска SH_MATH_SCALAR в 0x0FE0 (16 байт) */
typedef struct {
    uint16_t op;
    int16_t  arg0;
    int16_t  arg1;
    int16_t  arg2;
    uint16_t dst_bank;
    uint16_t dst_offset;
    uint16_t _pad[2];
} ScalarMathArgs;

/* Коды операций SH_MATH_VEC3 */
enum {
    OP_VEC3_ADD    = 0,
    OP_VEC3_SUB    = 1,
    OP_VEC3_SCALE  = 2, /* A * bx >> 8 */
    OP_VEC3_DOT    = 3, /* A . B -> int32 (rx=lo, ry=hi) */
    OP_VEC3_CROSS  = 4, /* A x B >> 8 */
    OP_VEC3_LEN2   = 5, /* |A|^2 -> uint32 (rx=lo, ry=hi) */
    OP_VEC3_SINCOS = 6, /* ax -> sin, cos, -sin, 0 */
    OP_VEC3_ROT3   = 7  /* rotate A=(ax,ay,az) by Euler B=(bx,by,bz) */
};

/* Входной элемент SH_MATH_VEC3 (16 байт) */
typedef struct {
    int16_t ax, ay, az, aw;
    int16_t bx, by, bz, bw;
} Vec3Pair;

/* Выходной элемент SH_MATH_VEC3 (8 байт) */
typedef struct {
    int16_t rx, ry, rz, rw;
} Vec3Out;

/* Пакет запуска SH_MATH_VEC3 в 0x0FE0 (16 байт) */
typedef struct {
    uint16_t op;
    uint16_t count;
    uint16_t src_bank;
    uint16_t src_offset;
    uint16_t dst_bank;
    uint16_t dst_offset;
    uint16_t _pad[2];
} Vec3MathArgs;

/* Коды операций SH_MATH_STREAM */
enum {
    OP_STREAM_ADD    = 0,
    OP_STREAM_SUB    = 1,
    OP_STREAM_MUL_Q8 = 2,
    OP_STREAM_MUL_LO = 3,
    OP_STREAM_DIV    = 4,
    OP_STREAM_SCALE  = 5,
    OP_STREAM_MAC    = 6,
    OP_STREAM_ABS    = 7,
    OP_STREAM_CLAMP  = 8,
    OP_STREAM_DOT    = 9,
    OP_STREAM_DIST2  = 10
};

/* Дескриптор массовой задачи SH_MATH_STREAM в RAM (32 байта) */
typedef struct {
    uint16_t op;
    uint16_t count;
    uint16_t a_bank;
    uint16_t a_offset;
    int16_t  a_stride;
    uint16_t b_bank;
    uint16_t b_offset;
    int16_t  b_stride;
    uint16_t c_bank;
    uint16_t c_offset;
    int16_t  c_stride;
    uint16_t dst_bank;
    uint16_t dst_offset;
    int16_t  dst_stride;
    int16_t  scalar;
    int16_t  scalar2;
} MathJob;

/* Пакет запуска SH_MATH_STREAM в 0x0FE0 (16 байт) */
typedef struct {
    uint16_t job_bank;
    uint16_t job_offset;
    uint16_t _pad[6];
} StreamMathArgs;

/* Универсальный пакет запуска математических шейдеров (6 байт заголовок + 16 байт args -> 0x0FE0) */
typedef struct {
    uint16_t load_words; /* всегда 8 слов (16 байт) */
    uint16_t load_addr;  /* всегда 0x0FE0 */
    uint16_t entry_addr; /* SH_MATH_SCALAR / SH_MATH_VEC3 / SH_MATH_STREAM */
    union {
        ScalarMathArgs scalar;
        Vec3MathArgs   vec3;
        StreamMathArgs stream;
    } args;
} MathGpuPacket;


#ifndef __SDCC
#pragma pack(pop)
#endif

#endif
