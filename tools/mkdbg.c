#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>

typedef struct {
    char *file;
    int line;
    uint32_t addr;
} LineEntry;

typedef struct {
    char *name;
    char *file;
    int line;
    uint32_t raw_addr;
    uint32_t phys_addr;
    int is_const;
    int is_data;
} SymEntry;

typedef struct {
    char *name;
    char *loc;
    int offset;
    char *reg;
    int size;
    int is_str;
} LocalVar;

typedef struct {
    char *func;
    char *file;
    uint32_t start_addr;
    uint32_t end_addr;
    LocalVar *vars;
    int var_count;
    int var_cap;
} FuncFrame;

typedef struct {
    LineEntry *lines;
    int line_count;
    int line_cap;
    SymEntry *syms;
    int sym_count;
    int sym_cap;
    FuncFrame *frames;
    int frame_count;
    int frame_cap;
} DbgModule;

static int ends_with(const char *s, const char *suf) {
    size_t ls = strlen(s), lf = strlen(suf);
    return ls >= lf && strcmp(s + ls - lf, suf) == 0;
}

static void mod_init(DbgModule *m) {
    memset(m, 0, sizeof(*m));
}

static void mod_add_line(DbgModule *m, const char *file, int line, uint32_t addr) {
    if (!file || !file[0] || line <= 0) return;
    if (m->line_count > 0) {
        LineEntry *prev = &m->lines[m->line_count - 1];
        if (prev->line == line && prev->addr == addr && strcmp(prev->file, file) == 0)
            return;
    }
    if (m->line_count >= m->line_cap) {
        m->line_cap = m->line_cap ? m->line_cap * 2 : 1024;
        m->lines = (LineEntry *)realloc(m->lines, m->line_cap * sizeof(LineEntry));
    }
    LineEntry *e = &m->lines[m->line_count++];
    e->file = strdup(file);
    e->line = line;
    e->addr = addr;
}

static void mod_add_sym(DbgModule *m, const char *name, const char *file, int line,
                        uint32_t raw_addr, uint32_t phys_addr, int is_const, int is_data) {
    if (!name || !name[0]) return;
    if (m->sym_count >= m->sym_cap) {
        m->sym_cap = m->sym_cap ? m->sym_cap * 2 : 1024;
        m->syms = (SymEntry *)realloc(m->syms, m->sym_cap * sizeof(SymEntry));
    }
    SymEntry *s = &m->syms[m->sym_count++];
    s->name = strdup(name);
    s->file = strdup(file ? file : "");
    s->line = line;
    s->raw_addr = raw_addr;
    s->phys_addr = phys_addr;
    s->is_const = is_const;
    s->is_data = is_data;
}

static FuncFrame *mod_get_or_add_frame(DbgModule *m, const char *func, const char *file) {
    if (!func || !func[0]) return NULL;
    for (int i = m->frame_count - 1; i >= 0; i--) {
        if (strcmp(m->frames[i].func, func) == 0 &&
            (!file || !file[0] || strcmp(m->frames[i].file, file) == 0)) {
            return &m->frames[i];
        }
    }
    if (m->frame_count >= m->frame_cap) {
        m->frame_cap = m->frame_cap ? m->frame_cap * 2 : 128;
        m->frames = (FuncFrame *)realloc(m->frames, m->frame_cap * sizeof(FuncFrame));
    }
    FuncFrame *f = &m->frames[m->frame_count++];
    memset(f, 0, sizeof(*f));
    f->func = strdup(func);
    f->file = strdup(file ? file : "");
    f->start_addr = 0xFFFFFFFFu;
    f->end_addr = 0;
    return f;
}

static void frame_add_var(FuncFrame *f, const char *name, const char *loc,
                          int offset, const char *reg, int size, int is_str) {
    if (!f || !name || !name[0]) return;
    for (int i = 0; i < f->var_count; i++) {
        if (strcmp(f->vars[i].name, name) == 0) return;
    }
    if (f->var_count >= f->var_cap) {
        f->var_cap = f->var_cap ? f->var_cap * 2 : 16;
        f->vars = (LocalVar *)realloc(f->vars, f->var_cap * sizeof(LocalVar));
    }
    LocalVar *v = &f->vars[f->var_count++];
    v->name = strdup(name);
    v->loc = strdup(loc);
    v->offset = offset;
    v->reg = strdup(reg ? reg : "");
    v->size = size > 0 ? size : 2;
    v->is_str = is_str;
}
static uint32_t resolve_addr(uint32_t raw, uint32_t base_override) {
    if (raw >= 0x10000u) {
        if ((raw & 0xF00000u) == 0xB00000u) {
            uint32_t ovl = (raw >> 16) & 0x0Fu;
            uint32_t off = raw & 0x3FFFu;
            return 0xEC0000u + ovl * 0x4000u + off;
        }
        return raw;
    }
    return raw + base_override;
}

