// tools/aleste-dap.c — Нативный DAP-адаптер для VS Code <-> alestelx (GDB RSP)
// с 24-битными физическими адресами
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_SECS 64
#define MAX_OVLS 16
#define MAX_SYMS 8192
#define MAX_LINES 65536
#define MAX_BPS 256

typedef struct {
  char name[64];
  uint32_t head;
} SecInfo;

typedef struct {
  char name[64];
  char id_sym[64];
  int id;
  uint32_t head;
} OvlInfo;

typedef struct {
  char name[128];
  char file[256];
  int line;
  uint32_t addr_raw;
  uint32_t phys24;
  int is_const;
} SymInfo;

typedef struct {
  char file[256];
  int line;
  uint32_t phys24;
} LineMap;


static SecInfo secs[MAX_SECS];
static int nsec = 0;

static OvlInfo ovls[MAX_OVLS];
static int novl = 0;

static SymInfo syms[MAX_SYMS];
static int nsym = 0;

static LineMap lmap[MAX_LINES];
static int nlmap = 0;

typedef struct {
    char file[256];
    uint32_t phys;
} ActiveBp;

#define MAX_STRUCTS 128
#define MAX_FIELDS  32
#define MAX_VARTYPES 1024
#define MAX_EXPAND  512

typedef struct {
    char name[48];
    char type_str[32];
    int offset;
    int size;       // размер одного элемента (1, 2, 4 или sizeof вложенной структуры)
    int array_len;  // 0 если не массив, иначе число элементов
    int struct_idx; // >= 0 если поле само является структурой
    bool is_ptr;
} StructField;

typedef struct {
    char name[64];
    int total_size;
    StructField fields[MAX_FIELDS];
    int nfields;
} StructDef;

typedef struct {
    char name[64];
    char type_str[32];
    int struct_idx;
    int array_len;
    bool is_ptr;
} VarTypeInfo;

typedef struct {
    uint32_t base_addr;
    bool is_phys;
    int struct_idx;
    int elem_size;
    int array_len;
} ExpandNode;

static StructDef structs[MAX_STRUCTS];
static int nstructs = 0;

static VarTypeInfo vartypes[MAX_VARTYPES];
static int nvartypes = 0;

static ExpandNode expand_nodes[MAX_EXPAND];
static int expand_cursor = 0;

static ActiveBp active_bps[MAX_BPS];
static int n_active_bps = 0;

typedef struct {
    char name[48];
    char type_str[32];
    int ix_off;
    int size;
} LocalVar;

typedef struct {
    char func_name[64];
    char file[256];
    uint32_t start_phys;
    uint32_t end_phys;
    LocalVar vars[24];
    int nvars;
} FuncFrame;

#define MAX_FRAMES 512
static FuncFrame frames[MAX_FRAMES];
static int nframes = 0;

static char workspace_root[512] = ".";
static char map_path_cfg[512] = "build/aleste.map";
static char build_dir_cfg[512] = "build";
static bool is_com_mode = false;

static uint32_t dyn_phys_base = 0;      // 0 = обычный режим BIOS (0xC00000 / 0xEC0000), иначе база в 24-бит (напр. 0xF40000)
static char dyn_src_prefix[256] = "";   // папка загруженного .map (напр. "dos/p3de")

static char gdb_host[128] = "127.0.0.1";
static int gdb_port = 2345;

static int gdb_sock = -1;
static bool gdb_no_ack = false;
static bool target_running = false;
static int dap_seq = 1;
static uint32_t temp_step_bp = 0;
static char step_start_file[256] = "";
static int step_start_line = 0;

// Кэш последних регистров Z80: AF BC DE HL AF' BC' DE' HL' IX IY SP PC
static uint16_t z80_regs[12];
static uint16_t mmu_regs[7]; // [0]=ctrl/page, [1]=slots S/U, [2]=SB01, [3]=SB23, [4]=UB01, [5]=UB23, [6]=gate
static uint32_t cur_phys_pc = 0xC00000;

static void gdb_monitor(const char *mon_cmd);

static char data_secs[32][64];
static int ndata_secs = 0;

static bool is_data_section(const char *sec) {
    if (!sec || !sec[0]) return false;
    for (int i = 0; i < ndata_secs; i++) {
        if (strcmp(data_secs[i], sec) == 0) return true;
    }
    return false;
}
// -------------------- Утилиты строк и путей --------------------

static int ends_with(const char *s, const char *suf) {
  size_t ls = strlen(s), lf = strlen(suf);
  return ls >= lf && strcmp(s + ls - lf, suf) == 0;
}

static void norm_rel_path(char *dst, size_t cap, const char *src) {
  // Превращаем абсолютный путь в относительный от workspace_root
  size_t wlen = strlen(workspace_root);
  if (wlen > 0 && strncmp(src, workspace_root, wlen) == 0) {
    src += wlen;
    while (*src == '/' || *src == '\\')
      src++;
  } else {
    const char *p = strstr(src, "/aleste-xi-bios/");
    if (p)
      src = p + strlen("/aleste-xi-bios/");
  }
  while (strncmp(src, "./", 2) == 0)
    src += 2;
  snprintf(dst, cap, "%s", src);
  for (char *q = dst; *q; q++)
    if (*q == '\\')
      *q = '/';
}

static void fix_win_path(char *s) {
    for (char *q = s; *q; q++) if (*q == '\\') *q = '/';
    if (isalpha((unsigned char)s[0]) && s[1] == ':' && s[2] == '/') {
        char drv = (char)tolower((unsigned char)s[0]);
        memmove(s + 6, s + 3, strlen(s + 3) + 1);
        memcpy(s, "/mnt/", 5);
        s[5] = drv;
    }
}

static void make_abs_path(char *dst, size_t cap, const char *rel) {
    fix_win_path(workspace_root);
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", rel);
    fix_win_path(tmp);
    if (tmp[0] == '/') snprintf(dst, cap, "%s", tmp);
    else snprintf(dst, cap, "%s/%s", workspace_root, tmp);
}

static void sync_all_breakpoints(void) {
    gdb_monitor("bc all");
    for (int i = 0; i < n_active_bps; i++) {
        char mcmd[64];
        snprintf(mcmd, sizeof(mcmd), "b p:%06X", active_bps[i].phys);
        gdb_monitor(mcmd);
    }
    if (temp_step_bp != 0) {
        char mcmd[64];
        snprintf(mcmd, sizeof(mcmd), "b p:%06X", temp_step_bp);
        gdb_monitor(mcmd);
    }
}


static uint32_t get_call_next_offset(uint8_t op) {
    // CALL nn (0xCD) или условные CALL cc, nn
    if (op == 0xCD || op == 0xC4 || op == 0xCC || op == 0xD4 ||
        op == 0xDC || op == 0xE4 || op == 0xEC || op == 0xF4 || op == 0xFC) {
        return 3;
    }
    // RST 00h..38h
    if ((op & 0xC7) == 0xC7) {
        return 1;
    }
    return 0;
}


// -------------------- Преобразование в 24-битный физический адрес --------------------

static int get_ovl_id_by_hi(uint8_t hi) {
  for (int i = 0; i < novl; i++) {
    if (((ovls[i].head >> 16) & 0xFF) == hi)
      return ovls[i].id;
  }
  return -1;
}

/*
 * Архитектура 24-битной адресации Aleste LX и трансляция адресов линковщика z80asm:
 *
 * 1. Физическое адресное пространство машины — линейное, 16 МБ (0x000000..0xFFFFFF):
 *      [23:22] slot   (2 бита)  — номер 4-мегабайтного слота (0..3)
 *      [21:16] blk64k (6 бит)   — номер 64-килобайтного блока внутри слота (0..63)
 *      [15:14] seg16k (2 бита)  — номер 16-килобайтного сегмента внутри блока (0..3)
 *      [13:0]  offset (14 бит)  — смещение внутри 16-килобайтного сегмента (0x0000..0x3FFF)
 *    Старшие 8 бит [23:16] задают сквозной номер 64-килобайтного блока (0..255 на все 16 МБ),
 *    а старшие 10 бит [23:14] — сквозной номер 16-килобайтного сегмента (0..1023).
 *
 * 2. Преимущества модели 64К-блоков в старшем байте 24-битного адреса:
 *    - Покрывает все 16 МБ памяти и все 4 слота без потери адресных линий.
 *    - Непрерывный код размером до 64 КБ (например, BIOS или программа) свободно
 *      переходит через границы 16 КБ внутри одного 64К-блока без разрыва адресации.
 *
 * 3. Правила размещения секций BIOS (asm/sections.asm -> mkrom.c -> LX.ROM):
 *    - Резидентный BIOS (ORG 0x0000..0xFFFF в .map, старший байт 0x00) загружается
 *      в первый 64К-блок ROM по физическим адресам 0xC00000..0xC0FFFF.
 *    - Оверлеи OVL_<NAME>_P1 компилируются под окно Z80 P1 (0x4000..0x7FFF) с логическим
 *      префиксом 0xB0 + OVL_ID (0xB04000, 0xB14000, 0xB24000), а mkrom складывает их
 *      во вторую половину LX.ROM начиная с 0xEC0000 (по 16 КБ на оверлей:
 *      0xEC0000 + OVL_ID * 0x4000).
 *    - Если старший байт уже указывает на реальный физический блок (например, 0xC0..0xFF
 *      или 0x01..0xAF), адрес используется напрямую без смещения.
 */
static uint32_t addr_to_phys24(uint32_t addr24, uint32_t base) {
    uint16_t a16 = (uint16_t)(addr24 & 0xFFFF);
    uint8_t hi = (uint8_t)((addr24 >> 16) & 0xFF);

    if (hi >= 0xB0 && hi <= 0xB3) {
        int id = get_ovl_id_by_hi(hi);
        if (id >= 0) {
            return 0xEC0000u + ((uint32_t)id << 14) + (a16 & 0x3FFF);
        }
    }
    if (hi == 0x00) {
        return base + a16;
    }
    return addr24 & 0xFFFFFFu;
}


// -------------------- Парсинг .map и .lis --------------------

static uint32_t find_sec_head(const char *sec_name, int *found) {
  for (int i = 0; i < nsec; i++) {
    if (strcmp(secs[i].name, sec_name) == 0) {
      *found = 1;
      return secs[i].head;
    }
  }
  *found = 0;
  return 0;
}

static int find_sym_raw(const char *name, uint32_t *out) {
  for (int i = nsym - 1; i >= 0; i--) {
    if (!syms[i].is_const && strcmp(syms[i].name, name) == 0) {
      *out = syms[i].addr_raw;
      return 1;
    }
  }
  return 0;
}


