// === FILE: p3d_abi.h ===
#ifndef P3D_ABI_H
#define P3D_ABI_H
#include <stdint.h>

#include "drivers/p3d_shaders.h"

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
    uint8_t  _r[21];  /* добиваем BankHeader до 32 байт (слово 0x0010 = начало Directory) */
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

#ifndef __SDCC
#pragma pack(pop)
#endif

#endif