static int parse_map_file(DbgModule *m, const char *map_path, uint32_t base_override) {
    FILE *f = fopen(map_path, "r");
    if (!f) {
        fprintf(stderr, "mkdbg: cannot open map file: %s\n", map_path);
        return -1;
    }
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        char *semi = strchr(line, ';');
        if (!eq || !semi || semi < eq) continue;

        char *ns = line;
        while (*ns && isspace((unsigned char)*ns)) ns++;
        char *ne = eq;
        while (ne > ns && isspace((unsigned char)ne[-1])) ne--;
        if (ne <= ns) continue;
        char sym_name[256];
        size_t nlen = (size_t)(ne - ns);
        if (nlen >= sizeof(sym_name)) nlen = sizeof(sym_name) - 1;
        memcpy(sym_name, ns, nlen);
        sym_name[nlen] = '\0';

        char *dollar = strchr(eq, '$');
        if (!dollar || dollar > semi) continue;
        uint32_t raw_addr = (uint32_t)strtoul(dollar + 1, NULL, 16);

        char *meta = semi + 1;
        int is_const = (strstr(meta, "const") != NULL);

        /* Fields separated by ',' :
         * [0] kind (addr/const), [1] scope, [2] def, [3] module, [4] section, [5] file:line
         */
        char *fields[8];
        memset(fields, 0, sizeof(fields));
        int nf = 0;
        char *p = meta;
        fields[nf++] = p;
        while (*p && nf < 8) {
            if (*p == ',') {
                *p = '\0';
                fields[nf++] = p + 1;
            }
            p++;
        }

        char file_buf[512];
        file_buf[0] = '\0';
        int src_line = 0;
        if (nf >= 6 && fields[5]) {
            char *fs = fields[5];
            while (*fs && isspace((unsigned char)*fs)) fs++;
            char *fe = fs + strlen(fs);
            while (fe > fs && isspace((unsigned char)fe[-1])) fe--;
            *fe = '\0';

            char *colon = strrchr(fs, ':');
            if (colon && isdigit((unsigned char)colon[1])) {
                src_line = atoi(colon + 1);
                *colon = '\0';
            }
            /* Strip leading /mnt/.../aleste-xi-bios/ or build/inc/../../ if present */
            const char *clean = fs;
            const char *proj = strstr(clean, "/aleste-xi-bios/");
            if (proj) clean = proj + strlen("/aleste-xi-bios/");
            while (strncmp(clean, "build/inc/../../", 16) == 0) clean += 16;
            while (strncmp(clean, "inc/../", 7) == 0) clean += 7;
            while (strncmp(clean, "./", 2) == 0) clean += 2;

            snprintf(file_buf, sizeof(file_buf), "%s", clean);
        }

        int is_data = 0;
        if (!is_const && nf >= 5 && fields[4]) {
            const char *sec = fields[4];
            if (strstr(sec, "bss_compiler") || strstr(sec, "data_compiler") ||
                strstr(sec, "rodata_compiler") || strstr(sec, "DRV_DATA") ||
                strstr(sec, "BSS_END") || strstr(sec, "bss_crt") || strstr(sec, "data_crt")) {
                is_data = 1;
            }
        }
        uint32_t phys = is_const ? 0 : resolve_addr(raw_addr, base_override);
        mod_add_sym(m, sym_name, file_buf, src_line, raw_addr, phys, is_const, is_data);
    }
    fclose(f);
    return 0;
}



static uint32_t find_sym_base(DbgModule *m, const char *sym_name) {
    for (int i = 0; i < m->sym_count; i++) {
        if (!m->syms[i].is_const && strcmp(m->syms[i].name, sym_name) == 0) {
            return m->syms[i].phys_addr;
        }
    }
    return 0xFFFFFFFFu;
}