static void parse_map_file(const char *path, uint32_t base, const char *src_dir) {
  FILE *f = fopen(path, "r");
  if (!f)
    return;
  nsec = 0;
  int ovl_start = novl;
  int sym_start = nsym;

  char line[1024];
  while (fgets(line, sizeof(line), f)) {
    char sym[128], eq[8], val[32];
    if (sscanf(line, "%127s %7s %31s", sym, eq, val) != 3 || val[0] != '$')
      continue;
    uint32_t addr = (uint32_t)strtoul(val + 1, NULL, 16);

    if (strncmp(sym, "__", 2) == 0 && ends_with(sym, "_head") &&
        nsec < MAX_SECS) {
      size_t len = strlen(sym) - 7;
      if (len > 0 && len < sizeof(secs[0].name)) {
        memcpy(secs[nsec].name, sym + 2, len);
        secs[nsec].name[len] = 0;
        secs[nsec].head = addr;
        nsec++;
      }
    }
    if (strncmp(sym, "__OVL_", 6) == 0 && ends_with(sym, "_head") &&
        novl < MAX_OVLS) {
      char sname[64];
      snprintf(sname, sizeof(sname), "%.*s", (int)strlen(sym) - 7, sym + 2);
      OvlInfo *o = &ovls[novl++];
      snprintf(o->name, sizeof(o->name), "%s", sname);
      o->head = addr;
      o->id = -1;
      const char *p = strrchr(sname, '_');
      int nl = p ? (int)(p - sname) - 4 : 0;
      snprintf(o->id_sym, sizeof(o->id_sym), "OVL_ID_%.*s", nl > 0 ? nl : 0,
               sname + 4);
    }

    char *semi = strchr(line, ';');
    if (!semi || nsym >= MAX_SYMS)
      continue;
    char *p = semi + 1;
    char *fields[6] = {0};
    for (int i = 0; i < 6; i++) {
      while (*p == ' ' || *p == '\t')
        p++;
      fields[i] = p;
      char *comma = strchr(p, ',');
      if (comma && i < 5) {
        *comma = 0;
        p = comma + 1;
      } else {
        char *nl = strpbrk(p, "\r\n");
        if (nl)
          *nl = 0;
        break;
      }
    }
    if (!fields[0] || !fields[5] || !fields[5][0])
      continue;
    if (strncmp(sym, "__", 2) == 0 &&
        (ends_with(sym, "_head") || ends_with(sym, "_tail") ||
         ends_with(sym, "_size")))
      continue;

    SymInfo *s = &syms[nsym++];
    snprintf(s->name, sizeof(s->name), "%s", sym);
    s->addr_raw = addr;
    s->is_const = (strcmp(fields[0], "const") == 0);

    char *colon = strrchr(fields[5], ':');
    if (colon) {
      *colon = 0;
      s->line = atoi(colon + 1);
      if (src_dir && src_dir[0] && !strchr(fields[5], '/') && !strchr(fields[5], '\\')) {
        char prefixed[512];
        snprintf(prefixed, sizeof(prefixed), "%s/%s", src_dir, fields[5]);
        norm_rel_path(s->file, sizeof(s->file), prefixed);
      } else {
        norm_rel_path(s->file, sizeof(s->file), fields[5]);
      }
    } else {
      s->file[0] = 0;
      s->line = 0;
    }
  }

  rewind(f);
  while (fgets(line, sizeof(line), f)) {
    char sym[128], val[32];
    if (sscanf(line, "%127s = %31s", sym, val) != 2 || val[0] != '$')
      continue;
    for (int i = ovl_start; i < novl; i++) {
      if (strcmp(sym, ovls[i].id_sym) == 0)
        ovls[i].id = (int)strtol(val + 1, NULL, 16);
    }
  }
  fclose(f);

  for (int i = sym_start; i < nsym; i++) {
    if (!syms[i].is_const)
      syms[i].phys24 = addr_to_phys24(syms[i].addr_raw, base);
  }
}


static void add_line_map(const char *file, int line, uint32_t phys24) {
  if (nlmap >= MAX_LINES || line <= 0)
    return;
  if (strstr(file, "p3de_fw.inc"))
    return;
  // Избегаем дубликатов подряд
  if (nlmap > 0 && lmap[nlmap - 1].line == line &&
      strcmp(lmap[nlmap - 1].file, file) == 0)
    return;
  snprintf(lmap[nlmap].file, sizeof(lmap[nlmap].file), "%s", file);
  lmap[nlmap].line = line;
  lmap[nlmap].phys24 = phys24;
  nlmap++;
}

static int find_struct_idx(const char *type_name) {
    char clean[64];
    const char *p = type_name;
    while (*p && isspace((unsigned char)*p)) p++;
    if (strncmp(p, "const", 5) == 0 && isspace((unsigned char)p[5])) {
        p += 5;
        while (*p && isspace((unsigned char)*p)) p++;
    }
    if (strncmp(p, "struct", 6) == 0 && isspace((unsigned char)p[6])) {
        p += 6;
        while (*p && isspace((unsigned char)*p)) p++;
    }
    int k = 0;
    while (p[k] && (isalnum((unsigned char)p[k]) || p[k] == '_') && k < 63) {
        clean[k] = p[k];
        k++;
    }
    clean[k] = 0;
    if (k == 0) return -1;
    for (int i = 0; i < nstructs; i++) {
        if (strcmp(structs[i].name, clean) == 0) return i;
    }
    return -1;
}

static int c_type_size(const char *t) {
    if (strchr(t, '*')) return 2;
    if (strstr(t, "8")) return 1;
    int sidx = find_struct_idx(t);
    if (sidx >= 0 && structs[sidx].total_size > 0) return structs[sidx].total_size;
    if (strstr(t, "32") || strstr(t, "long") || strstr(t, "float")) return 4;
    if (strstr(t, "16") || strstr(t, "int") || strstr(t, "short")) return 2;
    return 1;
}



static int alloc_expand_node(uint32_t base_addr, bool is_phys, int struct_idx, int elem_size, int array_len) {
    int slot = expand_cursor % MAX_EXPAND;
    expand_cursor++;
    expand_nodes[slot].base_addr = base_addr;
    expand_nodes[slot].is_phys = is_phys;
    expand_nodes[slot].struct_idx = struct_idx;
    expand_nodes[slot].elem_size = elem_size;
    expand_nodes[slot].array_len = array_len;
    return 1000 + slot;
}

static void sanitize_json_str(char *s) {
    for (char *p = s; *p; p++) {
        if (*p == '\n' || *p == '\r' || *p == '\t') *p = ' ';
        else if (*p == '"' || *p == '\\') *p = '_';
    }
    // Сжимаем двойные пробелы и обрезаем края
    char *dst = s;
    bool prev_sp = true;
    for (char *p = s; *p; p++) {
        if (*p == ' ') {
            if (!prev_sp) *dst++ = ' ';
            prev_sp = true;
        } else {
            *dst++ = *p;
            prev_sp = false;
        }
    }
    if (dst > s && dst[-1] == ' ') dst--;
    *dst = 0;
}

static void parse_struct_body(StructDef *sd, const char *body) {
    int cur_off = 0;
    const char *p = body;
    while (*p && sd->nfields < MAX_FIELDS) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;

        // Пропускаем блочные комментарии /* ... */
        if (p[0] == '/' && p[1] == '*') {
            const char *endc = strstr(p + 2, "*/");
            if (!endc) break;
            p = endc + 2;
            continue;
        }
        // Пропускаем однострочные комментарии // ...
        if (p[0] == '/' && p[1] == '/') {
            const char *nl = strpbrk(p + 2, "\r\n");
            if (!nl) break;
            p = nl + 1;
            continue;
        }
        // Пропускаем вложенные анонимные union/struct { ... }
        if (strchr(p, '{') && (!strchr(p, ';') || strchr(p, '{') < strchr(p, ';'))) {
            const char *b = strchr(p, '{') + 1;
            int depth = 1;
            while (*b && depth > 0) {
                if (*b == '{') depth++;
                else if (*b == '}') depth--;
                b++;
            }
            const char *semi = strchr(b, ';');
            if (!semi) break;
            p = semi + 1;
            continue;
        }

        const char *semi = strchr(p, ';');
        if (!semi) break;

        char stmt[256];
        size_t slen = (size_t)(semi - p);
        if (slen >= sizeof(stmt)) slen = sizeof(stmt) - 1;
        memcpy(stmt, p, slen);
        stmt[slen] = 0;
        p = semi + 1;

        // Удаляем /* ... */ внутри строки поля
        char *c1;
        while ((c1 = strstr(stmt, "/*")) != NULL) {
            char *c2 = strstr(c1 + 2, "*/");
            if (c2) memmove(c1, c2 + 2, strlen(c2 + 2) + 1);
            else { *c1 = 0; break; }
        }
        char *cmt = strstr(stmt, "//");
        if (cmt) *cmt = 0;

        sanitize_json_str(stmt);
        if (!stmt[0]) continue;

        int arr_len = 0;
        char *lbr = strchr(stmt, '[');
        if (lbr) {
            arr_len = atoi(lbr + 1);
            if (arr_len <= 0) arr_len = 1;
            *lbr = 0;
            sanitize_json_str(stmt);
        }

        char *end = stmt + strlen(stmt);
        char *id = end;
        while (id > stmt && (isalnum((unsigned char)id[-1]) || id[-1] == '_')) id--;
        if (id <= stmt || !*id) continue;

        StructField *fld = &sd->fields[sd->nfields++];
        snprintf(fld->name, sizeof(fld->name), "%s", id);
        snprintf(fld->type_str, sizeof(fld->type_str), "%.*s", (int)(id - stmt), stmt);
        sanitize_json_str(fld->name);
        sanitize_json_str(fld->type_str);

        fld->is_ptr = (strchr(fld->type_str, '*') != NULL);
        fld->struct_idx = find_struct_idx(fld->type_str);
        fld->size = c_type_size(fld->type_str);
        fld->array_len = arr_len;
        fld->offset = cur_off;

        int total_fld_bytes = fld->size * (arr_len > 0 ? arr_len : 1);
        cur_off += total_fld_bytes;
    }
    sd->total_size = cur_off;
}


static void parse_c_or_h_types(const char *filepath) {
    FILE *f = fopen(filepath, "r");
    if (!f) return;

    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz <= 0 || fsz > 512 * 1024) { fclose(f); return; }

    char *buf = (char *)malloc((size_t)fsz + 1);
    if (!buf) { fclose(f); return; }
    size_t got = fread(buf, 1, (size_t)fsz, f);
    buf[got] = 0;
    fclose(f);

    // 1. Ищем typedef struct [Tag] { ... } TypeName; и struct TypeName { ... };
    const char *p = buf;
    while ((p = strstr(p, "struct")) != NULL) {
        if (p > buf && (isalnum((unsigned char)p[-1]) || p[-1] == '_')) { p += 6; continue; }
        if (isalnum((unsigned char)p[6]) || p[6] == '_') { p += 6; continue; }

        bool is_typedef = false;
        const char *back = p;
        while (back > buf && isspace((unsigned char)back[-1])) back--;
        if (back - buf >= 7 && strncmp(back - 7, "typedef", 7) == 0) is_typedef = true;

        const char *q = p + 6;
        while (*q && isspace((unsigned char)*q)) q++;
        char tag[64] = "";
        int tk = 0;
        while (q[tk] && (isalnum((unsigned char)q[tk]) || q[tk] == '_') && tk < 63) {
            tag[tk] = q[tk];
            tk++;
        }
        tag[tk] = 0;
        q += tk;
        while (*q && isspace((unsigned char)*q)) q++;

        if (*q != '{') { p += 6; continue; }
        const char *bstart = q + 1;
        int depth = 1;
        const char *b = bstart;
        while (*b && depth > 0) {
            if (*b == '{') depth++;
            else if (*b == '}') depth--;
            if (depth > 0) b++;
        }
        if (depth != 0) break;

        char *body = (char *)malloc((size_t)(b - bstart) + 1);
        if (body) {
            memcpy(body, bstart, (size_t)(b - bstart));
            body[b - bstart] = 0;

            const char *after = b + 1;
            while (*after && isspace((unsigned char)*after)) after++;
            char tname[64] = "";
            if (is_typedef) {
                int nk = 0;
                while (after[nk] && (isalnum((unsigned char)after[nk]) || after[nk] == '_') && nk < 63) {
                    tname[nk] = after[nk];
                    nk++;
                }
                tname[nk] = 0;
            }
            const char *final_name = is_typedef ? tname : tag;
            if (final_name[0] && find_struct_idx(final_name) < 0 && nstructs < MAX_STRUCTS) {
                StructDef *sd = &structs[nstructs++];
                memset(sd, 0, sizeof(*sd));
                snprintf(sd->name, sizeof(sd->name), "%s", final_name);
                parse_struct_body(sd, body);
            }
            free(body);
        }
        p = b + 1;
    }

    // 2. Для .c файлов запоминаем типы глобальных и static переменных для сопоставления с .map
    if (ends_with(filepath, ".c")) {
        char *line = strtok(buf, "\r\n");
        while (line) {
            char *s = line;
            while (*s && isspace((unsigned char)*s)) s++;
            if (strncmp(s, "static", 6) == 0 && isspace((unsigned char)s[6])) {
                s += 6;
                while (*s && isspace((unsigned char)*s)) s++;
            }
            if (strncmp(s, "const", 5) == 0 && isspace((unsigned char)s[5])) {
                s += 5;
                while (*s && isspace((unsigned char)*s)) s++;
            }
            char *semi = strchr(s, ';');
            if (semi && !strchr(s, '(') && nvartypes < MAX_VARTYPES) {
                *semi = 0;
                char *eq = strchr(s, '=');
                if (eq) *eq = 0;
                int arr_len = 0;
                char *lbr = strchr(s, '[');
                if (lbr) { arr_len = atoi(lbr + 1); *lbr = 0; }
                char *end = s + strlen(s);
                while (end > s && isspace((unsigned char)end[-1])) *--end = 0;
                char *id = end;
                while (id > s && (isalnum((unsigned char)id[-1]) || id[-1] == '_')) id--;
                if (id > s && *id) {
                    char tstr[32];
                    snprintf(tstr, sizeof(tstr), "%.*s", (int)(id - s), s);
                    char *te = tstr + strlen(tstr);
                    while (te > tstr && isspace((unsigned char)te[-1])) *--te = 0;
                    int sidx = find_struct_idx(tstr);
                    bool is_ptr = (strchr(tstr, '*') != NULL);
                    if (sidx >= 0 || arr_len > 0 || is_ptr) {
                        VarTypeInfo *vt = &vartypes[nvartypes++];
                        snprintf(vt->name, sizeof(vt->name), "%s", id);
                        snprintf(vt->type_str, sizeof(vt->type_str), "%s", tstr);
                        vt->struct_idx = sidx;
                        vt->array_len = arr_len;
                        vt->is_ptr = is_ptr;
                    }
                }
            }
            line = strtok(NULL, "\r\n");
        }
    }
    free(buf);
}

