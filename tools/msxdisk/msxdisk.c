#include "msxdisk.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <stdarg.h>
#include <strings.h>   /* для strcasecmp */

#define SYSTEM_FILES_ORDER { "MSXDOS.SYS", "BIOS.SYS", "BDOS.SYS", "COMMAND.COM" }
static const char *SYSTEM_FILES[] = SYSTEM_FILES_ORDER;

static const uint8_t BDOS_1DRV[] = {
    0x3A,0xF1,0xFB,0xAF,0x2E,0x01,0x28,0x01,0x2C,0xDD,0x75,0x09
};

/* ---- helpers ---------------------------------------------------------- */

static void set_err(char *b, size_t n, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vsnprintf(b, n, fmt, ap);
    va_end(ap);
}

static uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return p[0]|(p[1]<<8)|(p[2]<<16)|((uint32_t)p[3]<<24); }
static void wr16(uint8_t *p, uint16_t v) { p[0]=v&0xFF; p[1]=v>>8; }
static void wr32(uint8_t *p, uint32_t v) { p[0]=v&0xFF;p[1]=(v>>8)&0xFF;p[2]=(v>>16)&0xFF;p[3]=(v>>24)&0xFF; }

int msxdisk_geom_for(int size_kb, struct msxdisk_geom *g) {
    if (size_kb == 720) { *g = (struct msxdisk_geom){1440,0xF9,3,9,2,80}; return 0; }
    if (size_kb == 360) { *g = (struct msxdisk_geom){ 720,0xF8,2,9,1,80}; return 0; }
    return -1;
}

/* 8.3 name, unique within `used` (space-separated tokens, NUL-terminated). */
static void short_name(const char *name, char *b8, char *e3, char *used, size_t usedlen) {
    /* uppercase, strip spaces, keep [A-Z0-9!#$%&'()\-@^_`{}~], else '_' */
    char base[256] = {0}, ext[16] = {0};
    const char *dot = strrchr(name, '.');
    size_t blen = dot ? (size_t)(dot - name) : strlen(name);
    size_t dotpos = blen;
    size_t elen = dot ? strlen(dot + 1) : 0;
    size_t bi = 0;
    for (size_t i = 0; i < blen && bi < 8; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c == ' ') continue;
        c = toupper(c);
        int ok = (c>='A'&&c<='Z')||(c>='0'&&c<='9')||strchr("!#$%&'()-@^_`{}~",c);
        base[bi++] = ok ? (char)c : '_';
    }
    if (bi == 0) base[bi++] = '_';
    base[bi] = 0;
    size_t ei = 0;
    for (size_t i = 0; i < elen && ei < 3; i++) {
        unsigned char c = (unsigned char)name[dotpos + 1 + i];
        if (c == ' ') continue;
        c = toupper(c);
        int ok = (c>='A'&&c<='Z')||(c>='0'&&c<='9')||strchr("!#$%&'()-@^_`{}~",c);
        ext[ei++] = ok ? (char)c : '_';
    }
    ext[ei] = 0;

    /* uniqueness: NAME.EXT, then NAME~1.EXT, NAME~2.EXT ... */
    for (int n = 0; ; n++) {
        char cand[32];
        if (n == 0) snprintf(cand, sizeof cand, "%s.%s", base, ext);
        else {
            char tail[16]; snprintf(tail, sizeof tail, "~%d", n);
            int keep = 8 - (int)strlen(tail);
            snprintf(cand, sizeof cand, "%.*s%.*s.%s", keep, base, (int)strlen(tail), tail, ext);
        }
        char pat[40]; snprintf(pat, sizeof pat, " %s ", cand);
        if (!strstr(used, pat)) {
            /* append */
            size_t ul = strlen(used);
            snprintf(used + ul, usedlen - ul, "%s ", cand);
            /* split */
            char *d = strchr(cand, '.');
            if (d) { *d = 0; strncpy(b8, cand, 8); b8[8]=0; strncpy(e3, d+1, 3); e3[3]=0; }
            else   { strncpy(b8, cand, 8); b8[8]=0; e3[0]=0; }
            return;
        }
    }
}

