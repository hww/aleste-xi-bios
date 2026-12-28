// === FILE: tools/mkrom.c ===
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define ROM_SIZE 65536           // the BIOS (C00000h)
#define OVL_AREA 0x10000         // overlays: the second 64 KB of LX.ROM (EC0000h)
#define OVL_SLOTS 4              // 16 KB each: segments B0h..B3h
#define OVL_SEG0 0xB0
#define IMAGE_SIZE 0x20000

typedef struct {
    char name[64];               // OVL_<NAME>_P<n>
    char id_sym[64];             // OVL_ID_<NAME>
    int page;
    long head, size, id;
} Overlay;
static Overlay ovls[16];
static int novl = 0;

static Overlay *ovl_get(const char *sec) {
    for (int i = 0; i < novl; i++) if (strcmp(ovls[i].name, sec) == 0) return &ovls[i];
    if (novl == 16) return NULL;
    Overlay *o = &ovls[novl++];
    memset(o, 0, sizeof(*o));
    snprintf(o->name, sizeof(o->name), "%s", sec);
    o->head = o->size = o->id = -1;
    const char *p = strrchr(sec, '_');
    o->page = (p && p[1] == 'P') ? atoi(p + 2) : -1;
    int nl = p ? (int)(p - sec) - 4 : 0;
    snprintf(o->id_sym, sizeof(o->id_sym), "OVL_ID_%.*s", nl > 0 ? nl : 0, sec + 4);
    return o;
}

typedef struct {
    const char *name;
    const char *map_sec;
    const char *suffix;
    uint32_t start;
    uint32_t limit;
} Section;

static Section SECTIONS[] = {
    { "CRT_START",  "code_crt_start", "_code_crt_start.bin", 0, 0 },
    { "BIOS_CODE",  "code_compiler",  "_code_compiler.bin",  0, 0 },
    { "DOS_TOP",    "DOS_TOP",        "_DOS_TOP.bin",        0, 0 },
    { "DRV_CODE",   "DRV_CODE",       "_DRV_CODE.bin",       0, 0 },
    { "DRV_DATA",   "DRV_DATA",       "_DRV_DATA.bin",       0, 0 },
    { "DRV_VTABLE", "DRV_VTABLE",     "_DRV_VTABLE.bin",     0, 0 },
    { "DRV_KSTACK", "DRV_KSTACK",     "_DRV_KSTACK.bin",     0, 0 },
    { "DRV_GATE",   "DRV_GATE",       "_DRV_GATE.bin",       0, 0 },
};

#define NUM_SECTIONS (sizeof(SECTIONS) / sizeof(SECTIONS[0]))

static uint16_t fnv1a_16(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < len; i++) {
        hash ^= p[i];
        hash *= 16777619u;
    }
    return (uint16_t)((hash >> 16) ^ (hash & 0xFFFF));
}

static int ends_with(const char *str, const char *suffix) {
    size_t slen = strlen(str);
    size_t sufflen = strlen(suffix);
    return slen >= sufflen && strcmp(str + slen - sufflen, suffix) == 0;
}

static int is_resident_section(const char *sec) {
    return strcmp(sec, "DRV_CODE,") == 0 ||
           strcmp(sec, "DRV_DATA,") == 0 ||
           strcmp(sec, "DRV_VTABLE,") == 0 ||
           strcmp(sec, "DRV_KSTACK,") == 0 ||
           strcmp(sec, "DRV_GATE,") == 0 ||
           strcmp(sec, "FONT_DATA,") == 0;
}

static int cmp_sec_start(const void *a, const void *b) {
    const Section *sa = (const Section *)a;
    const Section *sb = (const Section *)b;
    if (sa->start < sb->start) return -1;
    if (sa->start > sb->start) return 1;
    return 0;
}

/* Записать файл только если содержимое отличается от существующего.
 * Возвращает 1 если файл обновлён, 0 если не тронут, -1 при ошибке. */
static int write_if_changed(const char *path, const void *data, size_t len) {
    /* Прочитать существующий файл и сравнить */
    FILE *old = fopen(path, "rb");
    if (old) {
        fseek(old, 0, SEEK_END);
        long old_len = ftell(old);
        fseek(old, 0, SEEK_SET);
        if (old_len == (long)len) {
            unsigned char *buf = (unsigned char *)malloc(len ? len : 1);
            if (buf) {
                size_t n = fread(buf, 1, len, old);
                int same = (n == len) && (len == 0 || memcmp(buf, data, len) == 0);
                free(buf);
                fclose(old);
                if (same) return 0;   /* идентично — не трогаем */
            } else {
                fclose(old);
            }
        } else {
            fclose(old);
        }
    }

    /* Записать новый */
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return -1; }
    if (len && fwrite(data, 1, len, f) != len) { fclose(f); return -1; }
    fclose(f);
    return 1;
}

