#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_MOD_SECS   128
#define MAX_MOD_OVLS   32
#define MAX_ALL_SYMS   32768
#define MAX_ALL_LINES  131072
#define MAX_ALL_FRAMES 2048

typedef struct { char name[64]; uint32_t head; } SecInfo;
typedef struct { char name[64]; char id_sym[64]; int id; uint32_t head; } OvlInfo;
typedef struct { char name[128]; char file[256]; int line; uint32_t addr_raw; uint32_t phys24; int is_const; int mod_id; } SymInfo;
typedef struct { char file[256]; int line; uint32_t phys24; int mod_id; } LineMap;
typedef struct { char func_name[64]; char file[256]; uint32_t start_phys; uint32_t end_phys; int mod_id; } FuncFrame;

typedef struct {
    int mod_id;
    char map_path[512];
    char dir_path[512];
    uint32_t base;
    SecInfo secs[MAX_MOD_SECS];
    int nsec;
    OvlInfo ovls[MAX_MOD_OVLS];
    int novl;
    int sym_start, sym_end;
    int line_count, frame_count;
} ModuleCtx;

static SymInfo all_syms[MAX_ALL_SYMS];
static int n_all_syms = 0;
static LineMap all_lines[MAX_ALL_LINES];
static int n_all_lines = 0;
static FuncFrame all_frames[MAX_ALL_FRAMES];
static int n_all_frames = 0;

static const char *DATA_SECS[] = {
    "bss_compiler", "data_compiler", "rodata_compiler",
    "bss_crt", "data_crt", "rodata_crt",
    "DRV_DATA", "DRV_KSTACK", "IGNORE", NULL
};

static bool ends_with(const char *s, const char *suf) {
    size_t ls = strlen(s), lf = strlen(suf);
    return ls >= lf && strcmp(s + ls - lf, suf) == 0;
}

static bool is_data_sec(const char *sec) {
    if (!sec || !sec[0]) return false;
    for (int i = 0; DATA_SECS[i]; i++) if (strcmp(sec, DATA_SECS[i]) == 0) return true;
    return false;
}

static void norm_rel_path(char *dst, size_t cap, const char *src) {
    while (strncmp(src, "./", 2) == 0 || strncmp(src, "../", 3) == 0) {
        src += (strncmp(src, "./", 2) == 0) ? 2 : 3;
    }
    snprintf(dst, cap, "%s", src);
    for (char *q = dst; *q; q++) if (*q == '\\') *q = '/';
}

static void json_str(FILE *out, const char *s) {
    fputc('"', out);
    for (const char *p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') { fputc('\\', out); fputc((int)c, out); }
        else if (c >= 0x20) fputc((int)c, out);
    }
    fputc('"', out);
}

static void json_key(FILE *out, const char *k) { json_str(out, k); fputc(':', out); }

static uint32_t mod_addr_to_phys24(const ModuleCtx *mod, uint32_t addr24) {
    uint16_t a16 = (uint16_t)(addr24 & 0xFFFF);
    uint8_t hi = (uint8_t)((addr24 >> 16) & 0xFF);
    if (hi >= 0xB0 && hi <= 0xB3) {
        for (int i = 0; i < mod->novl; i++) {
            if (((mod->ovls[i].head >> 16) & 0xFF) == hi && mod->ovls[i].id >= 0)
                return 0xEC0000u + ((uint32_t)mod->ovls[i].id << 14) + (a16 & 0x3FFF);
        }
    }
    return (hi == 0x00) ? (mod->base + a16) : (addr24 & 0xFFFFFFu);
}

static uint32_t mod_find_sec_head(const ModuleCtx *mod, const char *sec_name, int *found) {
    for (int i = mod->nsec - 1; i >= 0; i--) {
        if (strcmp(mod->secs[i].name, sec_name) == 0) { *found = 1; return mod->secs[i].head; }
    }
    *found = 0; return 0;
}

static int mod_find_sym_raw(const ModuleCtx *mod, const char *name, const char *file_hint, uint32_t *out) {
    if (file_hint && file_hint[0]) {
        for (int i = mod->sym_end - 1; i >= mod->sym_start; i--) {
            if (!all_syms[i].is_const && strcmp(all_syms[i].name, name) == 0 &&
                strcmp(all_syms[i].file, file_hint) == 0) { *out = all_syms[i].addr_raw; return 1; }
        }
    }
    for (int i = mod->sym_end - 1; i >= mod->sym_start; i--) {
        if (!all_syms[i].is_const && strcmp(all_syms[i].name, name) == 0) { *out = all_syms[i].addr_raw; return 1; }
    }
    return 0;
}