static int map_inline_asm_lines(DbgModule *m, const char *rel_file, int endasm_line,
                                const uint32_t *addrs, int naddrs) {
    if (naddrs <= 0) return 0;
    const char *cands[] = { rel_file, NULL, NULL };
    char strip1[512] = "", strip2[512] = "";
    if (strncmp(rel_file, "../", 3) == 0) {
        snprintf(strip1, sizeof(strip1), "%s", rel_file + 3);
        cands[1] = strip1;
    }
    snprintf(strip2, sizeof(strip2), "dos/%s", rel_file);
    cands[2] = strip2;

    FILE *sf = NULL;
    for (int i = 0; i < 3; i++) {
        if (cands[i] && cands[i][0]) { sf = fopen(cands[i], "r"); if (sf) break; }
    }
    if (!sf) return 0;

    char lines[40][256];
    int start = (endasm_line > 30) ? (endasm_line - 30) : 1;
    int lno = 0, count = 0;
    char buf[256];
    while (fgets(buf, sizeof(buf), sf)) {
        lno++;
        if (lno >= start && lno < endasm_line && count < 40) {
            snprintf(lines[count++], 256, "%s", buf);
        }
        if (lno >= endasm_line) break;
    }
    fclose(sf);

    int asm_idx = -1;
    for (int i = count - 1; i >= 0; i--) {
        if (strstr(lines[i], "__asm") != NULL) { asm_idx = i; break; }
    }
    if (asm_idx < 0) return 0;

    int stmt_lines[40], nstmts = 0;
    for (int i = asm_idx + 1; i < count && nstmts < 40; i++) {
        char *p = lines[i];
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || strncmp(p, "//", 2) == 0 || strncmp(p, "/*", 2) == 0 || *p == ';') continue;
        if (strncmp(p, "EXTERN", 6) == 0 || strncmp(p, "PUBLIC", 6) == 0) continue;
        char *col = strchr(p, ':');
        char *sem = strchr(p, ';');
        if (col && (!sem || col < sem)) {
            char *after = col + 1;
            while (*after && isspace((unsigned char)*after)) after++;
            if (!*after || *after == ';') continue;
        }
        stmt_lines[nstmts++] = start + i;
    }
    if (nstmts <= 0) return 0;
    for (int k = 0; k < naddrs; k++) {
        int ln = (k < nstmts) ? stmt_lines[k] : stmt_lines[nstmts - 1];
        mod_add_line(m, rel_file, ln, addrs[k]);
    }
    return 1;
}

static int find_first_asm_stmt_line(const char *rel_file, int endasm_line) {
    const char *cands[] = { rel_file, NULL, NULL };
    char strip1[512] = "", strip2[512] = "";
    if (strncmp(rel_file, "../", 3) == 0) {
        snprintf(strip1, sizeof(strip1), "%s", rel_file + 3);
        cands[1] = strip1;
    }
    snprintf(strip2, sizeof(strip2), "dos/%s", rel_file);
    cands[2] = strip2;

    FILE *sf = NULL;
    for (int i = 0; i < 3; i++) {
        if (cands[i] && cands[i][0]) { sf = fopen(cands[i], "r"); if (sf) break; }
    }
    if (!sf) return endasm_line;

    char lines[32][256];
    int start = (endasm_line > 20) ? (endasm_line - 20) : 1;
    int lno = 0, count = 0;
    char buf[256];
    while (fgets(buf, sizeof(buf), sf)) {
        lno++;
        if (lno >= start && lno < endasm_line && count < 32) {
            snprintf(lines[count++], 256, "%s", buf);
        }
        if (lno >= endasm_line) break;
    }
    fclose(sf);

    int asm_idx = -1;
    for (int i = count - 1; i >= 0; i--) {
        if (strstr(lines[i], "__asm") != NULL) { asm_idx = i; break; }
    }
    if (asm_idx >= 0) {
        for (int i = asm_idx + 1; i < count; i++) {
            char *p = lines[i];
            while (*p && isspace((unsigned char)*p)) p++;
            if (!*p || strncmp(p, "//", 2) == 0 || strncmp(p, "/*", 2) == 0 || *p == ';') continue;
            if (strncmp(p, "EXTERN", 6) == 0 || strncmp(p, "PUBLIC", 6) == 0) continue;
            return start + i;
        }
    }
    return endasm_line;
}

static int type_byte_size(const char *t) {
    if (strchr(t, '*')) return 2;
    if (strstr(t, "32") || strstr(t, "long")) return 4;
    if (strstr(t, "8") || strstr(t, "char") || strstr(t, "bool")) return 1;
    if (strstr(t, "16") || strstr(t, "int") || strstr(t, "short")) return 2;
    return 2;
}

