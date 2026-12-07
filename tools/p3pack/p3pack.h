#ifndef P3PACK_H
#define P3PACK_H

#include <stdint.h>
#include <stddef.h>
#include "depts/cJSON.h"

#define BANK_SIZE       65536
#define CTRL_PAGE_LIMIT 0x4000  /* 16 KB Control Page */
#define MAX_DIR_ENTRIES 64
#define MAX_DEPS        256
#define MAX_SYMBOLS     512

/* TableKind IDs (совпадает с p3d.inc) */
enum {
    TBL_VIEWPORTS = 1,
    TBL_LAYERS    = 2,
    TBL_SPRITES   = 3,
    TBL_FRAMES    = 4,
    TBL_TILEMAP   = 5,
    TBL_BITMAP    = 6,
    TBL_SHIFTS    = 7,
    TBL_TEXT      = 8,
    TBL_FONT      = 9,
    TBL_REMAP     = 10,
    TBL_BLEND     = 11,
    TBL_PALETTE   = 12,
    TBL_SHADERS   = 13,
    TBL_PARTICLES = 14
};

#pragma pack(push, 1)

typedef struct {
    uint16_t signature;     /* 0x5033 ("P3") */
    uint8_t  version;       /* 7 */
    uint8_t  bank_id;
    uint8_t  dir_count;
    uint8_t  flags;
    uint16_t dir_offset;    /* 0x0020 */
    uint8_t  remap_tbl;     /* 0xFF = none */
    uint8_t  blend_tbl;     /* 0xFF = none */
    uint8_t  shaders_tbl;   /* 0xFF = none */
    uint8_t  _r[5];
} BankHeader;               /* 16 bytes */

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
} TableDesc;                /* 32 bytes (актуальный формат из p3dtest.c / gpu) */

typedef struct {
    int16_t  min_x, max_x;
    int16_t  min_y, max_y;
    int16_t  cam_x, cam_y;
    uint8_t  cam_fx, cam_fy;
    uint8_t  flags;
    uint8_t  bg_color;
} Viewport;                 /* 16 bytes */

typedef struct {
    int16_t  x, y;
    uint16_t frame;
    uint8_t  shader;
    uint8_t  arg;
} Sprite;                   /* 8 bytes */

typedef struct {
    uint16_t offset;
    uint16_t stride;
    uint8_t  w, h;
    uint8_t  ax, ay;
} FrameDesc;                /* 8 bytes */

/* Внутри #pragma pack(push, 1) добавьте Layer (32 байта): */
typedef struct {
    uint8_t  flags;         /* b0 Active, b1 Opaque, b2 WrapX, b3 WrapY, b4 Blend, b5 Droppable, b6 HalfRes, b7 HAS_PRIO */
    uint8_t  shader;        /* 16=TILEMAP, 17=BITMAP, 18=FLOOR */
    uint8_t  vp;            /* индекс Viewport */
    uint8_t  map;           /* индекс директории TILEMAP / BITMAP */
    uint8_t  shift_tbl;     /* 0xFF = none */
    uint8_t  remap;         /* 0 = none */
    uint8_t  blend;         /* 0 = none */
    uint8_t  pal_base;
    uint16_t par_x, par_y;
    int16_t  scroll_x, scroll_y;
    uint8_t  kparam[16];
} Layer;                    /* 32 bytes */

#pragma pack(pop)

typedef struct {
    char name[64];
    int  value;
} Symbol;

typedef struct {
    uint8_t   bank_id;
    uint8_t   data_bank_id;

    uint8_t   bank_mem[BANK_SIZE];
    uint8_t   data_mem[BANK_SIZE];
    int       has_separate_data_bank;

    uint32_t  ctrl_ptr;     /* указатель внутри 0x0000..0x3FFF */
    uint32_t  stat_ptr;     /* указатель внутри 0x4000..0xFFFF */
    uint32_t  data_ptr;     /* указатель внутри data_mem (если отдельный банк) */

    TableDesc dir[MAX_DIR_ENTRIES];
    uint8_t   dir_count;

    /* Трекер зависимостей для генерации .d файла (make) */
    char      deps[MAX_DEPS][256];
    int       dep_count;

    /* Таблица констант для экспорта в .h и .inc */
    Symbol    symbols[MAX_SYMBOLS];
    int       symbol_count;
} PackContext;

/* Базовые функции ядра (реализованы в main.c) */
void     pack_add_dep(PackContext *ctx, const char *path);
void     pack_add_symbol(PackContext *ctx, const char *name, int value);
int      pack_find_symbol(const PackContext *ctx, const char *name, int *out_val);
int      pack_alloc_dir(PackContext *ctx, const char *sym_name, TableDesc **out_desc);

uint16_t pack_alloc_ctrl(PackContext *ctx, uint32_t size, uint32_t align);
uint16_t pack_alloc_stat(PackContext *ctx, uint32_t size, uint32_t align);
uint16_t pack_alloc_pixels(PackContext *ctx, uint32_t size, uint32_t align, uint8_t *out_bank);

void     pack_resolve_path(const char *base_json, const char *rel_path, char *out_buf, size_t buf_size);
uint8_t* pack_load_indexed_png(PackContext *ctx, const char *path, unsigned *w, unsigned *h);

/* Модули упаковки ресурсов */
int mod_pack_viewports(PackContext *ctx, const cJSON *vp_array);
int mod_pack_text(PackContext *ctx, const cJSON *asset_json, const char *json_path);
int mod_pack_sprite(PackContext *ctx, const cJSON *asset_json, const char *json_path);
int mod_pack_tilemap(PackContext *ctx, const cJSON *asset_json, const char *json_path);
int mod_pack_layers(PackContext *ctx, const cJSON *layers_array);
int mod_dump_bank(const char *bnk_path);



#endif /* P3PACK_H */