static void scan_types_dir(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char sub[512];
        snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(sub, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) scan_types_dir(sub);
        else if (ends_with(sub, ".h") || ends_with(sub, ".c")) parse_c_or_h_types(sub);
    }
    closedir(d);
}


static void parse_c_func_locals(FuncFrame *fr, int start_line, const int *neg_offs, int n_neg) {
    if (!fr->file[0] || start_line <= 0) return;
    char abs_c[512];
    make_abs_path(abs_c, sizeof(abs_c), fr->file);
    FILE *fc = fopen(abs_c, "r");
    if (!fc) return;

    char line[512];
    int lno = 0;
    char decl_buf[2048] = "";
    bool in_sig = false, sig_done = false;
    int brace_depth = 0;
    int neg_idx = 0;

    while (fgets(line, sizeof(line), fc)) {
        lno++;
        if (lno < start_line) continue;
        if (lno > start_line + 120) break;

        if (!sig_done) {
            strncat(decl_buf, line, sizeof(decl_buf) - strlen(decl_buf) - 1);
            if (strchr(line, '(')) in_sig = true;
            if (in_sig && strchr(line, '{')) {
                sig_done = true;
                brace_depth = 1;
                bool is_fastcall = (strstr(decl_buf, "__z88dk_fastcall") != NULL);
                char *lp = strchr(decl_buf, '(');
                char *rp = strrchr(decl_buf, ')');
                if (lp && rp && rp > lp) {
                    *rp = 0;
                    char *args = lp + 1;
                    while (*args && isspace((unsigned char)*args)) args++;
                    if (strcmp(args, "void") != 0 && *args != 0) {
                        int cur_off = 4;
                        char *tok = strtok(args, ",");
                        while (tok && fr->nvars < 24) {
                            while (*tok && isspace((unsigned char)*tok)) tok++;
                            char *end = tok + strlen(tok);
                            while (end > tok && isspace((unsigned char)end[-1])) *--end = 0;
                            char *id = end;
                            while (id > tok && (isalnum((unsigned char)id[-1]) || id[-1] == '_')) id--;
                            if (id > tok && *id) {
                                LocalVar *lv = &fr->vars[fr->nvars++];
                                snprintf(lv->name, sizeof(lv->name), "%s", id);
                                snprintf(lv->type_str, sizeof(lv->type_str), "%.*s", (int)(id - tok), tok);
                                lv->size = c_type_size(lv->type_str);
                                lv->ix_off = (is_fastcall && cur_off == 4) ? 0 : cur_off;
                                cur_off += lv->size;
                            }
                            tok = strtok(NULL, ",");
                        }
                    }
                }
            }
            continue;
        }

        for (char *p = line; *p; p++) {
            if (*p == '{') brace_depth++;
            else if (*p == '}') brace_depth--;
        }
        if (brace_depth <= 0) break;

        char *s = line;
        while (*s && isspace((unsigned char)*s)) s++;
        if (strncmp(s, "//", 2) == 0 || strncmp(s, "/*", 2) == 0 || *s == 0) continue;
        // Пропускаем локальные static-переменные (они лежат в глобальной памяти, а не на стеке IX)
        if (strncmp(s, "static", 6) == 0 && isspace((unsigned char)s[6])) continue;

        static const char *kw[] = {
            "uint8_t", "int8_t", "uint16_t", "int16_t",
            "uint32_t", "int32_t", "char", "int", "long", "const "
        };

        bool is_decl = false;
        for (size_t k = 0; k < sizeof(kw) / sizeof(kw[0]); k++) {
            size_t kl = strlen(kw[k]);
            if (strncmp(s, kw[k], kl) == 0 && (isspace((unsigned char)s[kl]) || s[kl] == '*')) {
                is_decl = true;
                break;
            }
        }
        if (!is_decl) continue;

        char *semi = strchr(s, ';');
        if (!semi) continue;
        *semi = 0;

        char *p = s;
        while (*p && !isspace((unsigned char)*p) && *p != '*') p++;
        if (strncmp(s, "const", 5) == 0) {
            while (*p && isspace((unsigned char)*p)) p++;
            while (*p && !isspace((unsigned char)*p) && *p != '*') p++;
        }
        while (*p && (isspace((unsigned char)*p) || *p == '*')) p++;
        if (!*p) continue;

        char base_type[32];
        snprintf(base_type, sizeof(base_type), "%.*s", (int)(p - s), s);
        int sz = c_type_size(base_type);

        char *cur = p;
        while (*cur && fr->nvars < 24) {
            while (*cur && (isspace((unsigned char)*cur) || *cur == '*')) cur++;
            char *id_start = cur;
            while (*cur && (isalnum((unsigned char)*cur) || *cur == '_')) cur++;
            size_t id_len = (size_t)(cur - id_start);

            int paren = 0;
            while (*cur) {
                if (*cur == '(') paren++;
                else if (*cur == ')') paren--;
                else if (*cur == ',' && paren <= 0) { cur++; break; }
                cur++;
            }

            if (id_len > 0) {
                LocalVar *lv = &fr->vars[fr->nvars++];
                snprintf(lv->name, sizeof(lv->name), "%.*s", (int)id_len, id_start);
                snprintf(lv->type_str, sizeof(lv->type_str), "%s", base_type);
                lv->size = sz;
                lv->ix_off = (neg_idx < n_neg) ? neg_offs[neg_idx++] : 0;
            }
        }
    }
    fclose(fc);
}


static const FuncFrame *lookup_phys_frame(uint32_t phys) {
    for (int i = 0; i < nframes; i++) {
        if (phys >= frames[i].start_phys && phys <= frames[i].end_phys) return &frames[i];
    }
    return NULL;
}

static void parse_lis_file(const char *lis_path, uint32_t base, const char *src_dir) {
    FILE *f = fopen(lis_path, "r");
    if (!f) return;

    char cur_sec[64] = "";
    uint32_t sec_base = 0;
    int sec_valid = 0;
    bool has_sym_base = false;
    int is_data = 0;

    uint32_t pending_sym_addr = 0;
    int has_pending_sym = 0;

    char c_file[256] = "";
    int c_line = 0;

    FuncFrame *cur_fr = NULL;
    int cur_fr_start_line = 0;
    int neg_offs[24];
    int n_neg = 0;

    char cur_asm_file[256];
    norm_rel_path(cur_asm_file, sizeof(cur_asm_file), lis_path);
    size_t blen = strlen(build_dir_cfg);
    if (strncmp(cur_asm_file, build_dir_cfg, blen) == 0 && cur_asm_file[blen] == '/') {
        memmove(cur_asm_file, cur_asm_file + blen + 1, strlen(cur_asm_file + blen + 1) + 1);
    }
    if (ends_with(cur_asm_file, ".lis")) cur_asm_file[strlen(cur_asm_file) - 4] = 0;

    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] != ' ' && line[0] != '\t' && line[0] != '\r' && line[0] != '\n') {
            char hdr[512];
            snprintf(hdr, sizeof(hdr), "%s", line);
            char *nl = strpbrk(hdr, "\r\n");
            if (nl) *nl = 0;
            size_t hlen = strlen(hdr);
            if (hlen > 1 && hdr[hlen - 1] == ':') {
                hdr[hlen - 1] = 0;
                norm_rel_path(cur_asm_file, sizeof(cur_asm_file), hdr);
            }
            continue;
        }

        if (strlen(line) < 32) continue;
        int lis_lnum = atoi(line);
        char off_str[8] = {0};
        memcpy(off_str, line + 8, 4);
        char bytes_str[20] = {0};
        memcpy(bytes_str, line + 14, 16);

        const char *src = line + 32;
        while (*src == ' ' || *src == '\t') src++;

        if (strncmp(src, "SECTION", 7) == 0 && isspace((unsigned char)src[7])) {
            if (cur_fr && cur_fr_start_line > 0) {
                parse_c_func_locals(cur_fr, cur_fr_start_line, neg_offs, n_neg);
                cur_fr = NULL;
            }
            const char *p = src + 7;
            while (*p == ' ' || *p == '\t') p++;
            int k = 0;
            while (p[k] && !isspace((unsigned char)p[k]) && p[k] != ';' && k < 63) {
                cur_sec[k] = p[k];
                k++;
            }
            cur_sec[k] = 0;
            sec_base = find_sec_head(cur_sec, &sec_valid);
            has_sym_base = false;
            is_data = is_data_section(cur_sec);
            has_pending_sym = 0;
            continue;
        }

        if (src[0] == ';') {
            const char *p = src + 1;
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "Function ", 9) == 0 && nframes < MAX_FRAMES) {
                if (cur_fr && cur_fr_start_line > 0) {
                    parse_c_func_locals(cur_fr, cur_fr_start_line, neg_offs, n_neg);
                }
                cur_fr = &frames[nframes++];
                memset(cur_fr, 0, sizeof(*cur_fr));
                sscanf(p + 9, "%63s", cur_fr->func_name);
                snprintf(cur_fr->file, sizeof(cur_fr->file), "%s", c_file);
                cur_fr_start_line = c_line;
                n_neg = 0;

                char sym_fn[80];
                uint32_t fn_raw = 0;
                snprintf(sym_fn, sizeof(sym_fn), "_%s", cur_fr->func_name);
                if (find_sym_raw(sym_fn, &fn_raw)) {
                    cur_fr->start_phys = addr_to_phys24(fn_raw, base);
                }
                continue;
            }
            const char *c1 = strchr(p, ':');
            if (c1 && isdigit((unsigned char)c1[1]) && strchr(c1 + 1, ':')) {
                size_t flen = (size_t)(c1 - p);
                if (flen > 0 && flen < sizeof(c_file)) {
                    char raw[256];
                    memcpy(raw, p, flen);
                    raw[flen] = 0;
                    if (src_dir && src_dir[0] && !strchr(raw, '/') && !strchr(raw, '\\')) {
                        char prefixed[512], abs_chk[512];
                        snprintf(prefixed, sizeof(prefixed), "%s/%s", src_dir, raw);
                        make_abs_path(abs_chk, sizeof(abs_chk), prefixed);
                        if (access(abs_chk, F_OK) == 0) {
                            norm_rel_path(c_file, sizeof(c_file), prefixed);
                        } else if (strcmp(src_dir, "build/dos") == 0) {
                            snprintf(prefixed, sizeof(prefixed), "dos/%s", raw);
                            make_abs_path(abs_chk, sizeof(abs_chk), prefixed);
                            if (access(abs_chk, F_OK) == 0) {
                                norm_rel_path(c_file, sizeof(c_file), prefixed);
                            } else {
                                norm_rel_path(c_file, sizeof(c_file), raw);
                            }
                        } else {
                            norm_rel_path(c_file, sizeof(c_file), raw);
                        }
                    } else {
                        norm_rel_path(c_file, sizeof(c_file), raw);
                    }
                    c_line = atoi(c1 + 1);
                }
            }
            continue;
        }

        if (!has_sym_base && (isalpha((unsigned char)src[0]) || src[0] == '_')) {
            const char *colon = strchr(src, ':');
            const char *semi = strchr(src, ';');
            if (colon && (!semi || colon < semi)) {
                size_t llen = (size_t)(colon - src);
                if (llen > 0 && llen < 127) {
                    char lbl[128];
                    memcpy(lbl, src, llen);
                    lbl[llen] = 0;
                    uint32_t raw_addr = 0;
                    if (find_sym_raw(lbl, &raw_addr)) {
                        if (isxdigit((unsigned char)off_str[0])) {
                            uint32_t off = (uint32_t)strtoul(off_str, NULL, 16);
                            sec_base = raw_addr - off;
                            sec_valid = 1;
                            has_sym_base = true;
                            is_data = is_data_section(cur_sec);
                            has_pending_sym = 0;
                        } else {
                            pending_sym_addr = raw_addr;
                            has_pending_sym = 1;
                        }
                    }
                }
            }
        }

        if (cur_fr) {
            const char *ixp = strstr(src, "(ix-");
            if (ixp && isdigit((unsigned char)ixp[4])) {
                int d = -atoi(ixp + 4);
                bool seen = false;
                for (int i = 0; i < n_neg; i++) if (neg_offs[i] == d) seen = true;
                if (!seen && n_neg < 24) neg_offs[n_neg++] = d;
            }
        }

        if (!isxdigit((unsigned char)off_str[0]) || !isxdigit((unsigned char)bytes_str[0]))
            continue;

        uint32_t off = (uint32_t)strtoul(off_str, NULL, 16);
        if (has_pending_sym) {
            sec_base = pending_sym_addr - off;
            sec_valid = 1;
            has_sym_base = true;
            is_data = is_data_section(cur_sec);
            has_pending_sym = 0;
        }

        if (!sec_valid || is_data) continue;

        uint32_t phys = addr_to_phys24(sec_base + off, base);
        if (cur_fr) {
            if (cur_fr->start_phys == 0 || phys < cur_fr->start_phys) cur_fr->start_phys = phys;
            if (phys > cur_fr->end_phys) cur_fr->end_phys = phys + 4;
        }
        if (c_file[0] != 0) {
            if (!ends_with(c_file, ".h")) add_line_map(c_file, c_line, phys);
        } else {
            if (!ends_with(cur_asm_file, ".inc")) add_line_map(cur_asm_file, lis_lnum, phys);
        }
    }
    if (cur_fr && cur_fr_start_line > 0) {
        parse_c_func_locals(cur_fr, cur_fr_start_line, neg_offs, n_neg);
    }
    fclose(f);
}