static void resolve_mod_src_path(char *dst, size_t cap, const char *raw, const char *dir_path) {
    if (dir_path && dir_path[0] && !strchr(raw, '/') && !strchr(raw, '\\')) {
        char base_dir[512];
        snprintf(base_dir, sizeof(base_dir), "%s", dir_path);
        if (ends_with(base_dir, ".lis")) {
            char *sl = strrchr(base_dir, '/');
            if (sl) *sl = 0;
        }
        char cand[512];
        snprintf(cand, sizeof(cand), "%s/%s", base_dir, raw);
        if (access(cand, F_OK) == 0) { norm_rel_path(dst, cap, cand); return; }
        if (strncmp(base_dir, "build/", 6) == 0) {
            snprintf(cand, sizeof(cand), "%s/%s", base_dir + 6, raw);
            if (access(cand, F_OK) == 0) { norm_rel_path(dst, cap, cand); return; }
        }
    }
    norm_rel_path(dst, cap, raw);
}

static int mod_parse_map(ModuleCtx *mod) {
    FILE *f = fopen(mod->map_path, "r");
    if (!f) { fprintf(stderr, "mkdbg: cannot open %s\n", mod->map_path); return -1; }
    mod->nsec = 0; mod->novl = 0; mod->sym_start = n_all_syms;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        char sym[128], eq[8], val[32];
        if (sscanf(line, "%127s %7s %31s", sym, eq, val) != 3 || val[0] != '$') continue;
        uint32_t addr = (uint32_t)strtoul(val + 1, NULL, 16);
        if (strncmp(sym, "__", 2) == 0 && ends_with(sym, "_head") && mod->nsec < MAX_MOD_SECS) {
            size_t len = strlen(sym) - 7;
            if (len > 0 && len < sizeof(mod->secs[0].name)) {
                memcpy(mod->secs[mod->nsec].name, sym + 2, len);
                mod->secs[mod->nsec].name[len] = 0;
                mod->secs[mod->nsec++].head = addr;
            }
        }
        if (strncmp(sym, "__OVL_", 6) == 0 && ends_with(sym, "_head") && mod->novl < MAX_MOD_OVLS) {
            char sname[64];
            snprintf(sname, sizeof(sname), "%.*s", (int)strlen(sym) - 7, sym + 2);
            OvlInfo *o = &mod->ovls[mod->novl++];
            snprintf(o->name, sizeof(o->name), "%s", sname);
            o->head = addr; o->id = -1;
            const char *p = strrchr(sname, '_');
            int nl = p ? (int)(p - sname) - 4 : 0;
            snprintf(o->id_sym, sizeof(o->id_sym), "OVL_ID_%.*s", nl > 0 ? nl : 0, sname + 4);
        }
        char *semi = strchr(line, ';');
        if (!semi || n_all_syms >= MAX_ALL_SYMS) continue;
        char *p = semi + 1, *fields[6] = {0};
        for (int i = 0; i < 6; i++) {
            while (*p == ' ' || *p == '\t') p++;
            fields[i] = p;
            char *comma = strchr(p, ',');
            if (comma && i < 5) { *comma = 0; p = comma + 1; }
            else { char *nl = strpbrk(p, "\r\n"); if (nl) *nl = 0; break; }
        }
        if (!fields[0] || !fields[5] || !fields[5][0]) continue;
        if (strncmp(sym, "__", 2) == 0 && (ends_with(sym, "_head") || ends_with(sym, "_tail") || ends_with(sym, "_size"))) continue;
        SymInfo *s = &all_syms[n_all_syms++];
        snprintf(s->name, sizeof(s->name), "%s", sym);
        s->addr_raw = addr; s->is_const = (strcmp(fields[0], "const") == 0); s->mod_id = mod->mod_id;
        char *colon = strrchr(fields[5], ':');
        if (colon) { *colon = 0; s->line = atoi(colon + 1); resolve_mod_src_path(s->file, sizeof(s->file), fields[5], mod->dir_path); }
        else { s->file[0] = 0; s->line = 0; }
    }
    rewind(f);
    while (fgets(line, sizeof(line), f)) {
        char sym[128], val[32];
        if (sscanf(line, "%127s = %31s", sym, val) != 2 || val[0] != '$') continue;
        for (int i = 0; i < mod->novl; i++) if (strcmp(sym, mod->ovls[i].id_sym) == 0) mod->ovls[i].id = (int)strtol(val + 1, NULL, 16);
    }
    fclose(f);
    mod->sym_end = n_all_syms;
    for (int i = mod->sym_start; i < mod->sym_end; i++) if (!all_syms[i].is_const) all_syms[i].phys24 = mod_addr_to_phys24(mod, all_syms[i].addr_raw);
    return 0;
}