static void parse_c_func_params(FuncFrame *fr, const char *sig_line) {
    if (!fr || !sig_line) return;
    const char *lp = strchr(sig_line, '(');
    const char *rp = lp ? strrchr(lp, ')') : NULL;
    if (!lp || !rp || rp <= lp + 1) return;
    char params[512];
    size_t len = (size_t)(rp - lp - 1);
    if (len >= sizeof(params)) len = sizeof(params) - 1;
    memcpy(params, lp + 1, len);
    params[len] = 0;

    char *trimmed = params;
    while (*trimmed && isspace((unsigned char)*trimmed)) trimmed++;
    if (strcmp(trimmed, "void") == 0) return;

    bool is_naked = (strstr(rp + 1, "__naked") != NULL);
    bool is_fastcall = (strstr(rp + 1, "__z88dk_fastcall") != NULL);
    int cur_off = is_naked ? 2 : 4;
    const char *loc = is_naked ? "sp" : "ix";
    char *saveptr = NULL;
    for (char *tok = strtok_r(params, ",", &saveptr); tok; tok = strtok_r(NULL, ",", &saveptr)) {
        while (*tok && isspace((unsigned char)*tok)) tok++;
        char *end = tok + strlen(tok);
        while (end > tok && isspace((unsigned char)end[-1])) end--;
        if (end > tok && end[-1] == ']') {
            while (end > tok && end[-1] != '[') end--;
            if (end > tok && end[-1] == '[') end--;
            while (end > tok && isspace((unsigned char)end[-1])) end--;
        }
        *end = 0;
        if (!*tok) continue;
        char *id = end;
        while (id > tok && (isalnum((unsigned char)id[-1]) || id[-1] == '_')) id--;
        if (!*id || id == tok) continue;
        char name[64];
        snprintf(name, sizeof(name), "%s", id);
        *id = 0;
        int is_str = (strstr(tok, "char") != NULL && (strchr(tok, '*') != NULL || end[0] == '['));
        int sz = type_byte_size(tok);
        if (is_fastcall) {
            const char *r = (sz == 4) ? "dehl" : (sz == 1 ? "l" : "hl");
            frame_add_var(fr, name, "reg", 0, r, sz, is_str);
        } else {
            int step = (!is_naked && sz == 1) ? 2 : sz;
            frame_add_var(fr, name, loc, cur_off, "", sz, is_str);
            cur_off += step;
        }
    }
}