static void scan_lis_dir(const char *dir, uint32_t base, const char *src_dir) {
  DIR *d = opendir(dir);
  if (!d)
    return;
  struct dirent *de;
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] == '.')
      continue;
    if (strcmp(src_dir, "build") == 0 && strcmp(de->d_name, "dos") == 0)
      continue;
    char sub[512];
    snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
    struct stat st;
    if (stat(sub, &st) != 0)
      continue;
    if (S_ISDIR(st.st_mode))
      scan_lis_dir(sub, base, src_dir);
    else if (ends_with(sub, ".lis"))
      parse_lis_file(sub, base, src_dir);
  }
  closedir(d);
}


static uint32_t lookup_line_phys(const char *file, int req_line, int *actual_line) {
    char rel[256];
    norm_rel_path(rel, sizeof(rel), file);
    size_t rlen = strlen(rel);
    if (rlen == 0) return 0;

    int best_line = 0;
    uint32_t best_phys = 0;
    for (int i = 0; i < nlmap; i++) {
        size_t flen = strlen(lmap[i].file);
        if (flen == 0) continue;

        bool match = (strcmp(lmap[i].file, rel) == 0);
        if (!match && rlen > flen && rel[rlen - flen - 1] == '/' &&
            strcmp(rel + rlen - flen, lmap[i].file) == 0) {
            match = true;
        }
        if (!match) continue;

        if (lmap[i].line == req_line) {
            *actual_line = req_line;
            return lmap[i].phys24;
        }
        if (lmap[i].line > req_line && (best_line == 0 || lmap[i].line < best_line)) {
            best_line = lmap[i].line;
            best_phys = lmap[i].phys24;
        }
    }
    *actual_line = best_line;
    return best_phys;
}


static const LineMap *lookup_phys_line(uint32_t phys) {
  const LineMap *best = NULL;
  uint32_t best_diff = 0xFFFFFFFFu;
  bool best_has_bp = false;

  for (int i = 0; i < nlmap; i++) {
    if (lmap[i].phys24 <= phys && (phys - lmap[i].phys24) < 64) {
      uint32_t diff = phys - lmap[i].phys24;
      bool has_bp = false;
      for (int b = 0; b < n_active_bps; b++) {
        if (strcmp(active_bps[b].file, lmap[i].file) == 0) {
          has_bp = true;
          break;
        }
      }
      if (!best || (has_bp && !best_has_bp) || (has_bp == best_has_bp && diff < best_diff)) {
        best = &lmap[i];
        best_diff = diff;
        best_has_bp = has_bp;
      }
    }
  }
  return best;
}

// -------------------- GDB RSP клиент --------------------
static int gdb_connect(void) {
  int s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0)
    return -1;
  int one = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  struct sockaddr_in sa = {0};
  sa.sin_family = AF_INET;
  sa.sin_port = htons((uint16_t)gdb_port);
  inet_pton(AF_INET, gdb_host, &sa.sin_addr);
  if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
    close(s);
    return -1;
  }
  gdb_sock = s;
  return 0;
}
static void gdb_send_raw(const char *payload) {
  if (gdb_sock < 0)
    return;
  uint8_t cs = 0;
  for (const char *p = payload; *p; p++)
    cs += (uint8_t)*p;
  char pkt[4096];
  int n = snprintf(pkt, sizeof(pkt), "$%s#%02x", payload, cs);
  send(gdb_sock, pkt, (size_t)n, 0);
}
static int gdb_recv_packet(char *out, size_t cap, int timeout_ms) {
  if (gdb_sock < 0)
    return -1;
  size_t pos = 0;
  bool in_pkt = false;
  int csum_left = 0;
  while (1) {
    if (timeout_ms >= 0) {
      fd_set rfds;
      FD_ZERO(&rfds);
      FD_SET(gdb_sock, &rfds);
      struct timeval tv = {timeout_ms / 1000, (timeout_ms % 1000) * 1000};
      int r = select(gdb_sock + 1, &rfds, NULL, NULL, &tv);
      if (r <= 0)
        return r; // 0 = timeout, -1 = err
    }
    char ch;
    ssize_t n = recv(gdb_sock, &ch, 1, 0);
    if (n <= 0)
      return -1;
    if (!in_pkt) {
      if (ch == '$') {
        in_pkt = true;
        pos = 0;
      }
      continue;
    }
    if (csum_left > 0) {
      if (--csum_left == 0) {
        out[pos] = 0;
        if (!gdb_no_ack)
          send(gdb_sock, "+", 1, 0);
        return (int)pos;
      }
      continue;
    }
    if (ch == '#') {
      csum_left = 2;
    } else if (pos + 1 < cap) {
      out[pos++] = ch;
    }
  }
}
static void gdb_cmd(const char *payload, char *resp, size_t cap) {
  gdb_send_raw(payload);
  if (resp) {
    if (gdb_recv_packet(resp, cap, 2000) <= 0)
      resp[0] = 0;
  } else {
    char tmp[256];
    gdb_recv_packet(tmp, sizeof(tmp), 2000);
  }
}
static void gdb_monitor(const char *mon_cmd) {
  char hex_cmd[512];
  int pos = snprintf(hex_cmd, sizeof(hex_cmd), "qRcmd,");
  for (const char *p = mon_cmd; *p && pos + 3 < (int)sizeof(hex_cmd); p++) {
    pos += snprintf(hex_cmd + pos, 3, "%02x", (uint8_t)*p);
  }
  gdb_cmd(hex_cmd, NULL, 0);
}

static int hexval(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return 0;
}
static void gdb_refresh_state(void) {
    char resp[256];
    gdb_cmd("g", resp, sizeof(resp));
    for (int i = 0; i < 12 && (i * 4 + 3) < (int)strlen(resp); i++) {
        uint8_t lo = (uint8_t)((hexval(resp[i * 4]) << 4) | hexval(resp[i * 4 + 1]));
        uint8_t hi = (uint8_t)((hexval(resp[i * 4 + 2]) << 4) | hexval(resp[i * 4 + 3]));
        z80_regs[i] = (uint16_t)(lo | (hi << 8));
    }
    for (int i = 0; i < 7 && ((12 + i) * 4 + 3) < (int)strlen(resp); i++) {
        int off = (12 + i) * 4;
        uint8_t lo = (uint8_t)((hexval(resp[off]) << 4) | hexval(resp[off + 1]));
        uint8_t hi = (uint8_t)((hexval(resp[off + 2]) << 4) | hexval(resp[off + 3]));
        mmu_regs[i] = (uint16_t)(lo | (hi << 8));
    }

    uint16_t pc = z80_regs[11];
    int win = (pc >> 14) & 3;
    bool is_sup = (mmu_regs[0] & 0x01) != 0;
    uint8_t slots = is_sup ? (uint8_t)(mmu_regs[1] & 0xFF) : (uint8_t)(mmu_regs[1] >> 8);
    uint8_t slot = (slots >> (win * 2)) & 3;

    uint8_t banks[8] = {
        (uint8_t)(mmu_regs[2] & 0xFF), (uint8_t)(mmu_regs[2] >> 8),
        (uint8_t)(mmu_regs[3] & 0xFF), (uint8_t)(mmu_regs[3] >> 8),
        (uint8_t)(mmu_regs[4] & 0xFF), (uint8_t)(mmu_regs[4] >> 8),
        (uint8_t)(mmu_regs[5] & 0xFF), (uint8_t)(mmu_regs[5] >> 8)
    };
    uint8_t bank = banks[(is_sup ? 0 : 4) + win];
    cur_phys_pc = ((uint32_t)slot << 22) | ((uint32_t)bank << 14) | (pc & 0x3FFF);
}