static void mod_add_line(ModuleCtx *mod, const char *file, int line, uint32_t phys24) {
    if (n_all_lines >= MAX_ALL_LINES || line <= 0 || strstr(file, "p3de_fw.inc")) return;
    for (int i = n_all_lines - 1; i >= 0 && i >= n_all_lines - 32; i--) {
        if (all_lines[i].mod_id != mod->mod_id) break;
        if (all_lines[i].line == line && strcmp(all_lines[i].file, file) == 0) return;
    }
    snprintf(all_lines[n_all_lines].file, sizeof(all_lines[n_all_lines].file), "%s", file);
    all_lines[n_all_lines].line = line;
    all_lines[n_all_lines].phys24 = phys24;
    all_lines[n_all_lines].mod_id = mod->mod_id;
    n_all_lines++; mod->line_count++;
}

static void mod_parse_lis(ModuleCtx *mod, const char *lis_path) {
    FILE *f = fopen(lis_path, "r");
    if (!f) return;
    char cur_sec[64] = "", c_file[256] = "", cur_asm[256];
    uint32_t sec_base = 0, pending_addr = 0;
    int sec_valid = 0, is_data = 0, has_pending = 0, c_line = 0;
    bool has_sym_base = false;
    FuncFrame *cur_fr = NULL;
    norm_rel_path(cur_asm, sizeof(cur_asm), lis_path);
    if (ends_with(cur_asm, ".lis")) cur_asm[strlen(cur_asm) - 4] = 0;

    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] != ' ' && line[0] != '\t' && line[0] != '\r' && line[0] != '\n') {
            char hdr[512]; snprintf(hdr, sizeof(hdr), "%s", line);
            char *nl = strpbrk(hdr, "\r\n"); if (nl) *nl = 0;
            size_t hlen = strlen(hdr);
            if (hlen > 1 && hdr[hlen - 1] == ':') { hdr[hlen - 1] = 0; norm_rel_path(cur_asm, sizeof(cur_asm), hdr); }
            continue;
        }
        if (strlen(line) < 32) continue;
        int lis_lnum = atoi(line);
        char off_str[8] = {0}, bytes_str[20] = {0};
        memcpy(off_str, line + 8, 4); memcpy(bytes_str, line + 14, 16);
        const char *src = line + 32; while (*src == ' ' || *src == '\t') src++;

        if (strncmp(src, "SECTION", 7) == 0 && isspace((unsigned char)src[7])) {
            cur_fr = NULL; const char *p = src + 7; while (*p == ' ' || *p == '\t') p++;
            int k = 0; while (p[k] && !isspace((unsigned char)p[k]) && p[k] != ';' && k < 63) { cur_sec[k] = p[k]; k++; }
            cur_sec[k] = 0; sec_base = mod_find_sec_head(mod, cur_sec, &sec_valid);
            has_sym_base = false; is_data = is_data_sec(cur_sec); has_pending = 0;
            continue;
        }
        if (src[0] == ';') {
            const char *p = src + 1; while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "Function ", 9) == 0 && n_all_frames < MAX_ALL_FRAMES) {
                cur_fr = &all_frames[n_all_frames++]; mod->frame_count++;
                memset(cur_fr, 0, sizeof(*cur_fr)); cur_fr->mod_id = mod->mod_id;
                sscanf(p + 9, "%63s", cur_fr->func_name); snprintf(cur_fr->file, sizeof(cur_fr->file), "%s", c_file);
                char sym_fn[80]; uint32_t fn_raw = 0; snprintf(sym_fn, sizeof(sym_fn), "_%s", cur_fr->func_name);
                if (mod_find_sym_raw(mod, sym_fn, c_file, &fn_raw)) cur_fr->start_phys = mod_addr_to_phys24(mod, fn_raw);
                continue;
            }
            const char *c1 = strchr(p, ':');
            if (c1 && isdigit((unsigned char)c1[1]) && strchr(c1 + 1, ':')) {
                size_t flen = (size_t)(c1 - p);
                if (flen > 0 && flen < sizeof(c_file)) {
                    char raw[256]; memcpy(raw, p, flen); raw[flen] = 0;
                    resolve_mod_src_path(c_file, sizeof(c_file), raw, mod->dir_path); c_line = atoi(c1 + 1);
                    if (cur_fr && cur_fr->file[0] == 0) snprintf(cur_fr->file, sizeof(cur_fr->file), "%s", c_file);
                }
            }
            continue;
        }
        bool is_func_lbl = (src[0] == '_' && strncmp(src, "l_", 2) != 0);
        if ((!has_sym_base || is_func_lbl) && (isalpha((unsigned char)src[0]) || src[0] == '_')) {
            const char *colon = strchr(src, ':'), *semi = strchr(src, ';');
            if (colon && (!semi || colon < semi)) {
                size_t llen = (size_t)(colon - src);
                if (llen > 0 && llen < 127) {
                    char lbl[128]; memcpy(lbl, src, llen); lbl[llen] = 0; uint32_t raw_addr = 0;
                    if (mod_find_sym_raw(mod, lbl, c_file, &raw_addr)) {
                        if (isxdigit((unsigned char)off_str[0])) {
                            sec_base = raw_addr - (uint32_t)strtoul(off_str, NULL, 16);
                            sec_valid = 1; has_sym_base = true; is_data = is_data_sec(cur_sec); has_pending = 0;
                        } else { pending_addr = raw_addr; has_pending = 1; }
                    }
                }
            }
        }
        if (!isxdigit((unsigned char)off_str[0]) || !isxdigit((unsigned char)bytes_str[0])) continue;
        uint32_t off = (uint32_t)strtoul(off_str, NULL, 16);
        if (has_pending) { sec_base = pending_addr - off; sec_valid = 1; has_sym_base = true; is_data = is_data_sec(cur_sec); has_pending = 0; }
        if (!sec_valid || is_data) continue;
        uint32_t phys = mod_addr_to_phys24(mod, sec_base + off);
        if (cur_fr) { if (cur_fr->start_phys == 0 || phys < cur_fr->start_phys) cur_fr->start_phys = phys; if (phys > cur_fr->end_phys) cur_fr->end_phys = phys + 4; }
        if (c_file[0] != 0) { if (!ends_with(c_file, ".h")) mod_add_line(mod, c_file, c_line, phys); }
        else { if (!ends_with(cur_asm, ".inc")) mod_add_line(mod, cur_asm, lis_lnum, phys); }
    }
    fclose(f);
}