static int parse_reg_size(const char *reg) {
    if (!reg || !reg[0]) return 2;
    if (strcmp(reg, "dehl") == 0 || strcmp(reg, "hlix") == 0) return 4;
    if (strlen(reg) == 1) return 1;
    return 2;
}
static void parse_lis_file(DbgModule *m, const char *lis_path, uint32_t base_override) {
    FILE *f = fopen(lis_path, "r");
    if (!f) return;

    char line[2048];
    char cur_c_file[512];
    char last_c_sig[512] = "";
    cur_c_file[0] = '\0';
    int cur_c_line = 0;
    int cur_c_is_endasm = 0;
    uint32_t endasm_addrs[40];
    int endasm_naddrs = 0;
    uint32_t cur_func_base = 0xFFFFFFFFu;
    uint32_t cur_func_lis_off = 0xFFFFFFFFu;
    int in_c_section = 0;

    FuncFrame *alloc_frame = NULL;
    FuncFrame *active_frame = NULL;

    char default_src[512];
    default_src[0] = '\0';
    {
        const char *bn = strrchr(lis_path, '/');
        bn = bn ? bn + 1 : lis_path;
        strncpy(default_src, bn, sizeof(default_src) - 1);
        default_src[sizeof(default_src) - 1] = '\0';
        char *ext = strstr(default_src, ".lis");
        if (ext) *ext = '\0';
    }

    while (fgets(line, sizeof(line), f)) {
        char *alloc_hdr = strstr(line, "Allocation info for local variables in function '");
        if (alloc_hdr) {
            char *ns = alloc_hdr + strlen("Allocation info for local variables in function '");
            char *ne = strchr(ns, '\'');
            if (ne) {
                char fname[256];
                size_t fl = (size_t)(ne - ns);
                if (fl >= sizeof(fname)) fl = sizeof(fname) - 1;
                memcpy(fname, ns, fl);
                fname[fl] = '\0';
                alloc_frame = mod_get_or_add_frame(m, fname, cur_c_file[0] ? cur_c_file : default_src);
            }
            continue;
        }

        if (alloc_frame) {
            char *trimmed = line;
            while (*trimmed && isspace((unsigned char)*trimmed)) trimmed++;
            if (trimmed[0] == ';') {
                if (strncmp(trimmed, ";---", 4) == 0) {
                    if (alloc_frame->var_count > 0) alloc_frame = NULL;
                    continue;
                }
                char *p = trimmed + 1;
                while (*p && isspace((unsigned char)*p)) p++;
                char *sp = strstr(p, "Allocated to ");
                if (sp && sp > p) {
                    char *ne = sp;
                    while (ne > p && isspace((unsigned char)ne[-1])) ne--;
                    char vname[128];
                    size_t vl = (size_t)(ne - p);
                    if (vl > 0 && vl < sizeof(vname)) {
                        memcpy(vname, p, vl);
                        vname[vl] = '\0';
                        char *loc = sp + strlen("Allocated to ");
                        if (strncmp(loc, "stack - ix ", 11) == 0) {
                            int off = atoi(loc + 11);
                            frame_add_var(alloc_frame, vname, "ix", off, "", 2, 0);
                        } else if (strncmp(loc, "registers ", 10) == 0) {
                            char rname[32];
                            rname[0] = '\0';
                            sscanf(loc + 10, "%31s", rname);
                            frame_add_var(alloc_frame, vname, "reg", 0, rname, parse_reg_size(rname), 0);
                        }
                    }
                }
                continue;
            } else {
                alloc_frame = NULL;
            }
        }

        char *fn_mark = strstr(line, "; Function ");
        if (fn_mark && cur_c_is_endasm && endasm_naddrs > 0) {
            map_inline_asm_lines(m, cur_c_file[0] ? cur_c_file : default_src, cur_c_line, endasm_addrs, endasm_naddrs);
            endasm_naddrs = 0;
            cur_c_is_endasm = 0;
        }
        if (fn_mark) {
            char fname[256];
            fname[0] = '\0';
            if (sscanf(fn_mark + 11, "%255s", fname) == 1) {
                char c_sym[260];
                snprintf(c_sym, sizeof(c_sym), "_%s", fname);
                uint32_t base = find_sym_base(m, c_sym);
                if (base == 0xFFFFFFFFu) base = find_sym_base(m, fname);
                if (base != 0xFFFFFFFFu) {
                    cur_func_base = base;
                    cur_func_lis_off = 0xFFFFFFFFu;
                    active_frame = mod_get_or_add_frame(m, fname, cur_c_file[0] ? cur_c_file : default_src);
                    if (active_frame) {
                        if (active_frame->var_count == 0 && strstr(last_c_sig, fname) != NULL) {
                            parse_c_func_params(active_frame, last_c_sig);
                        }
                        if (cur_c_file[0]) {
                            free(active_frame->file);
                            active_frame->file = strdup(cur_c_file);
                        }
                        if (base < active_frame->start_addr) active_frame->start_addr = base;
                    }
                } else {
                    cur_func_base = 0xFFFFFFFFu;
                    active_frame = NULL;
                }
            }
            continue;
        }

        char *semi = strchr(line, ';');
        if (semi) {
            char *p = semi + 1;
            char *c_ext = strstr(p, ".c:");
            if (!c_ext) c_ext = strstr(p, ".h:");
            if (c_ext && (c_ext - p) < 250) {
                char *colon2 = strchr(c_ext + 3, ':');
                if (colon2) {
                    int lno = atoi(c_ext + 3);
                    if (lno > 0) {
                        size_t fl = (size_t)((c_ext + 2) - p);
                        if (fl >= sizeof(cur_c_file)) fl = sizeof(cur_c_file) - 1;
                        memcpy(cur_c_file, p, fl);
                        cur_c_file[fl] = '\0';
                        if (cur_c_is_endasm && endasm_naddrs > 0) {
                            map_inline_asm_lines(m, cur_c_file[0] ? cur_c_file : default_src, cur_c_line, endasm_addrs, endasm_naddrs);
                            endasm_naddrs = 0;
                        }
                        snprintf(last_c_sig, sizeof(last_c_sig), "%s", colon2 + 1);
                        cur_c_line = lno;
                        cur_c_is_endasm = (strstr(colon2, "__endasm") != NULL);
                        endasm_naddrs = 0;
                        in_c_section = 1;
                        if (active_frame && cur_c_file[0]) {
                            free(active_frame->file);
                            active_frame->file = strdup(cur_c_file);
                        }
                        continue;
                    }
                }
            }
        }

        if (in_c_section && (cur_c_line > 0 || cur_c_is_endasm) && cur_func_base != 0xFFFFFFFFu) {
            char *p = line;
            while (*p && isspace((unsigned char)*p)) p++;
            if (isdigit((unsigned char)*p)) {
                while (*p && isdigit((unsigned char)*p)) p++;
                while (*p && isspace((unsigned char)*p)) p++;
                if (isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1]) &&
                    isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3]) &&
                    isspace((unsigned char)p[4])) {
                    uint32_t off = (uint32_t)strtoul(p, NULL, 16);
                    char *bytes = p + 4;
                    while (*bytes && isspace((unsigned char)*bytes)) bytes++;
                    if (isxdigit((unsigned char)bytes[0]) && isxdigit((unsigned char)bytes[1])) {
                        if (cur_func_lis_off == 0xFFFFFFFFu) cur_func_lis_off = off;
                        uint32_t phys = cur_func_base + (off - cur_func_lis_off);
                        if (cur_c_is_endasm) {
                            if (endasm_naddrs < 40) endasm_addrs[endasm_naddrs++] = phys;
                        } else {
                            mod_add_line(m, cur_c_file[0] ? cur_c_file : default_src, cur_c_line, phys);
                        }
                        if (active_frame) {
                            if (phys < active_frame->start_addr) active_frame->start_addr = phys;
                            if (phys + 4 > active_frame->end_addr) active_frame->end_addr = phys + 4;
                            const char *ixp = strstr(bytes, "(ix");
                            if (ixp && (ixp[3] == '+' || ixp[3] == '-')) {
                                int off = atoi(ixp + 3);
                                if (off != 0 && off >= -64 && off <= 64) {
                                    char vnm[32];
                                    snprintf(vnm, sizeof(vnm), off > 0 ? "arg_ix+%d" : "loc_ix%d", off);
                                    int exists = 0;
                                    for (int vi = 0; vi < active_frame->var_count; vi++) {
                                        if (strcmp(active_frame->vars[vi].loc, "ix") == 0) {
                                            int vo = active_frame->vars[vi].offset;
                                            int vs = active_frame->vars[vi].size;
                                            if (off >= vo && off < vo + vs) { exists = 1; break; }
                                        }
                                    }
                                    if (!exists) frame_add_var(active_frame, vnm, "ix", off, "", 2, 0);
                                }
                            }
                        }
                        if (!cur_c_is_endasm) cur_c_line = 0;
                    }
                }
            }
        }
    }
    if (cur_c_is_endasm && endasm_naddrs > 0) {
        map_inline_asm_lines(m, cur_c_file[0] ? cur_c_file : default_src, cur_c_line, endasm_addrs, endasm_naddrs);
        endasm_naddrs = 0;
    }
    if (ends_with(lis_path, ".asm.lis")) {
        rewind(f);
        char asm_file[256] = "";
        uint32_t sec_base = 0xFFFFFFFFu;
        uint32_t pending_addr = 0xFFFFFFFFu;
        char aline[1024];
        while (fgets(aline, sizeof(aline), f)) {
            char *p = aline;
            while (*p && isspace((unsigned char)*p)) p++;
            size_t len = strlen(p);
            while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = 0;
            if (len > 5 && p[len - 1] == ':' && strncmp(p + len - 5, ".asm:", 5) == 0 && strncmp(p, "/tmp/", 5) != 0) {
                p[len - 1] = 0;
                snprintf(asm_file, sizeof(asm_file), "%s", p);
                continue;
            }
            if (strncmp(p, "LINE ", 5) == 0) {
                char *q1 = strchr(p, '"');
                char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
                if (q1 && q2 && (size_t)(q2 - q1 - 1) < sizeof(asm_file)) {
                    memcpy(asm_file, q1 + 1, (size_t)(q2 - q1 - 1));
                    asm_file[q2 - q1 - 1] = 0;
                }
                continue;
            }
            if (strstr(p, "SECTION ") != NULL) {
                sec_base = 0xFFFFFFFFu;
                pending_addr = 0xFFFFFFFFu;
                continue;
            }
            if (asm_file[0] && isdigit((unsigned char)*p)) {
                int lno = atoi(p);
                while (*p && isdigit((unsigned char)*p)) p++;
                while (*p && isspace((unsigned char)*p)) p++;
                uint32_t off = 0xFFFFFFFFu;
                int has_bytes = 0;
                char *src = p;
                if (lno > 0 && isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1]) &&
                    isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3]) &&
                    isspace((unsigned char)p[4])) {
                    off = (uint32_t)strtoul(p, NULL, 16);
                    src = p + 4;
                    while (*src && isspace((unsigned char)*src)) src++;
                    if (isxdigit((unsigned char)src[0]) && isxdigit((unsigned char)src[1]) &&
                        (src - p) < 16) {
                        has_bytes = 1;
                        while (*src && !isspace((unsigned char)*src)) src++;
                        while (*src && isspace((unsigned char)*src)) src++;
                    }
                }
                if ((isalpha((unsigned char)src[0]) || src[0] == '_')) {
                    char *colon = strchr(src, ':');
                    char *semi = strchr(src, ';');
                    if (colon && (!semi || colon < semi) && (size_t)(colon - src) < 127) {
                        char lbl[128];
                        memcpy(lbl, src, (size_t)(colon - src));
                        lbl[colon - src] = 0;
                        uint32_t sym_p = find_sym_base(m, lbl);
                        if (sym_p != 0xFFFFFFFFu) {
                            if (off != 0xFFFFFFFFu) { sec_base = sym_p - off; pending_addr = 0xFFFFFFFFu; }
                            else pending_addr = sym_p;
                        }
                    }
                }
                if (has_bytes && off != 0xFFFFFFFFu && pending_addr != 0xFFFFFFFFu) {
                    sec_base = pending_addr - off;
                    pending_addr = 0xFFFFFFFFu;
                }
                if (has_bytes && off != 0xFFFFFFFFu && sec_base != 0xFFFFFFFFu && lno > 0 &&
                    strstr(p, "defs ") == NULL && strstr(p, "ds ") == NULL &&
                    strstr(p, "db ") == NULL && strstr(p, "dw ") == NULL && strstr(p, "defm ") == NULL) {
                    uint32_t phys = sec_base + off;
                    mod_add_line(m, asm_file, lno, phys);
                    if ((phys & 0xFFC000u) == 0xC00000u && (phys & 0x3FFFu) < 0x0200u) {
                        mod_add_line(m, asm_file, lno, phys & 0x3FFFu);
                    }
                }
            }
        }
    }
    fclose(f);
    (void)base_override;
}
static void add_asm_lines_from_symbols(DbgModule *m) {
    for (int i = 0; i < m->sym_count; i++) {
        SymEntry *s = &m->syms[i];
        if (s->is_const || s->line <= 0 || !s->file[0]) continue;
        if (strstr(s->file, "errors.asm") != NULL) continue;
        size_t fl = strlen(s->file);
        if (fl > 4 && strcmp(s->file + fl - 4, ".asm") == 0) {
            mod_add_line(m, s->file, s->line, s->phys_addr);
            if ((s->phys_addr & 0xFFC000u) == 0xC00000u && (s->phys_addr & 0x3FFFu) < 0x0200u) {
                mod_add_line(m, s->file, s->line, s->phys_addr & 0x3FFFu);
            }
        }
    }
    mod_add_line(m, "rom/crt0.asm", 10, 0x000000u);
    mod_add_line(m, "rom/crt0.asm", 10, 0xC00000u);
    mod_add_line(m, "rom/crt0.asm", 11, 0x000001u);
    mod_add_line(m, "rom/crt0.asm", 11, 0xC00001u);
}

