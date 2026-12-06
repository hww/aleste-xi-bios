#ifndef MSXDISK_H
#define MSXDISK_H

#include <stddef.h>
#include <stdint.h>

#define MSXDISK_BPS        512
#define MSXDISK_SPC        2
#define MSXDISK_RES        1
#define MSXDISK_NFAT       2
#define MSXDISK_NROOT      112

struct msxdisk_geom {
    int total;      /* sectors total */
    int media;      /* 0xF9 / 0xF8 */
    int spf;        /* sectors per FAT */
    int spt;        /* sectors per track */
    int heads;
    int cyls;
};

struct msxdisk_spec {
    const char *folder;     /* input directory */
    const char *system;     /* NULL = data disk; else raw system image */
    int size_kb;            /* 720 or 360 */
    int two_drives;         /* patch BDOS for 2 drives */
};

/* Build image fully in memory. Returns 0 on success, -1 on error (errbuf set). */
int msxdisk_build(const struct msxdisk_spec *spec,
                  uint8_t **out, size_t *out_len,
                  char *errbuf, size_t errlen);

void msxdisk_free(uint8_t *img);

/* Exposed for tests / reuse */
int msxdisk_geom_for(int size_kb, struct msxdisk_geom *g);

#endif