static void mod_scan_dir(ModuleCtx *mod, const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (strcmp(dir, "build") == 0 && strcmp(de->d_name, "dos") == 0) continue;
        char sub[512];
        snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(sub, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) mod_scan_dir(mod, sub);
        else if (ends_with(sub, ".lis")) mod_parse_lis(mod, sub);
    }
    closedir(d);
}

static void write_dbg_json(const char *out_path, ModuleCtx *mods, int nmods) {
    FILE *out = fopen(out_path, "w");
    if (!out) { fprintf(stderr, "mkdbg: cannot create %s\n", out_path); exit(1); }
    fprintf(out, "{\n  "); json_key(out, "version"); fprintf(out, " 1,\n  ");
    json_key(out, "modules"); fprintf(out, " [\n");
    for (int i = 0; i < nmods; i++) {
        fprintf(out, "    {"); json_key(out, "id"); fprintf(out, "%d,", mods[i].mod_id);
        json_key(out, "map"); json_str(out, mods[i].map_path); fputc(',', out);
        json_key(out, "dir"); json_str(out, mods[i].dir_path); fputc(',', out);
        json_key(out, "base"); fputc(34, out); fprintf(out, "0x%06X", mods[i].base); fputc(34, out);
        fprintf(out, "}%s\n", (i + 1 < nmods) ? "," : "");
    }
    fprintf(out, "  ],\n  "); json_key(out, "lines"); fprintf(out, " [\n");
    for (int i = 0; i < n_all_lines; i++) {
        fprintf(out, "    {"); json_key(out, "m"); fprintf(out, "%d,", all_lines[i].mod_id);
        json_key(out, "f"); json_str(out, all_lines[i].file); fputc(',', out);
        json_key(out, "l"); fprintf(out, "%d,", all_lines[i].line);
        json_key(out, "p"); fputc(34, out); fprintf(out, "0x%06X", all_lines[i].phys24); fputc(34, out);
        fprintf(out, "}%s\n", (i + 1 < n_all_lines) ? "," : "");
    }
    fprintf(out, "  ],\n  "); json_key(out, "symbols"); fprintf(out, " [\n");
    for (int i = 0; i < n_all_syms; i++) {
        fprintf(out, "    {"); json_key(out, "m"); fprintf(out, "%d,", all_syms[i].mod_id);
        json_key(out, "n"); json_str(out, all_syms[i].name); fputc(',', out);
        json_key(out, "f"); json_str(out, all_syms[i].file); fputc(',', out);
        json_key(out, "l"); fprintf(out, "%d,", all_syms[i].line);
        json_key(out, "r"); fputc(34, out); fprintf(out, "0x%06X", all_syms[i].addr_raw); fputc(34, out); fputc(',', out);
        json_key(out, "p"); fputc(34, out); fprintf(out, "0x%06X", all_syms[i].phys24); fputc(34, out); fputc(',', out);
        json_key(out, "c"); fprintf(out, "%d", all_syms[i].is_const);
        fprintf(out, "}%s\n", (i + 1 < n_all_syms) ? "," : "");
    }
    fprintf(out, "  ],\n  "); json_key(out, "frames"); fprintf(out, " [\n");
    for (int i = 0; i < n_all_frames; i++) {
        FuncFrame *fr = &all_frames[i];
        fprintf(out, "    {"); json_key(out, "m"); fprintf(out, "%d,", fr->mod_id);
        json_key(out, "fn"); json_str(out, fr->func_name); fputc(',', out);
        json_key(out, "f"); json_str(out, fr->file); fputc(',', out);
        json_key(out, "s"); fputc(34, out); fprintf(out, "0x%06X", fr->start_phys); fputc(34, out); fputc(',', out);
        json_key(out, "e"); fputc(34, out); fprintf(out, "0x%06X", fr->end_phys); fputc(34, out);
        fprintf(out, "}%s\n", (i + 1 < n_all_frames) ? "," : "");
    }
    fprintf(out, "  ]\n}\n"); fclose(out);
}