static uint8_t gdb_read_phys_byte(uint32_t phys) {
    char cmd[64], resp[32];
    snprintf(cmd, sizeof(cmd), "m%x,1", phys + 0x10000u);
    gdb_cmd(cmd, resp, sizeof(resp));
    if (strlen(resp) >= 2) {
        return (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
    }
    return 0xFF;
}

static uint32_t find_next_c_line_phys(const char *file, int cur_line) {
    uint32_t best_phys = 0;
    int best_line = 0;
    for (int i = 0; i < nlmap; i++) {
        if (strcmp(lmap[i].file, file) != 0) continue;
        if (lmap[i].line > cur_line && (best_line == 0 || lmap[i].line < best_line)) {
            best_line = lmap[i].line;
            best_phys = lmap[i].phys24;
        }
    }
    // Если следующая строка слишком далеко (другая функция), не ставим точку в никуда
    if (best_line > cur_line + 15) return 0;
    return best_phys;
}

// -------------------- DAP JSON протокол (stdin/stdout) --------------------

static void dap_send_json(const char *json) {
    char hdr[128];
    int len = (int)strlen(json);
    int hlen = snprintf(hdr, sizeof(hdr), "Content-Length: %d\r\n\r\n", len);
    fwrite(hdr, 1, (size_t)hlen, stdout);
    fwrite(json, 1, (size_t)len, stdout);
    fflush(stdout);
}

static void dap_send_response(int req_seq, const char *cmd, bool success, const char *body_json) {
    char buf[65536];
    if (body_json && body_json[0]) {
        snprintf(buf, sizeof(buf),
                 "{\"seq\":%d,\"type\":\"response\",\"request_seq\":%d,\"success\":%s,\"command\":\"%s\",\"body\":%s}",
                 dap_seq++, req_seq, success ? "true" : "false", cmd, body_json);
    } else {
        snprintf(buf, sizeof(buf),
                 "{\"seq\":%d,\"type\":\"response\",\"request_seq\":%d,\"success\":%s,\"command\":\"%s\"}",
                 dap_seq++, req_seq, success ? "true" : "false", cmd);
    }
    dap_send_json(buf);
}

static void dap_send_event(const char *event, const char *body_json) {
    char buf[4096];
    if (body_json && body_json[0]) {
        snprintf(buf, sizeof(buf), "{\"seq\":%d,\"type\":\"event\",\"event\":\"%s\",\"body\":%s}",
                 dap_seq++, event, body_json);
    } else {
        snprintf(buf, sizeof(buf), "{\"seq\":%d,\"type\":\"event\",\"event\":\"%s\"}", dap_seq++, event);
    }
    dap_send_json(buf);
}

static bool json_get_int(const char *json, const char *key, int *out) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    *out = atoi(p + 1);
    return true;
}

static bool json_get_str(const char *json, const char *key, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    while (*p && *p != '"') p++;
    if (*p != '"') return false;
    p++;
    size_t k = 0;
    while (*p && *p != '"' && k + 1 < cap) {
        if (*p == '\\' && p[1]) { p++; }
        out[k++] = *p++;
    }
    out[k] = 0;
    return true;
}

static void init_all_types(void) {
    char abs_inc1[512], abs_inc2[512], abs_src[512], abs_main_c[512];
    make_abs_path(abs_inc1, sizeof(abs_inc1), "include");
    make_abs_path(abs_inc2, sizeof(abs_inc2), "build/inc");
    make_abs_path(abs_src, sizeof(abs_src), "src");
    make_abs_path(abs_main_c, sizeof(abs_main_c), "main.c");

    scan_types_dir(abs_inc1);
    scan_types_dir(abs_inc2);
    scan_types_dir(abs_src);
    parse_c_or_h_types(abs_main_c);
}


static void format_struct_summary(int sidx, uint32_t base_addr, bool is_phys, char *out, size_t cap) {
    if (sidx < 0 || sidx >= nstructs) { out[0] = 0; return; }
    StructDef *sd = &structs[sidx];
    size_t pos = (size_t)snprintf(out, cap, "{ ");
    for (int f = 0; f < sd->nfields && pos + 64 < cap; f++) {
        StructField *fld = &sd->fields[f];
        uint32_t faddr = base_addr + (uint32_t)fld->offset;
        uint8_t raw[4] = {0};
        if (is_phys) {
            for (int b = 0; b < 4; b++) raw[b] = gdb_read_phys_byte(faddr + (uint32_t)b);
        } else {
            char mcmd[64], resp[32];
            snprintf(mcmd, sizeof(mcmd), "m%x,4", (unsigned int)(faddr & 0xFFFF));
            gdb_cmd(mcmd, resp, sizeof(resp));
            for (int b = 0; b < 4 && (b * 2 + 1) < (int)strlen(resp); b++) {
                raw[b] = (uint8_t)((hexval(resp[b * 2]) << 4) | hexval(resp[b * 2 + 1]));
            }
        }
        uint32_t val = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) | ((uint32_t)raw[2] << 16) | ((uint32_t)raw[3] << 24);
        if (fld->size == 1) val &= 0xFFu;
        else if (fld->size == 2) val &= 0xFFFFu;

        if (fld->struct_idx >= 0 && !fld->is_ptr && fld->array_len == 0) {
            char sub[256];
            format_struct_summary(fld->struct_idx, faddr, is_phys, sub, sizeof(sub));
            pos += (size_t)snprintf(out + pos, cap - pos, "%s%s=%s", f == 0 ? "" : ", ", fld->name, sub);
        } else {
            pos += (size_t)snprintf(out + pos, cap - pos, "%s%s=0x%X", f == 0 ? "" : ", ", fld->name, val);
        }
    }
    snprintf(out + pos, cap - pos, " }");
}

static void render_expand_node(int vref, char *body, size_t cap) {
    size_t pos = (size_t)snprintf(body, cap, "{\"variables\":[");
    bool first = true;
    ExpandNode *en = &expand_nodes[vref - 1000];

    if (en->array_len > 0) {
        int lim = en->array_len > 64 ? 64 : en->array_len;
        for (int idx = 0; idx < lim; idx++) {
            uint32_t eaddr = en->base_addr + (uint32_t)(idx * en->elem_size);
            if (en->struct_idx >= 0) {
                int cref = alloc_expand_node(eaddr, en->is_phys, en->struct_idx, en->elem_size, 0);
                char summary[512];
                format_struct_summary(en->struct_idx, eaddr, en->is_phys, summary, sizeof(summary));
                pos += (size_t)snprintf(body + pos, cap - pos,
                                        "%s{\"name\":\"[%d]\",\"value\":\"%s @%06X\",\"variablesReference\":%d}",
                                        first ? "" : ",", idx, summary, eaddr, cref);
            } else {
                uint8_t b0 = en->is_phys ? gdb_read_phys_byte(eaddr) : 0;
                uint8_t b1 = en->is_phys ? gdb_read_phys_byte(eaddr + 1) : 0;
                if (!en->is_phys) {
                    char mcmd[64], resp[32];
                    snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)(eaddr & 0xFFFF));
                    gdb_cmd(mcmd, resp, sizeof(resp));
                    if (strlen(resp) >= 4) {
                        b0 = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
                        b1 = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
                    }
                }
                uint16_t w = (uint16_t)(b0 | (b1 << 8));
                pos += (size_t)snprintf(body + pos, cap - pos,
                                        "%s{\"name\":\"[%d]\",\"value\":\"0x%02X (word: 0x%04X / %u)\",\"variablesReference\":0}",
                                        first ? "" : ",", idx, b0, w, w);
            }
            first = false;
            if (pos + 256 >= cap) break;
        }
    } else if (en->struct_idx >= 0) {
        StructDef *sd = &structs[en->struct_idx];
        for (int f = 0; f < sd->nfields; f++) {
            StructField *fld = &sd->fields[f];
            uint32_t faddr = en->base_addr + (uint32_t)fld->offset;
            uint8_t raw[4] = {0};
            if (en->is_phys) {
                for (int b = 0; b < 4; b++) raw[b] = gdb_read_phys_byte(faddr + (uint32_t)b);
            } else {
                char mcmd[64], resp[32];
                snprintf(mcmd, sizeof(mcmd), "m%x,4", (unsigned int)(faddr & 0xFFFF));
                gdb_cmd(mcmd, resp, sizeof(resp));
                for (int b = 0; b < 4 && (b * 2 + 1) < (int)strlen(resp); b++) {
                    raw[b] = (uint8_t)((hexval(resp[b * 2]) << 4) | hexval(resp[b * 2 + 1]));
                }
            }
            uint32_t val = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) | ((uint32_t)raw[2] << 16) | ((uint32_t)raw[3] << 24);
            if (fld->size == 1) val &= 0xFFu;
            else if (fld->size == 2) val &= 0xFFFFu;

            int cref = 0;
            char val_str[640];
            if (fld->array_len > 0) {
                cref = alloc_expand_node(faddr, en->is_phys, fld->struct_idx, fld->size, fld->array_len);
                snprintf(val_str, sizeof(val_str), "0x%X (%u) [+%d]", val, val, fld->offset);
            } else if (fld->struct_idx >= 0) {
                uint32_t target = fld->is_ptr ? (val & 0xFFFFu) : faddr;
                bool tphys = fld->is_ptr ? false : en->is_phys;
                if (!fld->is_ptr || target != 0) {
                    cref = alloc_expand_node(target, tphys, fld->struct_idx, fld->size, 0);
                    char summary[512];
                    format_struct_summary(fld->struct_idx, target, tphys, summary, sizeof(summary));
                    snprintf(val_str, sizeof(val_str), "%s [+%d]", summary, fld->offset);
                } else {
                    snprintf(val_str, sizeof(val_str), "NULL [+%d]", fld->offset);
                }
            } else {
                snprintf(val_str, sizeof(val_str), "0x%X (%u) [+%d]", val, val, fld->offset);
            }

            pos += (size_t)snprintf(body + pos, cap - pos,
                                    "%s{\"name\":\"%s (%s)\",\"value\":\"%s\",\"variablesReference\":%d}",
                                    first ? "" : ",", fld->name, fld->type_str, val_str, cref);
            first = false;
            if (pos + 256 >= cap) break;
        }
    }
    snprintf(body + pos, cap - pos, "]}");
}


static int get_var_expand_ref(const char *disp_name, const char *type_str, uint32_t addr, bool is_phys, uint32_t val) {
    if (type_str && type_str[0]) {
        int sidx = find_struct_idx(type_str);
        if (sidx >= 0) {
            bool is_ptr = (strchr(type_str, '*') != NULL);
            uint32_t target = is_ptr ? (val & 0xFFFFu) : addr;
            bool tphys = is_ptr ? false : is_phys;
            if (!is_ptr || target != 0) {
                return alloc_expand_node(target, tphys, sidx, structs[sidx].total_size, 0);
            }
        }
    }
    if (disp_name && disp_name[0]) {
        for (int vt = 0; vt < nvartypes; vt++) {
            size_t vlen = strlen(vartypes[vt].name);
            if (strcmp(disp_name, vartypes[vt].name) == 0 ||
                (strncmp(disp_name, vartypes[vt].name, vlen) == 0 && disp_name[vlen] == '_')) {
                if (vartypes[vt].array_len > 0) {
                    int esz = (vartypes[vt].struct_idx >= 0) ? structs[vartypes[vt].struct_idx].total_size : 1;
                    if (esz <= 0) esz = 1;
                    return alloc_expand_node(addr, is_phys, vartypes[vt].struct_idx, esz, vartypes[vt].array_len);
                }
                if (vartypes[vt].struct_idx >= 0) {
                    return alloc_expand_node(addr, is_phys, vartypes[vt].struct_idx, structs[vartypes[vt].struct_idx].total_size, 0);
                }
            }
        }
    }
    return 0;
}