unsigned int vtable_used_end = 0xFAC0;
int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s <build_prefix> <out.rom> <out_abi.asm> <out_abi_id.inc>\n", argv[0]);
        return 1;
    }

    const char *prefix     = argv[1];
    const char *rom_path   = argv[2];
    const char *abi_path   = argv[3];
    const char *abiid_path = argv[4];

    static uint8_t rom[IMAGE_SIZE];
    memset(rom, 0x00, IMAGE_SIZE);
    int ovl_table_at = -1;
    int has_error = 0;

    // 1. Разбор .map файла: автоопределение границ секций из asm/sections.asm,
    //    генерация bios_abi.asm и поиск оверлеев
    char map_path[512];
    snprintf(map_path, sizeof(map_path), "%s.map", prefix);
    FILE *map_f = fopen(map_path, "r");
    if (!map_f) {
        fprintf(stderr, "Error: cannot open '%s'\n", map_path);
        return 1;
    }

    size_t abi_cap = 32768;
    size_t abi_len = 0;
    char *abi_buf = malloc(abi_cap);
    if (!abi_buf) return 1;

    int sym_count = 0;
    int abi_at = -1;
    char line[1024];

    while (fgets(line, sizeof(line), map_f)) {
        char *tok[10] = {0};
        int n = 0;
        char *p = strtok(line, " \t\r\n");
        while (p && n < 10) {
            tok[n++] = p;
            p = strtok(NULL, " \t\r\n");
        }
        if (n < 3 || tok[2][0] != '$') continue;

        const char *sym = tok[0];
        unsigned int addr = (unsigned int)strtoul(tok[2] + 1, NULL, 16);

        if (strcmp(sym, "_bios_abi_id") == 0) abi_at = (int)(addr & 0xFFFF);
        if (strcmp(sym, "_ovl_seg_table") == 0) ovl_table_at = (int)(addr & 0xFFFF);


        // Автоматически читаем __<map_sec>_head из asm/sections.asm
        if (strncmp(sym, "__", 2) == 0 && ends_with(sym, "_head")) {
            for (size_t i = 0; i < NUM_SECTIONS; i++) {
                char expected[64];
                snprintf(expected, sizeof(expected), "__%s_head", SECTIONS[i].map_sec);
                if (strcmp(sym, expected) == 0) {
                    SECTIONS[i].start = addr & 0xFFFF;
                    break;
                }
            }
        }


        if (strncmp(sym, "__OVL_", 6) == 0 && (ends_with(sym, "_head") || ends_with(sym, "_size"))) {
            char sec[64];
            snprintf(sec, sizeof(sec), "%.*s", (int)strlen(sym) - 7, sym + 2);
            Overlay *o = ovl_get(sec);
            if (o) { if (ends_with(sym, "_head")) o->head = addr; else o->size = addr; }
        }

        if (n >= 9 && strcmp(tok[5], "public,") == 0 && is_resident_section(tok[8])) {
            if (!ends_with(sym, "_head") && !ends_with(sym, "_tail") && !ends_with(sym, "_size")) {
                if (abi_len + 256 > abi_cap) {
                    abi_cap *= 2;
                    abi_buf = realloc(abi_buf, abi_cap);
                    if (!abi_buf) return 1;
                }
                if (strcmp(tok[8], "DRV_VTABLE") == 0) {
                    unsigned int a16 = (addr & 0xFFFF);
                    unsigned int off = a16 - 0xFAC0;
                    if (strstr(sym, "undefined_method") == NULL && a16 > vtable_used_end) {
                        vtable_used_end = a16;
                    }
                    if (off % 5 != 0) {
                        fprintf(stderr, "[BUILD FAILED] DRV_VTABLE alignment error: %s at 0x%04X (offset %u, mod 5 = %u)\n",
                                sym, addr & 0xFFFF, off, off % 5);
                        has_error = 1;
                    }
                }
                abi_len += (size_t)snprintf(abi_buf + abi_len, abi_cap - abi_len,
                                            "PUBLIC %s\ndefc %s = 0x%04X\n", sym, sym, addr & 0xFFFF);

                sym_count++;
            }
        }
    }

    // Второй проход по .map для чтения OVL_ID_*
    rewind(map_f);
    while (fgets(line, sizeof(line), map_f)) {
        char sym[128]; char val[32];
        if (sscanf(line, "%127s = %31s", sym, val) != 2 || val[0] != '$') continue;
        for (int i = 0; i < novl; i++)
            if (strcmp(sym, ovls[i].id_sym) == 0) ovls[i].id = strtol(val + 1, NULL, 16);
    }
    fclose(map_f);

    // Сортируем секции по возрастанию start и автоматически вычисляем limit каждой секции
    qsort(SECTIONS, NUM_SECTIONS, sizeof(Section), cmp_sec_start);
    for (size_t i = 0; i < NUM_SECTIONS; i++) {
        SECTIONS[i].limit = (i + 1 < NUM_SECTIONS) ? SECTIONS[i + 1].start : ROM_SIZE;
    }

    printf("===========================================================================\n");
    printf(" %-11s | %-13s | %8s | %8s | %6s | %s\n",
           "SECTION", "RANGE", "USED", "MAX", "FILL", "STATUS");
    printf("-------------+---------------+----------+----------+--------+--------------\n");

    // 2. Сборка секций в память с проверкой границ
    for (size_t i = 0; i < NUM_SECTIONS; i++) {
        const Section *s = &SECTIONS[i];
        char path[512];
        snprintf(path, sizeof(path), "%s%s", prefix, s->suffix);

        FILE *f = fopen(path, "rb");
        if (!f) {
            fprintf(stderr, "Error: cannot open '%s'\n", path);
            free(abi_buf);
            return 1;
        }

        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);

        uint32_t max_size = s->limit - s->start;
        uint32_t end_addr = (size > 0) ? (s->start + (uint32_t)size - 1) : s->start;
        double pct = (max_size > 0) ? (100.0 * size / max_size) : 0.0;

        if (size > (long)max_size) {
            has_error = 1;
            long over = size - max_size;
            printf(" %-11s | %04X..%04X*   | %5ld B  | %5u B  | %5.1f%% | OVERFLOW (+%ld B / %.2f KB)\n",
                   s->name, s->start, end_addr, size, max_size, pct, over, over / 1024.0);
        } else {
            if (size > 0 && fread(&rom[s->start], 1, (size_t)size, f) != (size_t)size) {
                fprintf(stderr, "Error: failed reading '%s'\n", path);
                fclose(f);
                free(abi_buf);
                return 1;
            }
            uint32_t free_b = max_size - (uint32_t)size;
            printf(" %-11s | %04X..%04X    | %5ld B  | %5u B  | %5.1f%% | OK (free: %.2f KB)\n",
                   s->name, s->start, end_addr, size, max_size, pct, free_b / 1024.0);
        }
        fclose(f);
    }

    printf("===========================================================================\n");

    if (has_error) {
        fprintf(stderr, "[BUILD FAILED] Section overlap detected!\n");
        free(abi_buf);
        return 1;
    }

    // 3. Размещение оверлеев во второй половине 64 КБ и заполнение ovl_seg_table
    int used[OVL_SLOTS] = {0};
    for (int i = 0; i < novl; i++)
    {
        Overlay *o = &ovls[i];
        int bad = 0;
        if (o->page < 0 || o->page > 3)
        {
            fprintf(stderr, "[BUILD FAILED] %s: the name must end in _P0.._P3\n", o->name);
            bad = 1;
        }
        else if ((o->head & 0xFFFF) != (long)o->page * 0x4000)
        {
            fprintf(stderr, "[BUILD FAILED] %s starts at %04lX, not %04X: is it declared with its ORG in asm/sections.asm?\n",
                    o->name, o->head & 0xFFFF, o->page * 0x4000);
            bad = 1;
        }
        if (o->size > 0x4000)
        {
            fprintf(stderr, "[BUILD FAILED] %s: %ld bytes, more than 16 KB\n", o->name, o->size);
            bad = 1;
        }
        if (o->id < 0 || o->id >= OVL_SLOTS)
        {
            fprintf(stderr, "[BUILD FAILED] %s: no %s (0..%d) in asm/sections.asm\n", o->name, o->id_sym, OVL_SLOTS - 1);
            bad = 1;
        }
        else if (used[o->id]++)
        {
            fprintf(stderr, "[BUILD FAILED] %s: id %ld used twice\n", o->name, o->id);
            bad = 1;
        }

        if (ovl_table_at < 0)
        {
            fprintf(stderr, "[BUILD FAILED] ovl_seg_table missing (drivers/ovl/ovl.asm)\n");
            bad = 1;
        }
        if (bad)
        {
            free(abi_buf);
            return 1;
        }
        char path[512];
        snprintf(path, sizeof(path), "%s_%s.bin", prefix, o->name);

        FILE *f = fopen(path, "rb");
        if (!f)
        {
            fprintf(stderr, "Error: cannot open '%s'\n", path);
            free(abi_buf);
            return 1;
        }
        size_t n = fread(&rom[OVL_AREA + o->id * 0x4000], 1, 0x4000, f);
        fclose(f);
        rom[ovl_table_at + o->id] = (uint8_t)(OVL_SEG0 + o->id);
        printf(" %-11s | %04X..%04lX    | %5ld B  | %5u B  | %5.1f%% | id %ld -> segment %02Xh (EC0000h + %X)\n",
               o->name, o->page * 0x4000, o->page * 0x4000 + (n ? (long)n - 1 : 0), (long)n, 0x4000u,
               100.0 * n / 0x4000, o->id, OVL_SEG0 + (unsigned)o->id, (unsigned)o->id * 0x4000);
    }
    if (novl)
        printf("===========================================================================\n");
    if (abi_at < 0 || abi_at + 1 >= ROM_SIZE)
    {
        fprintf(stderr, "[BUILD FAILED] _bios_abi_id symbol missing or out of range in %s\n", map_path);
        free(abi_buf);
        return 1;
    }
    // 4. Подсчет ABI_ID и патч ROM в памяти (little-endian)
    uint16_t abi_id = fnv1a_16(abi_buf, abi_len);
    rom[abi_at] = (uint8_t)(abi_id & 0xFF);
    rom[abi_at + 1] = (uint8_t)((abi_id >> 8) & 0xFF);
    // 5. Запись всех выходных файлов на диск
       // 5. Запись всех выходных файлов на диск
    int abi_changed = write_if_changed(abi_path, abi_buf, abi_len);
    if (abi_changed < 0) { free(abi_buf); return 1; }
    free(abi_buf);

    char id_buf[128];
    int id_len = snprintf(id_buf, sizeof(id_buf),
                          "defc ABI_ID = 0x%04X\ndefc DRV_VTABLE_USED_END = 0x%04X\n",
                          abi_id, vtable_used_end);
    int id_changed = write_if_changed(abiid_path, id_buf, (size_t)id_len);
    if (id_changed < 0) return 1;

    // Генерация 1 КБ пользовательского трамплина (0xFAC0..0xFFFF -> 1120 байт)
    {
        uint8_t utr[0x10000 - 0xFAC0];
        memset(utr, 0x00, sizeof(utr));
        for (size_t off = 0; off < (0xFF40 - 0xFAC0); off += 5) {
            utr[off] = 0xE7; utr[off + 1] = 0xC9; // RST 20h + RET (VHOOK_USER)
        }
        char utr_path[512];
        snprintf(utr_path, sizeof(utr_path), "%s", abi_path);
        char *slash = strrchr(utr_path, '/');
        if (slash) snprintf(slash + 1, sizeof(utr_path) - (size_t)(slash + 1 - utr_path), "user_vtable.bin");
        else snprintf(utr_path, sizeof(utr_path), "user_vtable.bin");
        write_if_changed(utr_path, utr, sizeof(utr));
    }

    FILE *f_rom = fopen(rom_path, "wb");
    if (!f_rom)
    {
        fprintf(stderr, "Error: cannot write '%s'\n", rom_path);
        return 1;
    }
    fwrite(rom, 1, IMAGE_SIZE, f_rom);
    fclose(f_rom);
    printf(" ABI Symbols : %d exported -> %s%s\n", sym_count, abi_path,
           abi_changed ? "" : " (unchanged)");
    printf(" ABI ID      : 0x%04X (patched at 0x%04X) -> %s%s\n", abi_id, abi_at, abiid_path,
           id_changed ? "" : " (unchanged)");
    printf(" Output ROM  : %s (128 KB: the BIOS, then %d overlay(s))\n\n", rom_path, novl);
    return 0;
}