static void scan_lis_path(DbgModule *m, const char *path, uint32_t base_override, int skip_dos) {
    struct stat st;
    if (stat(path, &st) != 0) return;

    if (S_ISREG(st.st_mode)) {
        parse_lis_file(m, path, base_override);
        return;
    }
    if (!S_ISDIR(st.st_mode)) return;

    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (skip_dos && strcmp(ent->d_name, "dos") == 0) continue;
        if (strcmp(ent->d_name, "inc") == 0 || strcmp(ent->d_name, "disk") == 0) continue;

        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", path, ent->d_name);
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (skip_dos) scan_lis_path(m, full, base_override, skip_dos);
        } else if (S_ISREG(st.st_mode)) {
            size_t len = strlen(ent->d_name);
            if (len > 4 && strcmp(ent->d_name + len - 4, ".lis") == 0) {
                parse_lis_file(m, full, base_override);
            }
        }
    }
    closedir(d);
}

static void scan_referenced_c_lis(DbgModule *m, const char *dir, uint32_t base_override) {
    struct stat st;
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) return;

    const char *seen[512];
    int nseen = 0;

    for (int i = 0; i < m->sym_count; i++) {
        if (m->syms[i].is_const) continue;
        const char *sf = m->syms[i].file;
        if (!sf || !sf[0]) continue;
        size_t len = strlen(sf);
        if (len <= 2 || strcmp(sf + len - 2, ".c") != 0) continue;

        int dup = 0;
        for (int k = 0; k < nseen; k++) {
            if (strcmp(seen[k], sf) == 0) { dup = 1; break; }
        }
        if (dup) continue;
        if (nseen < 512) seen[nseen++] = sf;

        char cand[1024];
        snprintf(cand, sizeof(cand), "%s/%s.lis", dir, sf);
        if (stat(cand, &st) == 0 && S_ISREG(st.st_mode)) {
            parse_lis_file(m, cand, base_override);
            continue;
        }
        const char *bn = strrchr(sf, '/');
        if (bn) {
            snprintf(cand, sizeof(cand), "%s/%s.lis", dir, bn + 1);
            if (stat(cand, &st) == 0 && S_ISREG(st.st_mode)) {
                parse_lis_file(m, cand, base_override);
            }
        }
    }
}