static void fat_time(time_t ts, uint16_t *tm, uint16_t *dt) {
    struct tm t; localtime_r(&ts, &t);
    int year = t.tm_year + 1900;
    if (year < 1980) year = 1980;
    if (year > 2107) year = 2107;
    *dt = (uint16_t)(((year - 1980) << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);
    *tm = (uint16_t)((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec / 2));
}

static void data_boot(uint8_t boot[512], const struct msxdisk_geom *g) {
    memset(boot, 0, 512);
    boot[0]=0xEB; boot[1]=0xFE; boot[2]=0x90;
    memcpy(boot+3, "ALESTE  ", 8);
    wr16(boot+11, MSXDISK_BPS);
    boot[13] = MSXDISK_SPC;
    wr16(boot+14, MSXDISK_RES);
    boot[16] = MSXDISK_NFAT;
    wr16(boot+17, MSXDISK_NROOT);
    wr16(boot+19, (uint16_t)g->total);
    boot[21] = (uint8_t)g->media;
    wr16(boot+22, (uint16_t)g->spf);
    wr16(boot+24, (uint16_t)g->spt);
    wr16(boot+26, (uint16_t)g->heads);
    wr32(boot+28, 0);
    boot[0x1E] = 0xC9;
}

/* FAT12 setter (as in Python) */
static void setf(uint8_t *fat, int c, uint16_t v) {
    int o = c * 3 / 2;
    if (c & 1) { fat[o] = (fat[o] & 0x0F) | ((v << 4) & 0xF0); fat[o+1] = v >> 4; }
    else       { fat[o] = v & 0xFF; fat[o+1] = (fat[o+1] & 0xF0) | (v >> 8); }
}

/* one input file */
struct in_file {
    char name[256];            /* <-- полное исходное имя */
    char b8[9], e3[4];
    uint8_t *data; size_t len;
    uint16_t tm, dt;
};

static int cmp_in_file(const void *a, const void *b) {
    const struct in_file *x = a, *y = b;
    return strcmp(x->name, y->name);
}

/* Read a raw FAT12 image's root files (for --system). Simplified: returns
 * files with name, data, tm, dt. Caller frees. */
static int read_system(const char *path, struct in_file **out, size_t *nout,
                       char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { set_err(err, errlen, "%s: %s", path, strerror(errno)); return -1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *img = malloc(sz);
    if (!img || fread(img, 1, sz, f) != (size_t)sz) { fclose(f); free(img);
        set_err(err, errlen, "%s: read error", path); return -1; }
    fclose(f);
    if (sz < 512 || memcmp(img, "EXTENDED", 8) == 0 || memcmp(img, "MV - CPC", 8) == 0) {
        free(img); set_err(err, errlen, "%s: not a raw MSX-DOS image", path); return -1;
    }
    uint16_t bps = rd16(img+11); uint8_t spc = img[13];
    uint16_t res = rd16(img+14); uint8_t nfat = img[16]; uint16_t nroot = rd16(img+17);
    uint16_t spf = rd16(img+22);
    size_t fat_off = (size_t)res * bps;
    size_t root_off = fat_off + (size_t)nfat * spf * bps;
    size_t data0 = root_off + (size_t)nroot * 32;
    const uint8_t *fat = img + fat_off;
    size_t csize = (size_t)spc * bps;

    struct in_file *arr = NULL; size_t n = 0, cap = 0;
    for (int i = 0; i < nroot; i++) {
        const uint8_t *e = img + root_off + 32*i;
        if (e[0] == 0 || e[0] == 0xE5 || (e[11] & 0x18)) continue;
        char name[16] = {0};
        int k = 0;
        for (int j = 0; j < 8 && e[j] != ' '; j++) name[k++] = e[j];
        if (e[8] != ' ') { name[k++] = '.'; for (int j=8;j<11&&e[j]!=' ';j++) name[k++]=e[j]; }
        name[k] = 0;
        uint16_t cl = rd16(e+26); uint32_t size = rd32(e+28);
        uint16_t tm, dt; memcpy(&tm, e+22, 2); memcpy(&dt, e+24, 2);
        uint8_t *data = malloc(size ? size : 1);
        size_t got = 0; int seen[2048] = {0};
        while (cl >= 2 && cl < 0xFF8 && cl < 2048 && !seen[cl]) {
            seen[cl] = 1;
            size_t off = data0 + (size_t)(cl - 2) * csize;
            size_t take = csize; if (got + take > size) take = size - got;
            memcpy(data + got, img + off, take); got += take;
            int o = cl * 3 / 2; int v = fat[o] | (fat[o+1] << 8);
            cl = (cl & 1) ? (v >> 4) : (v & 0xFFF);
            if (got >= size) break;
        }
        if (n == cap) { cap = cap ? cap*2 : 8; arr = realloc(arr, cap * sizeof *arr); }
        char b8[9] = {0}, e3[4] = {0};
        memcpy(b8, name, strcspn(name, ".") < 8 ? strcspn(name, ".") : 8);
        const char *d = strchr(name, '.');
        if (d) strncpy(e3, d+1, 3);
        struct in_file *in = &arr[n++];
        memcpy(in->b8, b8, 9); memcpy(in->e3, e3, 4);
        in->data = data; in->len = size; in->tm = tm; in->dt = dt;
    }
    free(img);
    *out = arr; *nout = n;
    return 0;
}

/* ---- main entry: build in memory -------------------------------------- */

int msxdisk_build(const struct msxdisk_spec *spec,
                  uint8_t **out, size_t *out_len,
                  char *err, size_t errlen) {
    struct msxdisk_geom g;
    if (msxdisk_geom_for(spec->size_kb, &g) != 0) {
        set_err(err, errlen, "size must be 720 or 360"); return -1;
    }
    /* 1. collect system files (if any) */
    struct in_file *sys = NULL; size_t nsys = 0;
    if (spec->system) {
        if (read_system(spec->system, &sys, &nsys, err, errlen) != 0) return -1;
    }
    /* 2. collect local files (sorted) */
    DIR *d = opendir(spec->folder);
    if (!d) { set_err(err, errlen, "%s: %s", spec->folder, strerror(errno)); return -1; }
    struct in_file *loc = NULL; size_t nloc = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char path[4096]; snprintf(path, sizeof path, "%s/%s", spec->folder, de->d_name);
        struct stat st; if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        FILE *f = fopen(path, "rb"); if (!f) continue;
        uint8_t *buf = malloc(st.st_size ? st.st_size : 1);
        size_t len = fread(buf, 1, st.st_size, f); fclose(f);
        if (nloc == cap) { cap = cap ? cap*2 : 16; loc = realloc(loc, cap * sizeof *loc); }
        struct in_file *x = &loc[nloc++];
        memset(x, 0, sizeof *x);
        snprintf(x->name, sizeof x->name, "%s", de->d_name);   /* <-- полное имя */
        x->data = buf; x->len = len;
        fat_time(st.st_mtime, &x->tm, &x->dt);
    }
    closedir(d);

    /* 3. order: SYSTEM_FILES first (local wins), then rest sorted by name */
    char used[8192] = {0};
    struct in_file *fin = NULL; size_t nfin = 0, fcap = 0;
    for (size_t i = 0; i < sizeof SYSTEM_FILES / sizeof *SYSTEM_FILES; i++) {
        const char *sn = SYSTEM_FILES[i];
        struct in_file *src = NULL;
                for (size_t j = 0; j < nloc; j++) {
            if (strcasecmp(loc[j].name, sn) == 0) { src = &loc[j]; break; }
        }
        if (!src) for (size_t j = 0; j < nsys; j++) {
            char full[16]; snprintf(full, sizeof full, "%s%s%s", sys[j].b8,
                sys[j].e3[0] ? "." : "", sys[j].e3);
            if (strcmp(full, sn) == 0) { src = &sys[j]; break; }
        }
        if (!src) continue;
        if (nfin == fcap) { fcap = fcap ? fcap*2 : 16; fin = realloc(fin, fcap * sizeof *fin); }
        fin[nfin] = *src;
        short_name(sn, fin[nfin].b8, fin[nfin].e3, used, sizeof used);
        nfin++;
    }
    /* remaining locals, sorted */
    qsort(loc, nloc, sizeof *loc, cmp_in_file);
    for (size_t j = 0; j < nloc; j++) {
        /* skip if it was already used as a system file */
        int is_sys = 0;
        for (size_t i = 0; i < sizeof SYSTEM_FILES / sizeof *SYSTEM_FILES; i++)
            if (strcasecmp(loc[j].name, SYSTEM_FILES[i]) == 0) { is_sys = 1; break; }
        if (is_sys) continue;
        if (nfin == fcap) { fcap = fcap ? fcap*2 : 16; fin = realloc(fin, fcap * sizeof *fin); }
        fin[nfin] = loc[j];
        short_name(loc[j].name, fin[nfin].b8, fin[nfin].e3, used, sizeof used);
        nfin++;
    }

    /* 4. patch BDOS for 2 drives */
    if (spec->two_drives) {
        for (size_t i = 0; i < nfin; i++) {
            if (strcmp(fin[i].b8, "BDOS") == 0 && strcmp(fin[i].e3, "SYS") == 0) {
                for (size_t k = 0; k + sizeof BDOS_1DRV <= fin[i].len; k++) {
                    if (memcmp(fin[i].data + k, BDOS_1DRV, sizeof BDOS_1DRV) == 0) {
                        fin[i].data[k + 3] = 0xB7;  /* XOR A -> OR A */
                        break;
                    }
                }
            }
        }
    }

    /* 5. allocate image, write boot + FAT + root + data */
    size_t total_bytes = (size_t)g.total * MSXDISK_BPS;
    uint8_t *img = calloc(1, total_bytes);
    if (!img) { set_err(err, errlen, "out of memory"); return -1; }
    uint8_t boot[512];
    if (spec->system) {
        /* copy system boot, then patch geometry */
        FILE *f = fopen(spec->system, "rb");
        if (!f || fread(boot, 1, 512, f) != 512) { set_err(err, errlen, "system boot read"); free(img); return -1; }
        fclose(f);
        wr16(boot+11, MSXDISK_BPS); boot[13] = MSXDISK_SPC;
        wr16(boot+14, MSXDISK_RES); boot[16] = MSXDISK_NFAT;
        wr16(boot+17, MSXDISK_NROOT); wr16(boot+19, (uint16_t)g.total);
        boot[21] = (uint8_t)g.media; wr16(boot+22, (uint16_t)g.spf);
        wr16(boot+24, (uint16_t)g.spt); wr16(boot+26, (uint16_t)g.heads);
    } else {
        data_boot(boot, &g);
    }
    memcpy(img, boot, 512);

    size_t fat_off = (size_t)MSXDISK_RES * MSXDISK_BPS;
    size_t root_off = fat_off + (size_t)MSXDISK_NFAT * g.spf * MSXDISK_BPS;
    size_t data0 = root_off + (size_t)MSXDISK_NROOT * 32;
    size_t nclusters = (total_bytes - data0) / (MSXDISK_SPC * MSXDISK_BPS);
    uint8_t *fat = calloc(1, (size_t)g.spf * MSXDISK_BPS);
    setf(fat, 0, 0xF00 | g.media);
    setf(fat, 1, 0xFFF);

    if (nfin > MSXDISK_NROOT) { set_err(err, errlen, "too many files: %zu", nfin); free(fat); free(img); return -1; }
    int nxt = 2; size_t csize = MSXDISK_SPC * MSXDISK_BPS;
    for (size_t i = 0; i < nfin; i++) {
        size_t need = (fin[i].len + csize - 1) / csize;
        if ((size_t)nxt - 2 + need > nclusters) {
            set_err(err, errlen, "no room for %s.%s (%zu bytes)", fin[i].b8, fin[i].e3, fin[i].len);
            free(fat); free(img); return -1;
        }
        uint16_t first = need ? (uint16_t)nxt : 0;
        for (size_t j = 0; j < need; j++) {
            int c = nxt + (int)j;
            setf(fat, c, (j + 1 < need) ? (uint16_t)(c + 1) : 0xFFF);
            size_t off = data0 + (size_t)(c - 2) * csize;
            size_t take = csize; if (j*csize + take > fin[i].len) take = fin[i].len - j*csize;
            memcpy(img + off, fin[i].data + j*csize, take);
        }
        nxt += (int)need;
        uint8_t *e = img + root_off + 32*i;
        memset(e, 0, 32);
        memset(e, ' ', 11);                              /* <-- 8+3 байта имени = пробелы */
        memcpy(e, fin[i].b8, strnlen(fin[i].b8, 8));
        memcpy(e + 8, fin[i].e3, strnlen(fin[i].e3, 3));
        e[11] = 0x20;
        wr16(e+22, fin[i].tm); wr16(e+24, fin[i].dt);
        wr16(e+26, first); wr32(e+28, (uint32_t)fin[i].len);
    }
    for (int f = 0; f < MSXDISK_NFAT; f++)
        memcpy(img + fat_off + (size_t)f * g.spf * MSXDISK_BPS, fat, (size_t)g.spf * MSXDISK_BPS);

    /* cleanup */
    for (size_t i = 0; i < nloc; i++) free(loc[i].data);
    for (size_t i = 0; i < nsys; i++) free(sys[i].data);
    free(loc); free(sys); free(fin); free(fat);

    *out = img; *out_len = total_bytes;
    return 0;
}

void msxdisk_free(uint8_t *img) { free(img); }