static void handle_dap_request(const char *msg) {
    int req_seq = 0;
    char cmd[64] = "";
    json_get_int(msg, "seq", &req_seq);
    json_get_str(msg, "command", cmd, sizeof(cmd));

    if (strcmp(cmd, "initialize") == 0) {
        dap_send_response(req_seq, cmd, true,
                          "{\"supportsConfigurationDoneRequest\":true,"
                          "\"supportsEvaluateForHovers\":true,"
                          "\"supportsReadMemoryRequest\":true,"
                          "\"supportsStepOutRequest\":true}");
        dap_send_event("initialized", NULL);
        return;
    }

    if (strcmp(cmd, "readMemory") == 0) {
        char mref_str[64] = "";
        int offset = 0, count = 0;
        json_get_str(msg, "memoryReference", mref_str, sizeof(mref_str));
        json_get_int(msg, "offset", &offset);
        json_get_int(msg, "count", &count);
        if (count <= 0) count = 16;
        if (count > 2048) count = 2048;

        uint32_t base = (uint32_t)strtoul(mref_str, NULL, 0) + (uint32_t)offset;
        uint8_t raw[2048];
        for (int i = 0; i < count; i += 256) {
            int chunk = (count - i > 256) ? 256 : (count - i);
            char mcmd[64], resp[1024];
            snprintf(mcmd, sizeof(mcmd), "m%x,%x", (unsigned int)(base + (uint32_t)i), (unsigned int)chunk);
            gdb_cmd(mcmd, resp, sizeof(resp));
            for (int b = 0; b < chunk; b++) {
                if ((b * 2 + 1) < (int)strlen(resp)) {
                    raw[i + b] = (uint8_t)((hexval(resp[b * 2]) << 4) | hexval(resp[b * 2 + 1]));
                } else {
                    raw[i + b] = 0xFF;
                }
            }
        }

        static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        char encoded[4096];
        size_t ep = 0;
        for (int i = 0; i < count && ep + 5 < sizeof(encoded); i += 3) {
            uint32_t v = (uint32_t)raw[i] << 16;
            if (i + 1 < count) v |= (uint32_t)raw[i + 1] << 8;
            if (i + 2 < count) v |= (uint32_t)raw[i + 2];
            encoded[ep++] = b64[(v >> 18) & 0x3F];
            encoded[ep++] = b64[(v >> 12) & 0x3F];
            encoded[ep++] = (i + 1 < count) ? b64[(v >> 6) & 0x3F] : '=';
            encoded[ep++] = (i + 2 < count) ? b64[v & 0x3F] : '=';
        }
        encoded[ep] = 0;

        char body[8192];
        snprintf(body, sizeof(body), "{\"address\":\"0x%X\",\"unreadableBytes\":0,\"data\":\"%s\"}", base, encoded);
        dap_send_response(req_seq, cmd, true, body);
        return;
    }
    
    if (strcmp(cmd, "launch") == 0 || strcmp(cmd, "attach") == 0) {
        json_get_str(msg, "workspaceRoot", workspace_root, sizeof(workspace_root));
        json_get_str(msg, "mapFile", map_path_cfg, sizeof(map_path_cfg));
        json_get_str(msg, "buildDir", build_dir_cfg, sizeof(build_dir_cfg));
        json_get_str(msg, "host", gdb_host, sizeof(gdb_host));
        json_get_int(msg, "port", &gdb_port);

        ndata_secs = 0;
        const char *darr = strstr(msg, "\"dataSections\"");
        if (darr) darr = strchr(darr, '[');
        if (darr) {
            const char *p = darr + 1;
            const char *end_d = strchr(p, ']');
            while (*p && end_d && p < end_d && ndata_secs < 32) {
                while (*p && *p != '"' && p < end_d) p++;
                if (!*p || p >= end_d) break;
                p++;
                int k = 0;
                while (*p && *p != '"' && k < 63) data_secs[ndata_secs][k++] = *p++;
                data_secs[ndata_secs][k] = 0;
                if (k > 0) ndata_secs++;
                if (*p == '"') p++;
            }
        }
        if (ndata_secs == 0) {
            const char *def[] = {"bss_compiler", "data_compiler", "rodata_compiler", "DRV_DATA", "DRV_KSTACK", "IGNORE"};
            for (int i = 0; i < 6; i++) snprintf(data_secs[ndata_secs++], 64, "%s", def[i]);
        }

        char abs_inc1[512], abs_inc2[512], abs_src[512], abs_main_c[512];
        make_abs_path(abs_inc1, sizeof(abs_inc1), "include");
        make_abs_path(abs_inc2, sizeof(abs_inc2), "build/inc");
        make_abs_path(abs_src, sizeof(abs_src), "src");
        make_abs_path(abs_main_c, sizeof(abs_main_c), "main.c");

        scan_types_dir(abs_inc1);
        scan_types_dir(abs_inc2);
        scan_types_dir(abs_src);
        parse_c_or_h_types(abs_main_c);

        nsec = novl = nsym = nlmap = nframes = 0;

        const char *marr = strstr(msg, "\"modules\"");
        if (marr) marr = strchr(marr, '[');
        if (marr) {
            const char *p = marr + 1;
            const char *end_arr = strchr(p, ']');
            while (*p && end_arr && p < end_arr) {
                const char *obj = strchr(p, '{');
                if (!obj || obj > end_arr) break;
                const char *end_obj = strchr(obj, '}');
                if (!end_obj || end_obj > end_arr) break;

                char obj_buf[1024];
                size_t olen = (size_t)(end_obj - obj + 1);
                if (olen >= sizeof(obj_buf)) olen = sizeof(obj_buf) - 1;
                memcpy(obj_buf, obj, olen);
                obj_buf[olen] = 0;

                char m_rel[256] = "", d_rel[256] = "", b_str[64] = "0";
                json_get_str(obj_buf, "map", m_rel, sizeof(m_rel));
                json_get_str(obj_buf, "dir", d_rel, sizeof(d_rel));
                json_get_str(obj_buf, "base", b_str, sizeof(b_str));
                uint32_t base = (uint32_t)strtoul(b_str, NULL, 0);

                if (m_rel[0]) {
                    char abs_m[512], abs_d[512];
                    make_abs_path(abs_m, sizeof(abs_m), m_rel);
                    make_abs_path(abs_d, sizeof(abs_d), d_rel[0] ? d_rel : ".");
                    parse_map_file(abs_m, base, d_rel);
                    if (ends_with(abs_d, ".lis")) {
                        char parent[256];
                        snprintf(parent, sizeof(parent), "%s", d_rel);
                        char *sl = strrchr(parent, '/');
                        if (sl) *sl = 0; else parent[0] = 0;
                        if (parent[0]) {
                            char abs_parent[512];
                            make_abs_path(abs_parent, sizeof(abs_parent), parent);
                            scan_types_dir(abs_parent);
                        }
                        parse_lis_file(abs_d, base, parent);
                    } else if (d_rel[0]) {
                        scan_types_dir(abs_d);
                        scan_lis_dir(abs_d, base, d_rel);
                    }
                }
                p = end_obj + 1;
            }
        } else {
            char abs_map[512], abs_build[512];
            make_abs_path(abs_map, sizeof(abs_map), map_path_cfg);
            make_abs_path(abs_build, sizeof(abs_build), build_dir_cfg);
            parse_map_file(abs_map, 0xC00000u, "");
            scan_lis_dir(abs_build, 0xC00000u, "");
        }

        for (int attempt = 0; attempt < 50; attempt++) {
            if (gdb_connect() == 0) break;
            usleep(100000);
        }
        if (gdb_sock < 0) {
            dap_send_response(req_seq, cmd, false, "{\"message\":\"Cannot connect to alestelx GDB server\"}");
            return;
        }
        char resp[128];
        gdb_cmd("QStartNoAckMode", resp, sizeof(resp));
        if (strcmp(resp, "OK") == 0) gdb_no_ack = true;
        gdb_refresh_state();

        dap_send_response(req_seq, cmd, true, NULL);
        dap_send_event("stopped", "{\"reason\":\"entry\",\"threadId\":1}");
        return;
    }


    if (strcmp(cmd, "configurationDone") == 0) {
        dap_send_response(req_seq, cmd, true, NULL);
        return;
    }

    if (strcmp(cmd, "setBreakpoints") == 0) {
        char path[512] = "", rel[256] = "";
        json_get_str(msg, "path", path, sizeof(path));
        norm_rel_path(rel, sizeof(rel), path);

        int kept = 0;
        for (int i = 0; i < n_active_bps; i++) {
            if (strcmp(active_bps[i].file, rel) != 0) active_bps[kept++] = active_bps[i];
        }
        n_active_bps = kept;

        gdb_monitor("bc all");
        for (int i = 0; i < n_active_bps; i++) {
            char mcmd[64];
            snprintf(mcmd, sizeof(mcmd), "b p:%06X", active_bps[i].phys);
            gdb_monitor(mcmd);
        }

        char bps_json[8192] = "{\"breakpoints\":[";
        size_t jpos = strlen(bps_json);
        bool first = true;

        const char *larr = strstr(msg, "\"lines\"");
        if (larr) larr = strchr(larr, '[');
        if (larr) {
            const char *p = larr + 1;
            while (*p && *p != ']') {
                while (*p && !isdigit((unsigned char)*p) && *p != ']') p++;
                if (!*p || *p == ']') break;
                int req_line = atoi(p);
                while (isdigit((unsigned char)*p)) p++;

                int act_line = 0;
                uint32_t phys = lookup_line_phys(path, req_line, &act_line);
                if (phys != 0 && n_active_bps < MAX_BPS) {
                    snprintf(active_bps[n_active_bps].file, sizeof(active_bps[0].file), "%s", rel);
                    active_bps[n_active_bps].phys = phys;
                    n_active_bps++;
                    char mcmd[64];
                    snprintf(mcmd, sizeof(mcmd), "b p:%06X", phys);
                    gdb_monitor(mcmd);
                    jpos += (size_t)snprintf(bps_json + jpos, sizeof(bps_json) - jpos,
                                             "%s{\"verified\":true,\"line\":%d}", first ? "" : ",", act_line);
                } else {
                    jpos += (size_t)snprintf(bps_json + jpos, sizeof(bps_json) - jpos,
                                             "%s{\"verified\":false,\"line\":%d}", first ? "" : ",", req_line);
                }
                first = false;
            }
        }
        snprintf(bps_json + jpos, sizeof(bps_json) - jpos, "]}");
        dap_send_response(req_seq, cmd, true, bps_json);
        return;
    }

    if (strcmp(cmd, "threads") == 0) {
        dap_send_response(req_seq, cmd, true, "{\"threads\":[{\"id\":1,\"name\":\"Z80 CPU\"}]}");
        return;
    }

    if (strcmp(cmd, "stackTrace") == 0) {
        gdb_refresh_state();
        const LineMap *lm = lookup_phys_line(cur_phys_pc);

        uint16_t sp = z80_regs[10];
        uint32_t caller_phys = 0;
        for (int off = 0; off < 24; off += 2) {
            uint16_t addr = (uint16_t)(sp + off);
            char mcmd[64], resp[32];
            snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)addr);
            gdb_cmd(mcmd, resp, sizeof(resp));
            if (strlen(resp) < 4) continue;
            uint8_t lo = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
            uint8_t hi = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
            uint16_t ret_pc = (uint16_t)(lo | (hi << 8));
            if (ret_pc < 3) continue;
            uint32_t cands[5] = {
                0xC00000u + ret_pc,
                ((ret_pc >> 14) == 1) ? (0xEC0000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC4000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC8000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xECC000u + (ret_pc & 0x3FFF)) : 0
            };
            for (int c = 0; c < 5; c++) {
                uint32_t p = cands[c];
                if (p == 0 || !lookup_phys_line(p)) continue;
                uint8_t op3 = gdb_read_phys_byte(p - 3);
                uint8_t op1 = gdb_read_phys_byte(p - 1);
                if (get_call_next_offset(op3) == 3 || get_call_next_offset(op1) == 1) {
                    caller_phys = p;
                    break;
                }
            }
            if (caller_phys != 0) break;
        }

        char frame0[1024], frame1[1024], body[2560];
        if (lm) {
            char abs_src[512];
            make_abs_path(abs_src, sizeof(abs_src), lm->file);
            snprintf(frame0, sizeof(frame0),
                     "{\"id\":1,\"name\":\"PC=%04X [p:%06X]\",\"line\":%d,\"column\":1,"
                     "\"source\":{\"name\":\"%s\",\"path\":\"%s\"}}",
                     z80_regs[11], cur_phys_pc, lm->line, lm->file, abs_src);
        } else {
            snprintf(frame0, sizeof(frame0),
                     "{\"id\":1,\"name\":\"PC=%04X [p:%06X]\",\"line\":0,\"column\":0}",
                     z80_regs[11], cur_phys_pc);
        }

        if (caller_phys != 0) {
            const LineMap *clm = lookup_phys_line(caller_phys);
            if (clm) {
                char abs_csrc[512];
                make_abs_path(abs_csrc, sizeof(abs_csrc), clm->file);
                snprintf(frame1, sizeof(frame1),
                         ",{\"id\":2,\"name\":\"CALLER [p:%06X]\",\"line\":%d,\"column\":1,"
                         "\"source\":{\"name\":\"%s\",\"path\":\"%s\"}}",
                         caller_phys, clm->line, clm->file, abs_csrc);
            } else {
                snprintf(frame1, sizeof(frame1),
                         ",{\"id\":2,\"name\":\"CALLER [p:%06X]\",\"line\":0,\"column\":0}", caller_phys);
            }
            snprintf(body, sizeof(body), "{\"stackFrames\":[%s%s],\"totalFrames\":2}", frame0, frame1);
        } else {
            snprintf(body, sizeof(body), "{\"stackFrames\":[%s],\"totalFrames\":1}", frame0);
        }
        dap_send_response(req_seq, cmd, true, body);
        return;
    }

    if (strcmp(cmd, "scopes") == 0) {
        dap_send_response(req_seq, cmd, true,
                          "{\"scopes\":["
                          "{\"name\":\"Z80 Registers\",\"variablesReference\":1,\"expensive\":false},"
                          "{\"name\":\"Locals (IX Frame)\",\"variablesReference\":2,\"expensive\":false},"
                          "{\"name\":\"Module Globals\",\"variablesReference\":3,\"expensive\":false}"
                          "]}");
        return;
    }

    if (strcmp(cmd, "variables") == 0) {
        int vref = 1;
        json_get_int(msg, "variablesReference", &vref);
        gdb_refresh_state();

        char body[32768];
        size_t pos = (size_t)snprintf(body, sizeof(body), "{\"variables\":[");
        bool first = true;

        if (vref >= 1000 && vref < 1000 + MAX_EXPAND) {
            render_expand_node(vref, body, sizeof(body));
            dap_send_response(req_seq, cmd, true, body);
            return;
        }

        if (vref == 1) {
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                    "{\"name\":\"PHYS_PC\",\"value\":\"0x%06X\",\"variablesReference\":0}", cur_phys_pc);
            const char *rnames[12] = {"AF","BC","DE","HL","AF'","BC'","DE'","HL'","IX","IY","SP","PC"};
            for (int i = 0; i < 12; i++) {
                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                        ",{\"name\":\"%s\",\"value\":\"0x%04X\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                                        rnames[i], z80_regs[i], z80_regs[i]);
            }

            uint8_t ctrl = (uint8_t)(mmu_regs[0] & 0xFF);
            uint8_t pg = (uint8_t)(mmu_regs[0] >> 8);
            char cflags[6] = "LHNXS";
            for (int b = 0; b < 5; b++) {
                if (!(ctrl & (0x10 >> b))) cflags[b] = '-';
            }
            const char *pg_tag = "---";
            switch (pg) {
                case 0x00: pg_tag = "PIC"; break;
                case 0x02: pg_tag = "VID"; break;
                case 0x03: pg_tag = "GPU"; break;
                case 0x06: pg_tag = "DMA"; break;
                case 0x07: pg_tag = "MS2"; break;
                case 0x08: pg_tag = "KBD"; break;
                case 0x09: pg_tag = "FDC"; break;
            }
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                    ",{\"name\":\"MMU_MODE\",\"value\":\"ctrl=0x%02X [%s] pg=%02X(%s) gate=%04X\",\"variablesReference\":0}"
                                    ",{\"name\":\"MMU_SUPER\",\"value\":\"slots=0x%02X banks=[%02X %02X %02X %02X]\",\"variablesReference\":0}"
                                    ",{\"name\":\"MMU_USER\",\"value\":\"slots=0x%02X banks=[%02X %02X %02X %02X]\",\"variablesReference\":0}",
                                    ctrl, cflags, pg, pg_tag, mmu_regs[6],
                                    mmu_regs[1] & 0xFF, mmu_regs[2] & 0xFF, mmu_regs[2] >> 8, mmu_regs[3] & 0xFF, mmu_regs[3] >> 8,
                                    mmu_regs[1] >> 8, mmu_regs[4] & 0xFF, mmu_regs[4] >> 8, mmu_regs[5] & 0xFF, mmu_regs[5] >> 8);


        } else if (vref == 2) {
            uint16_t ix = z80_regs[8];
            const FuncFrame *fr = lookup_phys_frame(cur_phys_pc);
            if (fr && fr->nvars > 0) {
                for (int k = 0; k < fr->nvars; k++) {
                    const LocalVar *lv = &fr->vars[k];
                    if (lv->ix_off == 0) {
                        uint8_t reg_a = (uint8_t)(z80_regs[0] >> 8);
                        uint8_t reg_l = (uint8_t)(z80_regs[3] & 0xFF);
                        uint16_t reg_hl = z80_regs[3];
                        if (lv->size == 1) {
                            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                                    "%s{\"name\":\"%s (%s)\",\"value\":\"A=0x%02X (%u) / L=0x%02X (%u) [reg]\",\"variablesReference\":0}",
                                                    first ? "" : ",", lv->name, lv->type_str, reg_a, reg_a, reg_l, reg_l);
                        } else {
                            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                                    "%s{\"name\":\"%s (%s)\",\"value\":\"HL=0x%04X (%u) [reg]\",\"variablesReference\":0}",
                                                    first ? "" : ",", lv->name, lv->type_str, reg_hl, reg_hl);
                        }
                        first = false;
                        if (pos + 256 >= sizeof(body)) break;
                        continue;
                    }
                    uint16_t addr = (uint16_t)(ix + lv->ix_off);
                    char mcmd[64], resp[32];
                    snprintf(mcmd, sizeof(mcmd), "m%x,4", (unsigned int)addr);
                    gdb_cmd(mcmd, resp, sizeof(resp));
                    if (strlen(resp) < 8) continue;
                    uint8_t b0 = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
                    uint8_t b1 = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
                    uint8_t b2 = (uint8_t)((hexval(resp[4]) << 4) | hexval(resp[5]));
                    uint8_t b3 = (uint8_t)((hexval(resp[6]) << 4) | hexval(resp[7]));
                    uint32_t val = (uint32_t)b0 | ((uint32_t)b1 << 8) | ((uint32_t)b2 << 16) | ((uint32_t)b3 << 24);
                    if (lv->size == 1) val &= 0xFFu;
                    else if (lv->size == 2) val &= 0xFFFFu;

                    int cref = get_var_expand_ref(lv->name, lv->type_str, (uint32_t)addr, false, val);
                    char val_str[1024];
                    if (cref >= 1000 && expand_nodes[cref - 1000].struct_idx >= 0 && expand_nodes[cref - 1000].array_len == 0) {
                        char summary[900];
                        format_struct_summary(expand_nodes[cref - 1000].struct_idx, expand_nodes[cref - 1000].base_addr, false, summary, sizeof(summary));
                        snprintf(val_str, sizeof(val_str), "%s [ix%+d]", summary, lv->ix_off);
                    } else {
                        snprintf(val_str, sizeof(val_str), "0x%X (%u) [ix%+d]", val, val, lv->ix_off);
                    }

                    pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                            "%s{\"name\":\"%s (%s)\",\"value\":\"%s\",\"variablesReference\":%d}",
                                            first ? "" : ",", lv->name, lv->type_str, val_str, cref);
                    first = false;
                    if (pos + 256 >= sizeof(body)) break;
                }
            } else {
                int offs[] = {4, 6, 8, 10, -1, -2, -3, -4, -5, -6, -7, -8, -10, -12};
                for (size_t k = 0; k < sizeof(offs) / sizeof(offs[0]); k++) {
                    int d = offs[k];
                    uint16_t addr = (uint16_t)(ix + d);
                    char mcmd[64], resp[32];
                    snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)addr);
                    gdb_cmd(mcmd, resp, sizeof(resp));
                    if (strlen(resp) < 4) continue;
                    uint8_t lo = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
                    uint8_t hi = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
                    uint16_t w = (uint16_t)(lo | (hi << 8));
                    pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                            "%s{\"name\":\"(ix%+d) [%04X]\",\"value\":\"0x%02X (word: 0x%04X / %u)\",\"variablesReference\":0}",
                                            first ? "" : ",", d, addr, lo, w, w);
                    first = false;
                    if (pos + 256 >= sizeof(body)) break;
                }
            }
        } else if (vref == 3) {
            const LineMap *lm = lookup_phys_line(cur_phys_pc);
            const char *cur_file = lm ? lm->file : "";
            int f_ok = 0;
            uint16_t ram_start = (uint16_t)(find_sec_head("data_compiler", &f_ok) & 0xFFFF);
            if (!f_ok) ram_start = 0x6000;
            uint16_t ram_end = (uint16_t)(find_sec_head("BSS_END", &f_ok) & 0xFFFF);
            if (!f_ok) ram_end = 0xC000;

            for (int i = 0; i < nsym; i++) {
                if (syms[i].is_const) continue;
                if (cur_file[0] && strcmp(syms[i].file, cur_file) != 0) continue;
                if (strncmp(syms[i].name, "___str_", 7) == 0 || strncmp(syms[i].name, "l_", 2) == 0) continue;

                uint16_t a16 = (uint16_t)(syms[i].addr_raw & 0xFFFF);
                bool is_ram = (a16 >= ram_start && a16 <= ram_end) || (a16 >= 0xEF80 && a16 < 0xFBD0);
                if (!is_ram) continue;

                const char *raw_name = (syms[i].name[0] == '_') ? syms[i].name + 1 : syms[i].name;
                char disp_name[128];
                char short_var[64];
                snprintf(disp_name, sizeof(disp_name), "%s", raw_name);
                snprintf(short_var, sizeof(short_var), "%s", raw_name);

                char *u1 = strrchr(disp_name, '_');
                if (u1 && isdigit((unsigned char)u1[1])) {
                    char *u2 = u1 - 1;
                    while (u2 > disp_name && *u2 != '_') u2--;
                    if (*u2 == '_' && (u1 - u2) == 6 && isdigit((unsigned char)u2[1]) && strncmp(u2 + 2, "0000", 4) == 0) {
                        *u2 = 0;
                        char *sep = strrchr(disp_name, '_');
                        if (sep) snprintf(short_var, sizeof(short_var), "%s", sep + 1);
                    }
                }

                uint8_t b0 = gdb_read_phys_byte(syms[i].phys24);
                uint8_t b1 = gdb_read_phys_byte(syms[i].phys24 + 1);
                uint16_t w = (uint16_t)(b0 | (b1 << 8));
                int cref = get_var_expand_ref(short_var, NULL, syms[i].phys24, true, w);

                char val_str[1024];
                if (cref >= 1000 && expand_nodes[cref - 1000].struct_idx >= 0 && expand_nodes[cref - 1000].array_len == 0) {
                    char summary[900];
                    format_struct_summary(expand_nodes[cref - 1000].struct_idx, syms[i].phys24, true, summary, sizeof(summary));
                    snprintf(val_str, sizeof(val_str), "%s @p:%06X", summary, syms[i].phys24);
                } else {
                    snprintf(val_str, sizeof(val_str), "0x%02X (word: 0x%04X / %u) @p:%06X", b0, w, w, syms[i].phys24);
                }

                 pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                        "%s{\"name\":\"%s\",\"value\":\"%s\",\"variablesReference\":%d,\"memoryReference\":\"0x%04X\"}",
                                        first ? "" : ",", disp_name, val_str, cref, a16);

                first = false;
                if (pos + 256 >= sizeof(body)) break;
            }
        }

        snprintf(body + pos, sizeof(body) - pos, "]}");
        dap_send_response(req_seq, cmd, true, body);
        return;
    }
    
    if (strcmp(cmd, "continue") == 0) {
        dap_send_response(req_seq, cmd, true, "{\"allThreadsContinued\":true}");
        gdb_send_raw("c");
        target_running = true;
        return;
    }

    if (strcmp(cmd, "next") == 0 || strcmp(cmd, "stepIn") == 0) {
        bool is_over = (strcmp(cmd, "next") == 0);
        dap_send_response(req_seq, cmd, true, NULL);
        gdb_refresh_state();
        uint32_t start_phys = cur_phys_pc;
        const LineMap *lm = lookup_phys_line(cur_phys_pc);

        if (!lm || ends_with(lm->file, ".asm") || ends_with(lm->file, ".inc")) {
            step_start_line = 0;
            uint8_t op = gdb_read_phys_byte(cur_phys_pc);
            uint32_t call_len = is_over ? get_call_next_offset(op) : 0;
            if (call_len > 0) {
                temp_step_bp = cur_phys_pc + call_len;
                sync_all_breakpoints();
                gdb_send_raw("c");
                target_running = true;
            } else {
                for (int g = 0; g < 8; g++) {
                    char resp[128];
                    gdb_cmd("s", resp, sizeof(resp));
                    gdb_refresh_state();
                    if (cur_phys_pc != start_phys) break;
                }
                dap_send_event("stopped", "{\"reason\":\"step\",\"threadId\":1}");
            }
            return;
        }

        char start_file[256];
        snprintf(start_file, sizeof(start_file), "%s", lm->file);
        int start_line = lm->line;

        for (int guard = 0; guard < 1000; guard++) {
            uint8_t op = gdb_read_phys_byte(cur_phys_pc);
            uint32_t call_len = is_over ? get_call_next_offset(op) : 0;
            if (call_len > 0) {
                snprintf(step_start_file, sizeof(step_start_file), "%s", start_file);
                step_start_line = start_line;
                temp_step_bp = cur_phys_pc + call_len;
                sync_all_breakpoints();
                gdb_send_raw("c");
                target_running = true;
                return;
            }
            char resp[128];
            gdb_cmd("s", resp, sizeof(resp));
            gdb_refresh_state();
            const LineMap *cur = lookup_phys_line(cur_phys_pc);
            if (cur && (cur->line != start_line || strcmp(cur->file, start_file) != 0)) {
                break;
            }
        }
        step_start_line = 0;
        dap_send_event("stopped", "{\"reason\":\"step\",\"threadId\":1}");
        return;
    }

    if (strcmp(cmd, "stepOut") == 0) {
        dap_send_response(req_seq, cmd, true, NULL);
        gdb_refresh_state();
        step_start_line = 0;
        uint16_t sp = z80_regs[10];
        uint32_t target_ret_phys = 0;

        bool is_sup = (mmu_regs[0] & 0x01) != 0;
        uint8_t slots = is_sup ? (uint8_t)(mmu_regs[1] & 0xFF) : (uint8_t)(mmu_regs[1] >> 8);
        uint8_t banks[8] = {
            (uint8_t)(mmu_regs[2] & 0xFF), (uint8_t)(mmu_regs[2] >> 8),
            (uint8_t)(mmu_regs[3] & 0xFF), (uint8_t)(mmu_regs[3] >> 8),
            (uint8_t)(mmu_regs[4] & 0xFF), (uint8_t)(mmu_regs[4] >> 8),
            (uint8_t)(mmu_regs[5] & 0xFF), (uint8_t)(mmu_regs[5] >> 8)
        };

        for (int off = 0; off < 32; off += 2) {
            uint16_t addr = (uint16_t)(sp + off);
            char mcmd[64], resp[32];
            snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)addr);
            gdb_cmd(mcmd, resp, sizeof(resp));
            if (strlen(resp) < 4) continue;

            uint8_t lo = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
            uint8_t hi = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
            uint16_t ret_pc = (uint16_t)(lo | (hi << 8));
            if (ret_pc < 3) continue;

            int win = (ret_pc >> 14) & 3;
            uint8_t slot = (slots >> (win * 2)) & 3;
            uint8_t bank = banks[(is_sup ? 0 : 4) + win];
            uint32_t mapped_phys = ((uint32_t)slot << 22) | ((uint32_t)bank << 14) | (ret_pc & 0x3FFF);

            uint32_t cands[6] = {
                mapped_phys,
                0xC00000u + ret_pc,
                ((ret_pc >> 14) == 1) ? (0xEC0000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC4000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC8000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xECC000u + (ret_pc & 0x3FFF)) : 0
            };

            for (int c = 0; c < 6; c++) {
                uint32_t p = cands[c];
                if (p == 0 || !lookup_phys_line(p)) continue;
                uint8_t op3 = gdb_read_phys_byte(p - 3);
                uint8_t op1 = gdb_read_phys_byte(p - 1);
                if (get_call_next_offset(op3) == 3 || get_call_next_offset(op1) == 1) {
                    target_ret_phys = p;
                    break;
                }
            }
            if (target_ret_phys != 0) break;
        }

        if (target_ret_phys != 0) {
            temp_step_bp = target_ret_phys;
            sync_all_breakpoints();
            gdb_send_raw("c");
            target_running = true;
        } else {
            dap_send_event("stopped", "{\"reason\":\"step\",\"threadId\":1}");
        }
        return;
    }

    if (strcmp(cmd, "pause") == 0) {
        dap_send_response(req_seq, cmd, true, NULL);
        if (gdb_sock >= 0) send(gdb_sock, "\x03", 1, 0);
        return;
    }

    if (strcmp(cmd, "evaluate") == 0) {
        char expr[128] = "";
        json_get_str(msg, "expression", expr, sizeof(expr));

        if (strncmp(expr, "m ", 2) == 0 || strncmp(expr, "pm ", 3) == 0) {
            bool is_phys = (expr[0] == 'p');
            char *p = expr + (is_phys ? 3 : 2);
            uint32_t addr = (uint32_t)strtoul(p, &p, 16);
            int len = (*p) ? (int)strtol(p, NULL, 0) : 16;
            if (len <= 0) len = 16;
            if (len > 64) len = 64;

            char mcmd[64], resp[256];
            snprintf(mcmd, sizeof(mcmd), "m%x,%x", (unsigned int)(is_phys ? addr + 0x10000u : (addr & 0xFFFFu)), (unsigned int)len);
            gdb_cmd(mcmd, resp, sizeof(resp));

            char out[512];
            size_t op = (size_t)snprintf(out, sizeof(out), "%s%06X: ", is_phys ? "p:" : "z80:", is_phys ? addr : (addr & 0xFFFFu));
            for (int i = 0; i < len && (i * 2 + 1) < (int)strlen(resp) && op + 4 < sizeof(out); i++) {
                op += (size_t)snprintf(out + op, sizeof(out) - op, "%c%c ", resp[i * 2], resp[i * 2 + 1]);
            }
            char body[768];
            snprintf(body, sizeof(body), "{\"result\":\"%s\",\"variablesReference\":0}", out);
            dap_send_response(req_seq, cmd, true, body);
            return;
        }

        for (int i = 0; i < nsym; i++) {
            if (strcmp(syms[i].name, expr) == 0 || (syms[i].name[0] == '_' && strcmp(syms[i].name + 1, expr) == 0)) {
                char body[512];
                if (syms[i].is_const) {
                    snprintf(body, sizeof(body), "{\"result\":\"0x%X (%u)\",\"variablesReference\":0}",
                             syms[i].addr_raw, syms[i].addr_raw);
                } else {
                    uint8_t b0 = gdb_read_phys_byte(syms[i].phys24);
                    uint8_t b1 = gdb_read_phys_byte(syms[i].phys24 + 1);
                    snprintf(body, sizeof(body),
                             "{\"result\":\"p:%06X (raw:%06X) -> byte=0x%02X word=0x%04X\",\"variablesReference\":0}",
                             syms[i].phys24, syms[i].addr_raw, b0, (uint16_t)(b0 | (b1 << 8)));
                }
                dap_send_response(req_seq, cmd, true, body);
                return;
            }
        }
        dap_send_response(req_seq, cmd, false, "{\"message\":\"Symbol not found\"}");
        return;
    }

    if (strcmp(cmd, "disconnect") == 0) {
        if (gdb_sock >= 0) { gdb_send_raw("D"); close(gdb_sock); gdb_sock = -1; }
        dap_send_response(req_seq, cmd, true, NULL);
        exit(0);
    }

    dap_send_response(req_seq, cmd, true, NULL);
}