int main(int argc, char **argv) {
    const char *out_path = "build/dbg.json";
    ModuleCtx mods[16]; int nmods = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "--mod") == 0 && i + 3 < argc && nmods < 16) {
            memset(&mods[nmods], 0, sizeof(ModuleCtx)); mods[nmods].mod_id = nmods;
            snprintf(mods[nmods].map_path, sizeof(mods[nmods].map_path), "%s", argv[++i]);
            snprintf(mods[nmods].dir_path, sizeof(mods[nmods].dir_path), "%s", argv[++i]);
            mods[nmods].base = (uint32_t)strtoul(argv[++i], NULL, 0); nmods++;
        }
    }
    if (nmods == 0) { fprintf(stderr, "Usage: %s -o <dbg.json> --mod <file.map> <lis_dir> <base>\n", argv[0]); return 1; }
    printf("===========================================================================\n");
    printf(" %-3s | %-28s | %-10s | %7s | %7s | %7s\n", "ID", "MAP FILE", "BASE", "SYMS", "LINES", "FRAMES");
    printf("-----+------------------------------+------------+---------+---------+--------\n");
    for (int i = 0; i < nmods; i++) {
        if (mod_parse_map(&mods[i]) == 0) {
            if (ends_with(mods[i].dir_path, ".lis")) mod_parse_lis(&mods[i], mods[i].dir_path);
            else mod_scan_dir(&mods[i], mods[i].dir_path);
        }
        printf(" %-3d | %-28s | 0x%06X   | %7d | %7d | %7d\n",
               mods[i].mod_id, mods[i].map_path, mods[i].base,
               mods[i].sym_end - mods[i].sym_start, mods[i].line_count, mods[i].frame_count);
    }
    printf("===========================================================================\n");
    write_dbg_json(out_path, mods, nmods);
    printf(" Generated   : %s (total lines: %d, symbols: %d)\n\n", out_path, n_all_lines, n_all_syms);
    return 0;
}
