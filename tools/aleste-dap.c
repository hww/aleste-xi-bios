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

static ActiveBp active_bps[MAX_BPS];
static int n_active_bps = 0;

static char workspace_root[512] = ".";
static char map_path_cfg[512] = "build/aleste.map";
static char build_dir_cfg[512] = "build";
static char gdb_host[128] = "127.0.0.1";
static int gdb_port = 2345;

static int gdb_sock = -1;
static bool gdb_no_ack = false;
static bool target_running = false;
static int dap_seq = 1;
static uint32_t temp_step_bp = 0;

// Кэш последних регистров Z80: AF BC DE HL AF' BC' DE' HL' IX IY SP PC
static uint16_t z80_regs[12];
static uint32_t cur_phys_pc = 0xC00000;

static void gdb_monitor(const char *mon_cmd);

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
static uint32_t addr_to_phys24(uint32_t addr24) {
    uint16_t a16 = (uint16_t)(addr24 & 0xFFFF);
    uint8_t hi = (uint8_t)((addr24 >> 16) & 0xFF);

    if (hi >= 0xB0 && hi <= 0xB3) {
        int id = get_ovl_id_by_hi(hi);
        if (id >= 0) {
            return 0xEC0000u + ((uint32_t)id << 14) + (a16 & 0x3FFF);
        }
    }
    if (hi == 0x00) {
        return 0xC00000u + a16;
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
  for (int i = 0; i < nsym; i++) {
    if (!syms[i].is_const && strcmp(syms[i].name, name) == 0) {
      *out = syms[i].addr_raw;
      return 1;
    }
  }
  return 0;
}

static void parse_map_file(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f)
    return;
  nsec = novl = nsym = 0;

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
      norm_rel_path(s->file, sizeof(s->file), fields[5]);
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
    for (int i = 0; i < novl; i++) {
      if (strcmp(sym, ovls[i].id_sym) == 0)
        ovls[i].id = (int)strtol(val + 1, NULL, 16);
    }
  }
  fclose(f);

  for (int i = 0; i < nsym; i++) {
    if (!syms[i].is_const)
      syms[i].phys24 = addr_to_phys24(syms[i].addr_raw);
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

static void parse_lis_file(const char *lis_path) {
    FILE *f = fopen(lis_path, "r");
    if (!f) return;

    char cur_sec[64] = "";
    uint32_t sec_base = 0;
    int sec_valid = 0;
    int is_data = 0;

    uint32_t pending_sym_addr = 0;
    int has_pending_sym = 0;

    char c_file[256] = "";
    int c_line = 0;

    char cur_asm_file[256];
    norm_rel_path(cur_asm_file, sizeof(cur_asm_file), lis_path);
    size_t blen = strlen(build_dir_cfg);
    if (strncmp(cur_asm_file, build_dir_cfg, blen) == 0 && cur_asm_file[blen] == '/') {
        memmove(cur_asm_file, cur_asm_file + blen + 1, strlen(cur_asm_file + blen + 1) + 1);
    }
    if (ends_with(cur_asm_file, ".lis")) cur_asm_file[strlen(cur_asm_file) - 4] = 0;

    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        // Заголовок смены файла в .asm.lis (начинается с 0-й колонки и заканчивается ':' без кода)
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
            const char *p = src + 7;
            while (*p == ' ' || *p == '\t') p++;
            int k = 0;
            while (p[k] && !isspace((unsigned char)p[k]) && p[k] != ';' && k < 63) {
                cur_sec[k] = p[k];
                k++;
            }
            cur_sec[k] = 0;
            sec_base = find_sec_head(cur_sec, &sec_valid);
            is_data = (strcmp(cur_sec, "bss_compiler") == 0 || strcmp(cur_sec, "DRV_DATA") == 0 ||
                       strcmp(cur_sec, "DRV_KSTACK") == 0 || strcmp(cur_sec, "IGNORE") == 0);
            has_pending_sym = 0;
            continue;
        }

        if (src[0] == ';') {
            const char *p = src + 1;
            while (*p == ' ' || *p == '\t') p++;
            const char *c1 = strchr(p, ':');
            if (c1 && isdigit((unsigned char)c1[1]) && strchr(c1 + 1, ':')) {
                size_t flen = (size_t)(c1 - p);
                if (flen > 0 && flen < sizeof(c_file)) {
                    char raw[256];
                    memcpy(raw, p, flen);
                    raw[flen] = 0;
                    norm_rel_path(c_file, sizeof(c_file), raw);
                    c_line = atoi(c1 + 1);
                }
            }
            continue;
        }

        if (isalpha((unsigned char)src[0]) || src[0] == '_') {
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
                            is_data = 0;
                            has_pending_sym = 0;
                        } else {
                            pending_sym_addr = raw_addr;
                            has_pending_sym = 1;
                        }
                    }
                }
            }
        }

        if (!isxdigit((unsigned char)off_str[0]) || !isxdigit((unsigned char)bytes_str[0]))
            continue;

        uint32_t off = (uint32_t)strtoul(off_str, NULL, 16);
        if (has_pending_sym) {
            sec_base = pending_sym_addr - off;
            sec_valid = 1;
            is_data = 0;
            has_pending_sym = 0;
        }

        if (!sec_valid || is_data) continue;

        uint32_t phys = addr_to_phys24(sec_base + off);
        if (c_file[0] != 0) {
            if (!ends_with(c_file, ".h")) add_line_map(c_file, c_line, phys);
        } else {
            if (!ends_with(cur_asm_file, ".inc")) add_line_map(cur_asm_file, lis_lnum, phys);
        }
    }
    fclose(f);
}


