#ifndef P3D_MATH_H
#define P3D_MATH_H

#include <stdint.h>

#pragma pack(push, 1)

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

#pragma pack(pop)

#endif /* P3D_MATH_H */
