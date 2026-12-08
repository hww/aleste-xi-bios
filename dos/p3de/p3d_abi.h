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

#pragma pack(pop)

#endif /* P3D_ABI_H */
