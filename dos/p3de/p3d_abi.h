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

/* Экземпляр спрайта на экране: 10 байт (5 слов) */
typedef struct {
    int16_t  x, y;       /* [0, 1] координаты экземпляра на экране */
    uint16_t frame_addr; /* [2] прямой адрес FrameDesc в словах (0 = выключен) */
    uint16_t shader;     /* [3] прямой 16-битный адрес шейдера в ROM */
    uint16_t arg;        /* [4] флаги флипа (биты 14..15) + параметр шейдера (биты 0..7) */
} Sprite;

/* Описание графики кадра: 12 байт (6 слов), без битовой распаковки */
typedef struct {
    uint16_t offset;     /* [0] прямой адрес пикселей в dst_bank (в байтах) */
    uint16_t stride;     /* [1] шаг строки в атласе (в байтах) */
    uint16_t w;          /* [2] ширина в пикселях */
    uint16_t h;          /* [3] высота в строках */
    int16_t  ax;         /* [4] anchor X */
    int16_t  ay;         /* [5] anchor Y */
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

/* Элемент роя частиц с общим ассетом: 6 байт (3 слова) */
typedef struct {
    int16_t  x, y;       /* [0, 1] координаты частицы */
    uint16_t arg;        /* [2] индивидуальный аргумент (флипы + цвет/палитра; 0xFFFF = выключена) */
} Particle;

/* Дескриптор блока для пакетного копирования SH_COPY_LIST: 8 байт (4 слова) */
typedef struct {
    uint8_t  src_bank;   /* банк-источник */
    uint8_t  dst_bank;   /* банк-приёмник */
    uint16_t src_offset; /* смещение источника (в байтах) */
    uint16_t dst_offset; /* смещение приёмника (в байтах) */
    uint16_t word_count; /* размер блока в 16-битных словах */
} CopyBlockDesc;

typedef struct {
    uint8_t  table;
    uint8_t  viewport;
    uint16_t first;
    uint16_t count;
    uint16_t param;
    uint8_t  flags;
    uint8_t  fb_page;
    uint16_t table_page;
    uint16_t fb_pitch;   /* ширина кадрового буфера в пикселях (0 = 320 по умолчанию) */
    uint16_t fb_fmt;     /* формат пикселей канала 1: 0 = 8 bpp (0x0100), 1 = 16 bpp (0x0000), 2 = 4 bpp (0x0200), 3 = 2 bpp (0x0300), 4 = 1 bpp (0x0400) */
} GpuArgs;


typedef struct {
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    GpuArgs  args;
} GpuShaderPacket;

/* Элемент таблицы строк для SH_FLOOR: 6 байт (3 слова) */
typedef struct {
    uint16_t u_left; /* начальный X на текстуре (0..127) */
    uint16_t v_row;  /* номер строки текстуры (0..63) */
    uint16_t du_dx;  /* шаг по X в формате Q8.8 */
} FloorRowDesc;

#ifndef __SDCC
#pragma pack(pop)
#endif

#endif