static void scan_lis_dir(const char *dir) {
  DIR *d = opendir(dir);
  if (!d)
    return;
  struct dirent *de;
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] == '.')
      continue;
    char sub[512];
    snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
    struct stat st;
    if (stat(sub, &st) != 0)
      continue;
    if (S_ISDIR(st.st_mode))
      scan_lis_dir(sub);
    else if (ends_with(sub, ".lis"))
      parse_lis_file(sub);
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
  for (int i = 0; i < nlmap; i++) {
    if (lmap[i].phys24 <= phys && (phys - lmap[i].phys24) < best_diff) {
      best_diff = phys - lmap[i].phys24;
      best = &lmap[i];
    }
  }
  return (best && best_diff < 64) ? best : NULL;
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
    uint16_t pc = z80_regs[11];

    for (int i = 0; i < n_active_bps; i++) {
        if ((active_bps[i].phys & 0x3FFF) == (pc & 0x3FFF)) {
            cur_phys_pc = active_bps[i].phys;
            return;
        }
    }

    uint32_t res_phys = 0xC00000u + pc;
    if (lookup_phys_line(res_phys)) {
        cur_phys_pc = res_phys;
        return;
    }

    if ((pc >> 14) == 1) {
        for (int ov = 0; ov < 4; ov++) {
            uint32_t ov_phys = 0xEC0000u + ((uint32_t)ov << 14) + (pc & 0x3FFF);
            if (lookup_phys_line(ov_phys)) {
                cur_phys_pc = ov_phys;
                return;
            }
        }
    }

    cur_phys_pc = res_phys;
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
    char buf[16384];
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


    if (strcmp(cmd, "launch") == 0 || strcmp(cmd, "attach") == 0) {
        json_get_str(msg, "workspaceRoot", workspace_root, sizeof(workspace_root));
        json_get_str(msg, "mapFile", map_path_cfg, sizeof(map_path_cfg));
        json_get_str(msg, "buildDir", build_dir_cfg, sizeof(build_dir_cfg));
        json_get_str(msg, "host", gdb_host, sizeof(gdb_host));
        json_get_int(msg, "port", &gdb_port);

        char abs_map[512], abs_build[512];
        make_abs_path(abs_map, sizeof(abs_map), map_path_cfg);
        make_abs_path(abs_build, sizeof(abs_build), build_dir_cfg);

        parse_map_file(abs_map);
        scan_lis_dir(abs_build);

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

        // Ищем адрес возврата в стеке для второго кадра Call Stack (это заодно разблокирует Step Out в VS Code)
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
                          "{\"scopes\":[{\"name\":\"Z80 Registers\",\"variablesReference\":1,\"expensive\":false}]}");
        return;
    }

    if (strcmp(cmd, "variables") == 0) {
        gdb_refresh_state();
        const char *rnames[12] = {"AF","BC","DE","HL","AF'","BC'","DE'","HL'","IX","IY","SP","PC"};
        char body[4096];
        size_t pos = (size_t)snprintf(body, sizeof(body),
                                      "{\"variables\":[{\"name\":\"PHYS_PC\",\"value\":\"0x%06X\",\"variablesReference\":0}", cur_phys_pc);
        for (int i = 0; i < 12; i++) {
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                    ",{\"name\":\"%s\",\"value\":\"0x%04X\",\"variablesReference\":0}", rnames[i], z80_regs[i]);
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
        const LineMap *lm = lookup_phys_line(cur_phys_pc);

        // 1. Ассемблер: строго 1 инструкция (с перешагиванием CALL при F10)
        if (!lm || ends_with(lm->file, ".asm") || ends_with(lm->file, ".inc")) {
            uint8_t op = gdb_read_phys_byte(cur_phys_pc);
            uint32_t call_len = is_over ? get_call_next_offset(op) : 0;
            if (call_len > 0) {
                temp_step_bp = cur_phys_pc + call_len;
                sync_all_breakpoints();
                gdb_send_raw("c");
                target_running = true;
            } else {
                char resp[128];
                gdb_cmd("s", resp, sizeof(resp));
                gdb_refresh_state();
                dap_send_event("stopped", "{\"reason\":\"step\",\"threadId\":1}");
            }
            return;
        }

        // 2. C-код, Step Over (F10): ставим временный брейкпоинт прямо на следующую строку C
        if (is_over) {
            uint32_t next_phys = find_next_c_line_phys(lm->file, lm->line);
            if (next_phys != 0 && next_phys != cur_phys_pc) {
                temp_step_bp = next_phys;
                sync_all_breakpoints();
                gdb_send_raw("c");
                target_running = true;
                return;
            }
        }

        // 3. C-код, Step Into (F11) или последняя строка функции: шагаем до смены строки/файла
        char start_file[256];
        snprintf(start_file, sizeof(start_file), "%s", lm->file);
        int start_line = lm->line;

        for (int guard = 0; guard < 200; guard++) {
            char resp[128];
            gdb_cmd("s", resp, sizeof(resp));
            gdb_refresh_state();
            const LineMap *cur = lookup_phys_line(cur_phys_pc);
            if (!cur || cur->line != start_line || strcmp(cur->file, start_file) != 0) {
                break;
            }
        }
        dap_send_event("stopped", "{\"reason\":\"step\",\"threadId\":1}");
        return;
    }

        if (strcmp(cmd, "stepOut") == 0) {
        dap_send_response(req_seq, cmd, true, NULL);
        gdb_refresh_state();
        uint16_t sp = z80_regs[10];
        uint32_t target_ret_phys = 0;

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
        }        dap_send_response(req_seq, cmd, false, "{\"message\":\"Symbol not found\"}");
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
            if (gdb_recv_packet(resp, sizeof(resp), 0) > 0 && resp[0] == 'T') {
                target_running = false;
                bool was_temp = (temp_step_bp != 0);
                if (was_temp) {
                    temp_step_bp = 0;
                    sync_all_breakpoints();
                }
                gdb_refresh_state();
                dap_send_event("stopped", was_temp
                    ? "{\"reason\":\"step\",\"threadId\":1}"
                    : "{\"reason\":\"breakpoint\",\"threadId\":1}");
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