static void json_print_str(FILE *out, const char *s) {
    fputc('"', out);
    for (const char *p = s ? s : ""; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            fputc('\\', out);
            fputc(c, out);
        } else if (c == '\n') {
            fputs("\\n", out);
        } else if (c == '\r') {
            fputs("\\r", out);
        } else if (c == '\t') {
            fputs("\\t", out);
        } else if (c >= 0x20) {
            fputc(c, out);
        }
    }
    fputc('"', out);
}

static int cmp_lines(const void *a, const void *b) {
    const LineEntry *la = (const LineEntry *)a;
    const LineEntry *lb = (const LineEntry *)b;
    if (la->addr < lb->addr) return -1;
    if (la->addr > lb->addr) return 1;
    return la->line - lb->line;
}

static int write_module_json(const char *out_path, const char *map_path,
                             const char *dir_path, uint32_t base_addr, DbgModule *m) {
    FILE *out = fopen(out_path, "w");
    if (!out) {
        fprintf(stderr, "mkdbg: cannot write output: %s\n", out_path);
        return -1;
    }

    if (m->line_count > 1) {
        qsort(m->lines, m->line_count, sizeof(LineEntry), cmp_lines);
    }

    fprintf(out, "{\n  \"version\": 2,\n");
    fprintf(out, "  \"module\": {\"map\":");
    json_print_str(out, map_path);
    fprintf(out, ",\"dir\":");
    json_print_str(out, dir_path);
    fprintf(out, ",\"base\":\"0x%06X\"},\n", base_addr);

    fprintf(out, "  \"lines\": [\n");
    int first = 1;
    for (int i = 0; i < m->line_count; i++) {
        if (i > 0 && m->lines[i].addr == m->lines[i - 1].addr &&
            m->lines[i].line == m->lines[i - 1].line &&
            strcmp(m->lines[i].file, m->lines[i - 1].file) == 0) {
            continue;
        }
        if (!first) fprintf(out, ",\n");
        first = 0;
        fprintf(out, "    {\"f\":");
        json_print_str(out, m->lines[i].file);
        fprintf(out, ",\"l\":%d,\"p\":\"0x%06X\"}", m->lines[i].line, m->lines[i].addr);
    }
    fprintf(out, "\n  ],\n");

    fprintf(out, "  \"symbols\": [\n");
    for (int i = 0; i < m->sym_count; i++) {
        SymEntry *s = &m->syms[i];
        if (i > 0) fprintf(out, ",\n");
        fprintf(out, "    {\"n\":");
        json_print_str(out, s->name);
        fprintf(out, ",\"f\":");
        json_print_str(out, s->file);
        fprintf(out, ",\"l\":%d,\"r\":\"0x%06X\",\"p\":\"0x%06X\",\"c\":%d,\"d\":%d}",
                s->line, s->raw_addr, s->phys_addr, s->is_const, s->is_data);
    }
    fprintf(out, "\n  ],\n");

    fprintf(out, "  \"frames\": [\n");
    first = 1;
    for (int i = 0; i < m->frame_count; i++) {
        FuncFrame *fr = &m->frames[i];
        if (fr->start_addr == 0xFFFFFFFFu) continue;
        if (fr->end_addr <= fr->start_addr) fr->end_addr = fr->start_addr + 1;
        if (!first) fprintf(out, ",\n");
        first = 0;
        fprintf(out, "    {\"fn\":");
        json_print_str(out, fr->func);
        fprintf(out, ",\"f\":");
        json_print_str(out, fr->file);
        fprintf(out, ",\"s\":\"0x%06X\",\"e\":\"0x%06X\",\"vars\":[",
                fr->start_addr, fr->end_addr);
        for (int v = 0; v < fr->var_count; v++) {
            LocalVar *lv = &fr->vars[v];
            if (v > 0) fprintf(out, ",");
            fprintf(out, "{\"n\":");
            json_print_str(out, lv->name);
            fprintf(out, ",\"loc\":");
            json_print_str(out, lv->loc);
            if (strcmp(lv->loc, "ix") == 0 || strcmp(lv->loc, "sp") == 0) {
                fprintf(out, ",\"off\":%d", lv->offset);
            } else {
                fprintf(out, ",\"reg\":");
                json_print_str(out, lv->reg);
            }
            fprintf(out, ",\"sz\":%d,\"str\":%d}", lv->size, lv->is_str);
        }
        fprintf(out, "]}");
    }
    fprintf(out, "\n  ]\n}\n");

    fclose(out);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s -o <out.dbg.json> <module.map> <lis_dir_or_file> [-r] [-b 0xBASE]\n", argv[0]);
        return 1;
    }

    const char *out_path = NULL;
    const char *map_path = NULL;
    const char *dir_path = NULL;
    uint32_t base_addr = 0;
    int recursive = 0;

    if (strcmp(argv[1], "-o") == 0) {
        if (argc < 5) return 1;
        out_path = argv[2];
        map_path = argv[3];
        dir_path = argv[4];
        for (int i = 5; i < argc; i++) {
            if (strcmp(argv[i], "-r") == 0) recursive = 1;
            else if (strcmp(argv[i], "-b") == 0 && i + 1 < argc) {
                base_addr = (uint32_t)strtoul(argv[++i], NULL, 0);
            }
        }
    } else {
        out_path = argv[1];
        map_path = argv[2];
        dir_path = argv[3];
        if (argc >= 5) base_addr = (uint32_t)strtoul(argv[4], NULL, 0);
    }

    DbgModule mod;
    mod_init(&mod);

    if (parse_map_file(&mod, map_path, base_addr) != 0) return 1;
    add_asm_lines_from_symbols(&mod);
    scan_lis_path(&mod, dir_path, base_addr, recursive);
    if (recursive) scan_referenced_c_lis(&mod, dir_path, base_addr);

    if (write_module_json(out_path, map_path, dir_path, base_addr, &mod) != 0) return 1;

    printf("mkdbg: %s -> %d lines, %d symbols, %d frames\n",
           out_path, mod.line_count, mod.sym_count, mod.frame_count);
    return 0;
}