int main(void) {
    setvbuf(stdin, NULL, _IONBF, 0);
    char line[512];
    while (1) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        int maxfd = STDIN_FILENO;
        if (gdb_sock >= 0 && target_running) {
            FD_SET(gdb_sock, &rfds);
            if (gdb_sock > maxfd) maxfd = gdb_sock;
        }

        if (select(maxfd + 1, &rfds, NULL, NULL, NULL) <= 0) continue;

        if (gdb_sock >= 0 && target_running && FD_ISSET(gdb_sock, &rfds)) {
            char resp[256];
            if (gdb_recv_packet(resp, sizeof(resp), 200) > 0 && resp[0] == 'T') {
                target_running = false;
                bool was_temp = (temp_step_bp != 0);
                if (was_temp) {
                    temp_step_bp = 0;
                    sync_all_breakpoints();
                }
                gdb_refresh_state();
                if (was_temp && step_start_line > 0) {
                    for (int guard = 0; guard < 64; guard++) {
                        const LineMap *cur = lookup_phys_line(cur_phys_pc);
                        if (!cur || cur->line != step_start_line || strcmp(cur->file, step_start_file) != 0) {
                            break;
                        }
                        uint8_t op = gdb_read_phys_byte(cur_phys_pc);
                        uint32_t call_len = get_call_next_offset(op);
                        if (call_len > 0) {
                            temp_step_bp = cur_phys_pc + call_len;
                            sync_all_breakpoints();
                            gdb_send_raw("c");
                            target_running = true;
                            goto next_iter;
                        }
                        char sresp[128];
                        gdb_cmd("s", sresp, sizeof(sresp));
                        gdb_refresh_state();
                    }
                    step_start_line = 0;
                }
                dap_send_event("stopped", was_temp
                    ? "{\"reason\":\"step\",\"threadId\":1}"
                    : "{\"reason\":\"breakpoint\",\"threadId\":1}");
            next_iter:;
            }
        }

        if (FD_ISSET(STDIN_FILENO, &rfds)) {
            int content_len = 0;
            while (fgets(line, sizeof(line), stdin)) {
                if (strcmp(line, "\r\n") == 0 || strcmp(line, "\n") == 0) break;
                if (strncasecmp(line, "Content-Length:", 15) == 0) content_len = atoi(line + 15);
            }
            if (content_len <= 0) break;
            char *body = (char *)malloc((size_t)content_len + 1);
            if (!body) break;
            size_t got = fread(body, 1, (size_t)content_len, stdin);
            body[got] = 0;
            handle_dap_request(body);
            free(body);
        }
    }
    return 0;
}
