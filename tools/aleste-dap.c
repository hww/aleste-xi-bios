#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "z80ex_dasm.h"
static uint8_t *dasm_buf_ptr = NULL;
static uint16_t dasm_base_pc = 0;
static int dasm_buf_len = 0;
static Z80EX_BYTE dap_dasm_read(Z80EX_WORD addr, void *user_data) {
    (void)user_data;
    uint16_t off = (uint16_t)(addr - dasm_base_pc);
    return (dasm_buf_ptr && off < (uint16_t)dasm_buf_len) ? dasm_buf_ptr[off] : 0;
}
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_SYMS       32768
#define MAX_LINES      131072
#define MAX_FRAMES     2048
#define MAX_FRAME_VARS 24
#define MAX_BPS        256

typedef struct {
    char name[128];
    char file[256];
    int line;
    uint32_t addr_raw;
    uint32_t phys24;
    int is_const;
    int is_data;
    int mod_id;
} SymInfo;

typedef struct {
    char file[256];
    int line;
    uint32_t phys24;
    int mod_id;
} LineMap;

typedef struct {
    char name[64];
    bool is_reg;
    bool is_sp;
    bool is_str;
    int offset;
    char reg[16];
    int size;
} FrameVar;

typedef struct {
    char func_name[64];
    char file[256];
    uint32_t start_phys;
    uint32_t end_phys;
    int mod_id;
    FrameVar vars[MAX_FRAME_VARS];
    int nvars;
} FuncFrame;

typedef struct {
    char file[256];
    int line;
    uint32_t phys;
} ActiveBp;

static SymInfo syms[MAX_SYMS];
static int nsym = 0;

static LineMap lmap[MAX_LINES];
static int nlmap = 0;

static FuncFrame frames[MAX_FRAMES];
static int nframes = 0;

static ActiveBp active_bps[MAX_BPS];
static int n_active_bps = 0;
static bool bps_dirty = false;

static char workspace_root[512] = ".";
static char dbg_json_cfg[512] = "build/dbg.json";
static char gdb_host[128] = "127.0.0.1";
static int gdb_port = 2345;

static int gdb_sock = -1;
static bool gdb_no_ack = false;
static bool target_running = false;
static int dap_seq = 1;
static uint32_t temp_step_bp = 0;
static char step_start_file[256] = "";
static int step_start_line = 0;

static void base64_encode(const uint8_t *src, int len, char *dst) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int j = 0;
    for (int i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)src[i] << 16;
        if (i + 1 < len) v |= (uint32_t)src[i + 1] << 8;
        if (i + 2 < len) v |= (uint32_t)src[i + 2];
        dst[j++] = tbl[(v >> 18) & 0x3F];
        dst[j++] = tbl[(v >> 12) & 0x3F];
        dst[j++] = (i + 1 < len) ? tbl[(v >> 6) & 0x3F] : '=';
        dst[j++] = (i + 2 < len) ? tbl[v & 0x3F] : '=';
    }
    dst[j] = 0;
}

static void dap_send_event(const char *event, const char *body_json);

static uint16_t z80_regs[12];
static uint16_t mmu_regs[7];
static uint32_t cur_phys_pc = 0xC00000;

static uint32_t cpu_to_phys24(uint16_t addr16) {
    int win = (addr16 >> 14) & 3;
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
    return ((uint32_t)slot << 22) | ((uint32_t)bank << 14) | (addr16 & 0x3FFF);
}


static void fix_win_path(char *s) {
    for (char *q = s; *q; q++) if (*q == 92) *q = '/';
    if (isalpha((unsigned char)s[0]) && s[1] == ':' && s[2] == '/') {
        char drv = (char)tolower((unsigned char)s[0]);
        memmove(s + 6, s + 3, strlen(s + 3) + 1);
        memcpy(s, "/mnt/", 5);
        s[5] = drv;
    }
}

static void norm_rel_path(char *dst, size_t cap, const char *src) {
    size_t wlen = strlen(workspace_root);
    if (wlen > 0 && strncmp(src, workspace_root, wlen) == 0) {
        src += wlen;
        while (*src == '/' || *src == 92) src++;
    } else {
        const char *p = strstr(src, "/aleste-xi-bios/");
        if (p) src = p + strlen("/aleste-xi-bios/");
    }
    while (strncmp(src, "./", 2) == 0 || strncmp(src, "../", 3) == 0) {
        src += (strncmp(src, "./", 2) == 0) ? 2 : 3;
    }
    snprintf(dst, cap, "%s", src);
    for (char *q = dst; *q; q++) if (*q == 92) *q = '/';
}

static bool file_exists_wsl(const char *path) {
    char wsl[512];
    snprintf(wsl, sizeof(wsl), "%s", path);
    fix_win_path(wsl);
    return access(wsl, F_OK) == 0;
}

static void make_abs_path(char *dst, size_t cap, const char *rel) {
    char root[512];
    snprintf(root, sizeof(root), "%s", workspace_root);
    for (char *q = root; *q; q++) if (*q == 92) *q = '/';
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", rel);
    for (char *q = tmp; *q; q++) if (*q == 92) *q = '/';
    if ((isalpha((unsigned char)tmp[0]) && tmp[1] == ':') || tmp[0] == '/') {
        snprintf(dst, cap, "%s", tmp);
        return;
    }
    const char *prefixes[] = { "", "dos/", "rom/", "src/", "dos/test/sys/", "dos/test/", NULL };
    for (int i = 0; prefixes[i]; i++) {
        snprintf(dst, cap, "%.*s/%s%.*s", 220, root, prefixes[i], 220, tmp);
        if (file_exists_wsl(dst)) return;
    }
    snprintf(dst, cap, "%.*s/%.*s", 250, root, 250, tmp);
}

static bool ends_with(const char *s, const char *suf) {
    size_t ls = strlen(s), lf = strlen(suf);
    return ls >= lf && strcmp(s + ls - lf, suf) == 0;
}

static bool json_obj_int(const char *obj, const char *key, int *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "%c%s%c:", 34, key, 34);
    const char *p = strstr(obj, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    *out = atoi(p);
    return true;
}

static bool json_obj_u32(const char *obj, const char *key, uint32_t *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "%c%s%c:", 34, key, 34);
    const char *p = strstr(obj, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == 34) p++;
    *out = (uint32_t)strtoul(p, NULL, 0);
    return true;
}

static bool json_obj_str(const char *obj, const char *key, char *out, size_t cap) {
    char pat[64];
    snprintf(pat, sizeof(pat), "%c%s%c:", 34, key, 34);
    const char *p = strstr(obj, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p && *p != 34) p++;
    if (*p != 34) return false;
    p++;
    size_t k = 0;
    while (*p && *p != 34 && k + 1 < cap) {
        if (*p == 92 && p[1]) p++;
        out[k++] = *p++;
    }
    out[k] = 0;
    return true;
}

static uint32_t apply_mod_offset(uint32_t addr, uint32_t mod_offset) {
    if (addr < 0x10000u) return addr + mod_offset;
    return addr;
}

static void parse_frame_vars(FuncFrame *fr, const char *line) {
    fr->nvars = 0;
    const char *va = strstr(line, "\"vars\"");
    if (!va) return;
    const char *p = strchr(va, '[');
    if (!p) return;
    p++;
    while (*p && *p != ']' && fr->nvars < MAX_FRAME_VARS) {
        const char *ob = strchr(p, '{');
        if (!ob) break;
        const char *cb = strchr(ob, '}');
        if (!cb) break;
        char vbuf[256];
        size_t len = (size_t)(cb - ob + 1);
        if (len >= sizeof(vbuf)) len = sizeof(vbuf) - 1;
        memcpy(vbuf, ob, len);
        vbuf[len] = 0;

        FrameVar *fv = &fr->vars[fr->nvars];
        memset(fv, 0, sizeof(*fv));
        char loc[16] = "";
        if (json_obj_str(vbuf, "n", fv->name, sizeof(fv->name)) &&
            json_obj_str(vbuf, "loc", loc, sizeof(loc))) {
            fv->is_reg = (strcmp(loc, "reg") == 0);
            fv->is_sp = (strcmp(loc, "sp") == 0);
            if (fv->is_reg) {
                json_obj_str(vbuf, "reg", fv->reg, sizeof(fv->reg));
            } else {
                json_obj_int(vbuf, "off", &fv->offset);
            }
            if (!json_obj_int(vbuf, "sz", &fv->size) || fv->size <= 0) fv->size = 2;
            int str_flag = 0;
            if (json_obj_int(vbuf, "str", &str_flag)) fv->is_str = (str_flag != 0);
            fr->nvars++;
        }
        p = cb + 1;
    }
}

static void prefix_mod_file(char *dst, size_t cap, const char *raw, const char *mod_prefix) {
    char tmp[256];
    norm_rel_path(tmp, sizeof(tmp), raw);
    if (mod_prefix[0] && !strchr(tmp, '/') && strncmp(raw, "../", 3) != 0) {
        snprintf(dst, cap, "%s/%s", mod_prefix, tmp);
    } else {
        snprintf(dst, cap, "%s", tmp);
    }
}

static bool load_one_dbg_json(const char *path, int mod_id, uint32_t mod_offset) {
    FILE *f = fopen(path, "r");
    if (!f) return false;

    char mod_prefix[128] = "";
    if (strstr(path, "/dos/test/sys/") != NULL) snprintf(mod_prefix, sizeof(mod_prefix), "dos/test/sys");
    else if (strstr(path, "/dos/demo/") != NULL) snprintf(mod_prefix, sizeof(mod_prefix), "dos/demo");
    else if (strstr(path, "/dos/p3de/") != NULL) snprintf(mod_prefix, sizeof(mod_prefix), "dos/p3de");
    else if (strstr(path, "/dos/") != NULL) snprintf(mod_prefix, sizeof(mod_prefix), "dos");

    enum { SEC_NONE, SEC_LINES, SEC_SYMS, SEC_FRAMES } sec = SEC_NONE;
    char line[8192];
    int added = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "\"lines\"")) { sec = SEC_LINES; continue; }
        if (strstr(line, "\"symbols\"")) { sec = SEC_SYMS; continue; }
        if (strstr(line, "\"frames\"")) { sec = SEC_FRAMES; continue; }
        if (line[0] == ' ' && line[2] == ']') { sec = SEC_NONE; continue; }

        const char *obj = strchr(line, '{');
        if (!obj) continue;

        if (sec == SEC_LINES && nlmap < MAX_LINES) {
            LineMap *lm = &lmap[nlmap];
            uint32_t raw_p = 0;
            char raw_f[256] = "";
            if (json_obj_str(obj, "f", raw_f, sizeof(raw_f)) &&
                strstr(raw_f, "/z88dk/") == NULL && strstr(raw_f, "_DEVELOPMENT/") == NULL &&
                json_obj_int(obj, "l", &lm->line) &&
                json_obj_u32(obj, "p", &raw_p)) {
                prefix_mod_file(lm->file, sizeof(lm->file), raw_f, mod_prefix);
                lm->phys24 = apply_mod_offset(raw_p, mod_offset);
                lm->mod_id = mod_id;
                nlmap++;
                added++;
            }
        } else if (sec == SEC_SYMS && nsym < MAX_SYMS) {
            SymInfo *s = &syms[nsym];
            uint32_t raw_p = 0;
            if (json_obj_str(obj, "n", s->name, sizeof(s->name)) &&
                json_obj_u32(obj, "p", &raw_p)) {
                char raw_sf[256] = "";
                if (json_obj_str(obj, "f", raw_sf, sizeof(raw_sf))) {
                    prefix_mod_file(s->file, sizeof(s->file), raw_sf, mod_prefix);
                } else s->file[0] = 0;
                json_obj_int(obj, "l", &s->line);
                json_obj_u32(obj, "r", &s->addr_raw);
                json_obj_int(obj, "c", &s->is_const);
                json_obj_int(obj, "d", &s->is_data);
                s->phys24 = s->is_const ? 0 : apply_mod_offset(raw_p, mod_offset);
                s->mod_id = mod_id;
                nsym++;
                added++;
            }
        } else if (sec == SEC_FRAMES && nframes < MAX_FRAMES) {
            FuncFrame *fr = &frames[nframes];
            uint32_t s_raw = 0, e_raw = 0;
            if (json_obj_str(obj, "fn", fr->func_name, sizeof(fr->func_name)) &&
                json_obj_u32(obj, "s", &s_raw) &&
                json_obj_u32(obj, "e", &e_raw)) {
                char raw_ff[256] = "";
                if (json_obj_str(obj, "f", raw_ff, sizeof(raw_ff))) {
                    prefix_mod_file(fr->file, sizeof(fr->file), raw_ff, mod_prefix);
                } else fr->file[0] = 0;
                fr->start_phys = apply_mod_offset(s_raw, mod_offset);
                fr->end_phys = apply_mod_offset(e_raw, mod_offset);
                fr->mod_id = mod_id;
                parse_frame_vars(fr, obj);
                nframes++;
                added++;
            }
        }
    }
    fclose(f);
    return added > 0;
}

static const char *path_basename(const char *p) {
    const char *s1 = strrchr(p, '/');
    const char *s2 = strrchr(p, 92);
    const char *s = (s1 > s2) ? s1 : s2;
    return s ? s + 1 : p;
}

static uint32_t lookup_line_phys(const char *file, int req_line, int *actual_line) {
    char rel[256];
    norm_rel_path(rel, sizeof(rel), file);
    if (!rel[0]) return 0;

    int best_line = 0;
    uint32_t best_phys = 0;
    for (int i = 0; i < nlmap; i++) {
        if (strcasecmp(lmap[i].file, rel) != 0) continue;
        if (lmap[i].line == req_line) {
            *actual_line = req_line;
            return lmap[i].phys24;
        }
        if (lmap[i].line > req_line && (best_line == 0 || lmap[i].line < best_line)) {
            best_line = lmap[i].line;
            best_phys = lmap[i].phys24;
        }
    }
    if (best_phys != 0) {
        *actual_line = best_line;
        return best_phys;
    }

    const char *req_base = path_basename(rel);
    for (int i = 0; i < nlmap; i++) {
        if (strcasecmp(path_basename(lmap[i].file), req_base) != 0) continue;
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

static int snap_to_code_line(const char *abs_path, int line) {
    if (!abs_path || line <= 0) return line;
    FILE *f = fopen(abs_path, "r");
    if (!f) return line;
    char buf[512];
    int cur = 0, found = line;
    while (fgets(buf, sizeof(buf), f)) {
        cur++;
        if (cur < line) continue;
        if (cur > line + 8) break;
        const char *p = buf;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == 0 || *p == '\r' || *p == '\n' || *p == ';' ||
            (p[0] == '/' && (p[1] == '/' || p[1] == '*'))) {
            continue;
        }
        found = cur;
        break;
    }
    fclose(f);
    return found;
}

static const LineMap *lookup_phys_line(uint32_t phys) {
    const LineMap *exact = NULL;
    const LineMap *best = NULL;
    uint32_t best_diff = 0xFFFFFFFFu;
    bool in_user_pool = (phys >= 0xC10000u && phys < 0xF40000u);
    for (int i = 0; i < nlmap; i++) {
        if (in_user_pool && lmap[i].phys24 < 0x010000u) continue;
        if (lmap[i].phys24 == phys) {
            if (!exact || lmap[i].line > exact->line) exact = &lmap[i];
            continue;
        }
        if (lmap[i].phys24 < phys && (phys - lmap[i].phys24) < 64) {
            uint32_t diff = phys - lmap[i].phys24;
            if (!best || diff < best_diff || (diff == best_diff && lmap[i].line > best->line)) {
                best = &lmap[i];
                best_diff = diff;
            }
        }
    }
    return exact ? exact : best;
}

static void get_line_phys_range(const LineMap *lm, uint32_t *out_start, uint32_t *out_end) {
    *out_start = lm->phys24;
    uint32_t next_addr = lm->phys24 + 64;
    for (int i = 0; i < nlmap; i++) {
        if (lmap[i].mod_id != lm->mod_id) continue;
        if (lmap[i].phys24 > lm->phys24 && lmap[i].phys24 < next_addr) {
            if (lmap[i].line != lm->line || strcmp(lmap[i].file, lm->file) != 0) {
                next_addr = lmap[i].phys24;
            }
        }
    }
    *out_end = next_addr;
}

static const FuncFrame *lookup_phys_frame(uint32_t phys) {
    const FuncFrame *best = NULL;
    uint32_t best_span = 0xFFFFFFFFu;
    for (int i = 0; i < nframes; i++) {
        if (phys >= frames[i].start_phys && phys <= frames[i].end_phys) {
            uint32_t span = frames[i].end_phys - frames[i].start_phys;
            if (!best || span < best_span) {
                best = &frames[i];
                best_span = span;
            }
        }
    }
    return best;
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

static int gdb_connect(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)gdb_port);
    inet_pton(AF_INET, gdb_host, &sa.sin_addr);
    if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) { close(s); return -1; }
    gdb_sock = s;
    return 0;
}

static void gdb_send_raw(const char *payload) {
    if (gdb_sock < 0) return;
    uint8_t cs = 0;
    for (const char *p = payload; *p; p++) cs += (uint8_t)*p;
    char pkt[4096];
    int n = snprintf(pkt, sizeof(pkt), "$%s#%02x", payload, cs);
    send(gdb_sock, pkt, (size_t)n, 0);
}

static int gdb_recv_packet(char *out, size_t cap, int timeout_ms) {
    if (gdb_sock < 0) return -1;
    size_t pos = 0;
    bool in_pkt = false;
    int csum_left = 0;
    char rbuf[4096];
    size_t rpos = 0, rlen = 0;

    while (1) {
        if (rpos >= rlen) {
            if (timeout_ms >= 0) {
                fd_set rfds;
                FD_ZERO(&rfds);
                FD_SET(gdb_sock, &rfds);
                struct timeval tv = {timeout_ms / 1000, (timeout_ms % 1000) * 1000};
                int r = select(gdb_sock + 1, &rfds, NULL, NULL, &tv);
                if (r <= 0) return r;
            }
            ssize_t n = recv(gdb_sock, rbuf, sizeof(rbuf), 0);
            if (n <= 0) return -1;
            rpos = 0;
            rlen = (size_t)n;
        }
        char ch = rbuf[rpos++];
        if (!in_pkt) {
            if (ch == '$') { in_pkt = true; pos = 0; }
            continue;
        }
        if (csum_left > 0) {
            if (--csum_left == 0) {
                out[pos] = 0;
                if (!gdb_no_ack) send(gdb_sock, "+", 1, 0);
                return (int)pos;
            }
            continue;
        }
        if (ch == '#') csum_left = 2;
        else if (pos + 1 < cap) out[pos++] = ch;
    }
}

static bool gdb_cmd(const char *payload, char *resp, size_t cap) {
    if (target_running || gdb_sock < 0) {
        if (resp && cap > 0) resp[0] = 0;
        return false;
    }
    gdb_send_raw(payload);
    char tmp[1024];
    char *buf = resp ? resp : tmp;
    size_t bcap = resp ? cap : sizeof(tmp);
    while (1) {
        int r = gdb_recv_packet(buf, bcap, 2000);
        if (r <= 0) { if (bcap > 0) buf[0] = 0; return false; }
        if (buf[0] == 'O' && buf[1] != 'K') continue;
        if (buf[0] == 'E' && isxdigit((unsigned char)buf[1])) return false;
        return true;
    }
}

static int gdb_read_block(uint32_t addr, uint8_t *dst, int len) {
    if (len <= 0) return 0;
    if (len > 1024) len = 1024;
    char cmd[64], resp[2100];
    snprintf(cmd, sizeof(cmd), "m%x,%x", (unsigned int)addr, (unsigned int)len);
    if (!gdb_cmd(cmd, resp, sizeof(resp))) return 0;
    int got = 0;
    for (int i = 0; i < len && resp[i * 2] && resp[i * 2 + 1]; i++) {
        dst[i] = (uint8_t)((hexval(resp[i * 2]) << 4) | hexval(resp[i * 2 + 1]));
        got++;
    }
    return got;
}

static uint8_t gdb_read_phys_byte(uint32_t phys) {
    uint8_t b = 0xFF;
    gdb_read_block(phys, &b, 1);
    return b;
}

static void gdb_monitor(const char *mon_cmd) {
    char hex_cmd[512];
    int pos = snprintf(hex_cmd, sizeof(hex_cmd), "qRcmd,");
    for (const char *p = mon_cmd; *p && pos + 3 < (int)sizeof(hex_cmd); p++) {
        pos += snprintf(hex_cmd + pos, 3, "%02x", (uint8_t)*p);
    }
    gdb_cmd(hex_cmd, NULL, 0);
}

static void sync_all_breakpoints(void) {
    if (target_running || gdb_sock < 0) {
        bps_dirty = true;
        dap_send_event("output", "{\"category\":\"console\",\"output\":\"[DAP SYNC] Deferred (target running or GDB disconnected)\\n\"}");
        return;
    }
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
    char sinfo[256];
    snprintf(sinfo, sizeof(sinfo),
             "{\"category\":\"console\",\"output\":\"[DAP SYNC] Sent %d breakpoint(s) to GDB\\n\"}",
             n_active_bps);
    dap_send_event("output", sinfo);
    bps_dirty = false;
}

static void gdb_refresh_state(void) {
    if (target_running) return;
    char resp[256];
    if (!gdb_cmd("g", resp, sizeof(resp)) || strlen(resp) < 76) return;
    for (int i = 0; i < 12; i++) {
        uint8_t lo = (uint8_t)((hexval(resp[i * 4]) << 4) | hexval(resp[i * 4 + 1]));
        uint8_t hi = (uint8_t)((hexval(resp[i * 4 + 2]) << 4) | hexval(resp[i * 4 + 3]));
        z80_regs[i] = (uint16_t)(lo | (hi << 8));
    }
    for (int i = 0; i < 7; i++) {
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

static uint32_t get_call_next_offset(uint8_t op) {
    if (op == 0xCD || op == 0xC4 || op == 0xCC || op == 0xD4 ||
        op == 0xDC || op == 0xE4 || op == 0xEC || op == 0xF4 || op == 0xFC) return 3;
    if (op == 0xEF) return 1;
    return 0;
}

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

static bool is_func_symbol(const char *sym_name, int mod_id) {
    const char *n = (sym_name[0] == '_') ? sym_name + 1 : sym_name;
    for (int i = 0; i < nframes; i++) {
        if (frames[i].mod_id == mod_id && strcmp(frames[i].func_name, n) == 0) return true;
    }
    return false;
}

typedef struct {
    char disp[128];
    char raw[128];
    uint32_t p24;
    uint16_t a16;
    bool same_file;
} GlobItem;

static int cmp_glob_items(const void *a, const void *b) {
    const GlobItem *ga = (const GlobItem *)a;
    const GlobItem *gb = (const GlobItem *)b;
    if (ga->same_file != gb->same_file) return ga->same_file ? -1 : 1;
    return strcasecmp(ga->disp, gb->disp);
}

static void format_phys_string_preview(uint32_t phys, char *out, size_t cap) {
    out[0] = 0;
    uint8_t sbuf[48];
    int n = gdb_read_block(phys, sbuf, 48);
    if (n <= 0) return;
    if (sbuf[0] == 0) {
        snprintf(out, cap, " \\\"\\\"");
        return;
    }
    int printable = 0;
    for (int i = 0; i < n && sbuf[i] != 0; i++) {
        if (sbuf[i] >= 0x20 && sbuf[i] < 0x7F) printable++;
        else return;
    }
    if (printable < 1) return;
    size_t p = 0;
    p += (size_t)snprintf(out + p, cap - p, " \\\"");
    for (int i = 0; i < printable && p + 8 < cap; i++) {
        uint8_t ch = sbuf[i];
        if (ch == '"' || ch == '\\') { out[p++] = '\\'; out[p++] = '\\'; out[p++] = '\\'; out[p++] = (char)ch; }
        else { out[p++] = (char)ch; }
    }
    p += (size_t)snprintf(out + p, cap - p, "\\\"");
}

static void format_c_string_preview(uint16_t ptr, char *out, size_t cap) {
    out[0] = 0;
    if (ptr == 0) { snprintf(out, cap, " (NULL)"); return; }
    uint8_t sbuf[48];
    int n = gdb_read_block(cpu_to_phys24(ptr), sbuf, 48);
    if (n <= 0) return;
    size_t p = 0;
    p += (size_t)snprintf(out + p, cap - p, " \\\"");
    for (int i = 0; i < n && p + 8 < cap; i++) {
        uint8_t ch = sbuf[i];
        if (ch == 0) break;
        if (ch == '"' || ch == '\\') { out[p++] = '\\'; out[p++] = '\\'; out[p++] = '\\'; out[p++] = (char)ch; }
        else if (ch == '\n') { out[p++] = '\\'; out[p++] = '\\'; out[p++] = 'n'; }
        else if (ch == '\r') { out[p++] = '\\'; out[p++] = '\\'; out[p++] = 'r'; }
        else if (ch >= 0x20 && ch < 0x7F) { out[p++] = (char)ch; }
        else { out[p++] = '.'; }
    }
    p += (size_t)snprintf(out + p, cap - p, "\\\"");
}

static uint32_t eval_reg_value(const char *reg) {
    if (strcmp(reg, "a") == 0) return z80_regs[0] >> 8;
    if (strcmp(reg, "f") == 0) return z80_regs[0] & 0xFF;
    if (strcmp(reg, "b") == 0) return z80_regs[1] >> 8;
    if (strcmp(reg, "c") == 0) return z80_regs[1] & 0xFF;
    if (strcmp(reg, "d") == 0) return z80_regs[2] >> 8;
    if (strcmp(reg, "e") == 0) return z80_regs[2] & 0xFF;
    if (strcmp(reg, "h") == 0) return z80_regs[3] >> 8;
    if (strcmp(reg, "l") == 0) return z80_regs[3] & 0xFF;
    if (strcmp(reg, "bc") == 0) return z80_regs[1];
    if (strcmp(reg, "de") == 0) return z80_regs[2];
    if (strcmp(reg, "hl") == 0) return z80_regs[3];
    if (strcmp(reg, "ix") == 0) return z80_regs[8];
    if (strcmp(reg, "iy") == 0) return z80_regs[9];
    if (strcmp(reg, "dehl") == 0) return ((uint32_t)z80_regs[2] << 16) | z80_regs[3];
    return 0;
}

static void handle_dap_request(const char *msg) {
    int req_seq = 0;
    char cmd[64] = "";
    json_obj_int(msg, "seq", &req_seq);
    json_obj_str(msg, "command", cmd, sizeof(cmd));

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
        json_obj_str(msg, "workspaceRoot", workspace_root, sizeof(workspace_root));
        dbg_json_cfg[0] = 0;
        json_obj_str(msg, "dbgJson", dbg_json_cfg, sizeof(dbg_json_cfg));
        json_obj_str(msg, "host", gdb_host, sizeof(gdb_host));
        json_obj_int(msg, "port", &gdb_port);

        nsym = nlmap = nframes = 0;
        int loaded_mods = 0;

        const char *marr = strstr(msg, "\"modules\"");
        if (marr) {
            const char *p = strchr(marr, '[');
            const char *mend = p ? strchr(p, ']') : NULL;
            if (p && mend) p++;
            while (p && mend && p < mend) {
                const char *ob = strchr(p, '{');
                if (!ob || ob >= mend) break;
                const char *cb = strchr(ob, '}');
                if (!cb || cb > mend) break;

                char mobj[1024];
                size_t olen = (size_t)(cb - ob + 1);
                if (olen >= sizeof(mobj)) olen = sizeof(mobj) - 1;
                memcpy(mobj, ob, olen);
                mobj[olen] = 0;

                char mdbg[512] = "";
                uint32_t moff = 0;
                if (!json_obj_str(mobj, "dbg", mdbg, sizeof(mdbg))) {
                    json_obj_str(mobj, "dbgJson", mdbg, sizeof(mdbg));
                }
                if (!json_obj_u32(mobj, "offset", &moff)) {
                    json_obj_u32(mobj, "base", &moff);
                }
                if (mdbg[0]) {
                    char abs_m[512];
                    make_abs_path(abs_m, sizeof(abs_m), mdbg);
                    int prev_lines = nlmap, prev_syms = nsym, prev_frames = nframes;
                    if (load_one_dbg_json(abs_m, loaded_mods, moff)) {
                        char minfo[768];
                        snprintf(minfo, sizeof(minfo),
                                 "{\"category\":\"console\",\"output\":\"[DAP MOD %d] %s (offset=0x%06X): +%d lines, +%d syms, +%d frames\\n\"}",
                                 loaded_mods, abs_m, moff,
                                 nlmap - prev_lines, nsym - prev_syms, nframes - prev_frames);
                        dap_send_event("output", minfo);
                        loaded_mods++;
                    } else {
                        char warn[768];
                        snprintf(warn, sizeof(warn),
                                 "{\"category\":\"stderr\",\"output\":\"[DAP ERROR] Cannot load module dbg: %s\\n\"}",
                                 abs_m);
                        dap_send_event("output", warn);
                    }
                }
                p = cb + 1;
            }
        }

        if (loaded_mods == 0 && dbg_json_cfg[0]) {
            char abs_json[512];
            make_abs_path(abs_json, sizeof(abs_json), dbg_json_cfg);
            if (load_one_dbg_json(abs_json, 0, 0)) loaded_mods = 1;
        }

        if (loaded_mods == 0) {
            dap_send_response(req_seq, cmd, false,
                              "{\"message\":\"DAP Config Error: no valid .dbg.json modules loaded from launch.json\"}");
            return;
        }

        char ok_msg[512];
        snprintf(ok_msg, sizeof(ok_msg),
                 "{\"category\":\"console\",\"output\":\"[DAP] Loaded %d module(s): %d lines, %d symbols, %d frames\\n\"}",
                 loaded_mods, nlmap, nsym, nframes);
        dap_send_event("output", ok_msg);

        for (int attempt = 0; attempt < 50; attempt++) {
            if (gdb_connect() == 0) break;
            usleep(100000);
        }
        if (gdb_sock < 0) {
            dap_send_response(req_seq, cmd, false, "{\"message\":\"Cannot connect to alestelx GDB server\"}");
            return;
        }
        char resp[128];
        if (gdb_cmd("QStartNoAckMode", resp, sizeof(resp)) && strcmp(resp, "OK") == 0) gdb_no_ack = true;
        gdb_refresh_state();
        dap_send_response(req_seq, cmd, true, NULL);
        dap_send_event("stopped", "{\"reason\":\"entry\",\"threadId\":1}");
        return;
    }

    if (strcmp(cmd, "configurationDone") == 0) {
        sync_all_breakpoints();
        dap_send_response(req_seq, cmd, true, NULL);
        return;
    }

    if (strcmp(cmd, "setBreakpoints") == 0) {
        char path[512] = "", rel[256] = "";
        json_obj_str(msg, "path", path, sizeof(path));
        norm_rel_path(rel, sizeof(rel), path);

        int kept = 0;
        for (int i = 0; i < n_active_bps; i++) {
            if (strcasecmp(active_bps[i].file, rel) != 0) active_bps[kept++] = active_bps[i];
        }
        n_active_bps = kept;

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
                    active_bps[n_active_bps].line = act_line;
                    active_bps[n_active_bps].phys = phys;
                    n_active_bps++;
                    char info[768];
                    snprintf(info, sizeof(info),
                             "{\"category\":\"console\",\"output\":\"[DAP BP] %s:%d -> p:%06X\\n\"}",
                             rel, act_line, phys);
                    dap_send_event("output", info);
                    jpos += (size_t)snprintf(bps_json + jpos, sizeof(bps_json) - jpos,
                                             "%s{\"verified\":true,\"line\":%d}", first ? "" : ",", act_line);
                } else {
                    bool file_found = false;
                    const char *req_base = path_basename(rel);
                    for (int k = 0; k < nlmap; k++) {
                        if (strcasecmp(lmap[k].file, rel) == 0 ||
                            strcasecmp(path_basename(lmap[k].file), req_base) == 0) {
                            file_found = true;
                            break;
                        }
                    }
                    char warn[896];
                    if (!file_found) {
                        snprintf(warn, sizeof(warn),
                                 "{\"category\":\"stderr\",\"output\":\"[DAP ERROR] File not found in loaded .dbg.json modules: '%s' (line %d)\\n\"}",
                                 rel, req_line);
                    } else {
                        snprintf(warn, sizeof(warn),
                                 "{\"category\":\"stderr\",\"output\":\"[DAP WARNING] File '%s' found, but no executable code at or after line %d\\n\"}",
                                 rel, req_line);
                    }
                    dap_send_event("output", warn);
                    jpos += (size_t)snprintf(bps_json + jpos, sizeof(bps_json) - jpos,
                                             "%s{\"verified\":false,\"line\":%d,\"message\":\"%s\"}",
                                             first ? "" : ",", req_line,
                                             file_found ? "No code at line" : "File not found in dbg.json");
                }
                first = false;
            }
        }
        sync_all_breakpoints();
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
        {
            char dbg_out[1024];
            char abs_dbg[512] = "";
            bool has_src = false;
            if (lm) {
                make_abs_path(abs_dbg, sizeof(abs_dbg), lm->file);
                has_src = file_exists_wsl(abs_dbg);
            }
            if (has_src) {
                snprintf(dbg_out, sizeof(dbg_out),
                         "{\"category\":\"console\",\"output\":\"[DAP STOP] %s:%d (PC=%04X [p:%06X])\\n\"}",
                         abs_dbg, lm->line, z80_regs[11], cur_phys_pc);
            } else {
                snprintf(dbg_out, sizeof(dbg_out),
                         "{\"category\":\"console\",\"output\":\"[DAP STOP] PC=%04X [p:%06X] (no local source)\\n\"}",
                         z80_regs[11], cur_phys_pc);
            }
            dap_send_event("output", dbg_out);
        }
        const FuncFrame *fr0 = lookup_phys_frame(cur_phys_pc);
        const char *fn0 = (fr0 && fr0->func_name[0]) ? fr0->func_name : "PC";

        char body[16384];
        size_t pos = (size_t)snprintf(body, sizeof(body), "{\"stackFrames\":[");
        char abs_src[512] = "";
        bool has_src0 = false;
        if (lm) {
            make_abs_path(abs_src, sizeof(abs_src), lm->file);
            has_src0 = file_exists_wsl(abs_src);
        }
        if (has_src0) {
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                     "{\"id\":1,\"name\":\"%s (%04X) [p:%06X]\",\"line\":%d,\"column\":1,"
                     "\"source\":{\"name\":\"%s\",\"path\":\"%s\"}}",
                     fn0, z80_regs[11], cur_phys_pc, snap_to_code_line(abs_src, lm->line), lm->file, abs_src);
        } else {
            int sref = (int)((cur_phys_pc & 0xFFFFFFu) + 1u);
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                     "{\"id\":1,\"name\":\"%s (%04X) [p:%06X]\",\"line\":1,\"column\":1,"
                     "\"source\":{\"name\":\"PC=%04X [p:%06X]\",\"sourceReference\":%d}}",
                     fn0, z80_regs[11], cur_phys_pc, z80_regs[11], cur_phys_pc, sref);
        }
        int total_frames = 1;

        bool is_sup = (mmu_regs[0] & 0x01) != 0;
        uint8_t slots = is_sup ? (uint8_t)(mmu_regs[1] & 0xFF) : (uint8_t)(mmu_regs[1] >> 8);
        uint8_t banks[8] = {
            (uint8_t)(mmu_regs[2] & 0xFF), (uint8_t)(mmu_regs[2] >> 8),
            (uint8_t)(mmu_regs[3] & 0xFF), (uint8_t)(mmu_regs[3] >> 8),
            (uint8_t)(mmu_regs[4] & 0xFF), (uint8_t)(mmu_regs[4] >> 8),
            (uint8_t)(mmu_regs[5] & 0xFF), (uint8_t)(mmu_regs[5] >> 8)
        };

        /* Read 128 bytes of stack in a single packet instead of 64 round-trips */
        uint16_t sp = z80_regs[10];
        uint8_t stk[128];
        int stk_len = gdb_read_block(cpu_to_phys24(sp), stk, 128);

        for (int off = 0; off + 1 < stk_len && total_frames < 16 && pos + 512 < sizeof(body); off += 2) {
            uint16_t ret_pc = (uint16_t)(stk[off] | (stk[off + 1] << 8));
            if (ret_pc < 3) continue;

            int win = (ret_pc >> 14) & 3;
            uint8_t slot = (slots >> (win * 2)) & 3;
            uint8_t bank = banks[(is_sup ? 0 : 4) + win];
            uint32_t mapped_phys = ((uint32_t)slot << 22) | ((uint32_t)bank << 14) | (ret_pc & 0x3FFF);

            uint32_t cands[6] = {
                mapped_phys, 0xC00000u + ret_pc,
                ((ret_pc >> 14) == 1) ? (0xEC0000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC4000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC8000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xECC000u + (ret_pc & 0x3FFF)) : 0
            };

            uint32_t caller_phys = 0;
            for (int c = 0; c < 6; c++) {
                uint32_t p = cands[c];
                if (p == 0 || !lookup_phys_line(p)) continue;
                uint8_t op[4] = {0};
                if (gdb_read_block(p - 3, op, 3) == 3) {
                    if (get_call_next_offset(op[0]) == 3 || get_call_next_offset(op[2]) == 1) {
                        caller_phys = p;
                        break;
                    }
                }
            }
            if (caller_phys == 0) continue;

            total_frames++;
            const LineMap *clm = lookup_phys_line(caller_phys);
            const FuncFrame *cfr = lookup_phys_frame(caller_phys);
            const char *cfn = (cfr && cfr->func_name[0]) ? cfr->func_name : "CALLER";
            if (clm) {
                char abs_csrc[512];
                make_abs_path(abs_csrc, sizeof(abs_csrc), clm->file);
                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                         ",{\"id\":%d,\"name\":\"%s (%04X) [p:%06X]\",\"line\":%d,\"column\":1,"
                         "\"source\":{\"name\":\"%s\",\"path\":\"%s\"}}",
                         total_frames, cfn, ret_pc, caller_phys, clm->line, clm->file, abs_csrc);
            } else {
                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                         ",{\"id\":%d,\"name\":\"%s (%04X) [p:%06X]\",\"line\":0,\"column\":0}",
                         total_frames, cfn, ret_pc, caller_phys);
            }
        }
        snprintf(body + pos, sizeof(body) - pos, "],\"totalFrames\":%d}", total_frames);
        dap_send_response(req_seq, cmd, true, body);
        return;
    }

    if (strcmp(cmd, "scopes") == 0) {
        dap_send_response(req_seq, cmd, true,
                          "{\"scopes\":["
                          "{\"name\":\"Z80 Registers & CPU Mode\",\"variablesReference\":1,\"expensive\":false},"
                          "{\"name\":\"Local Variables\",\"variablesReference\":2,\"expensive\":false},"
                          "{\"name\":\"Module Globals\",\"variablesReference\":3,\"expensive\":false}"
                          "]}");
        return;
    }

    if (strcmp(cmd, "variables") == 0) {
        int vref = 1;
        json_obj_int(msg, "variablesReference", &vref);
        gdb_refresh_state();

        char body[32768];
        size_t pos = (size_t)snprintf(body, sizeof(body), "{\"variables\":[");
        bool first = true;

        if (vref == 1) {
            uint8_t mctrl = (uint8_t)(mmu_regs[0] & 0xFF);
            uint8_t mmio_pg = (uint8_t)(mmu_regs[0] >> 8);
            bool is_sup = (mctrl & 0x01) != 0;
            bool int_msk = (mctrl & 0x08) != 0;
            uint8_t f = (uint8_t)(z80_regs[0] & 0xFF);
            char flags_str[9] = "SZ5H3PNC";
            for (int b = 0; b < 8; b++) if (!(f & (0x80 >> b))) flags_str[b] = '-';

            const char *rnames[12] = {"AF","BC","DE","HL","AF'","BC'","DE'","HL'","IX","IY","SP","PC"};
            int order[12] = {11, 10, 0, 1, 2, 3, 8, 9, 4, 5, 6, 7};
            for (int k = 0; k < 12; k++) {
                int idx = order[k];
                uint32_t rphys = cpu_to_phys24(z80_regs[idx]);
                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                        "%s{\"name\":\"%s\",\"value\":\"0x%04X [p:%06X]\",\"variablesReference\":0,\"memoryReference\":\"0x%X\"}",
                                        k == 0 ? "" : ",", rnames[idx], z80_regs[idx], rphys, rphys);
            }
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                ",{\"name\":\"FLAGS\",\"value\":\"[%s] (F=0x%02X)\",\"variablesReference\":0}"
                ",{\"name\":\"PHYS_PC\",\"value\":\"0x%06X\",\"variablesReference\":0}"
                ",{\"name\":\"MODE\",\"value\":\"%s (F0h=0x%02X, MMIO=0x%02X)\",\"variablesReference\":0}"
                ",{\"name\":\"INT\",\"value\":\"%s\",\"variablesReference\":0}"
                ",{\"name\":\"MMU_SUPER\",\"value\":\"slots=0x%02X banks=[%02X %02X %02X %02X]\",\"variablesReference\":0}"
                ",{\"name\":\"MMU_USER\",\"value\":\"slots=0x%02X banks=[%02X %02X %02X %02X]\",\"variablesReference\":0}"
                ",{\"name\":\"MMU_GATE\",\"value\":\"0x%04X\",\"variablesReference\":0}",
                flags_str, f, cur_phys_pc,
                is_sup ? "SUPERVISOR" : "USER", mctrl, mmio_pg,
                int_msk ? "MASKED" : "ENABLED",
                mmu_regs[1] & 0xFF, mmu_regs[2] & 0xFF, mmu_regs[2] >> 8, mmu_regs[3] & 0xFF, mmu_regs[3] >> 8,
                mmu_regs[1] >> 8, mmu_regs[4] & 0xFF, mmu_regs[4] >> 8, mmu_regs[5] & 0xFF, mmu_regs[5] >> 8,
                mmu_regs[6]);
        } else if (vref == 2) {
            const FuncFrame *fr = lookup_phys_frame(cur_phys_pc);
            if (fr && fr->nvars > 0) {
                uint16_t ix = z80_regs[8];
                uint8_t frame_mem[128];
                bool have_fmem = (gdb_read_block(cpu_to_phys24((uint16_t)(ix - 64)), frame_mem, 128) == 128);

                for (int v = 0; v < fr->nvars; v++) {
                    const FrameVar *fv = &fr->vars[v];
                    if (fv->is_reg) {
                        uint32_t rv = eval_reg_value(fv->reg);
                        char sprev[160] = "";
                        if (fv->is_str) format_c_string_preview((uint16_t)rv, sprev, sizeof(sprev));
                        pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                            "%s{\"name\":\"%s (%s)\",\"value\":\"0x%X (%u)%s\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                            first ? "" : ",", fv->name, fv->reg, rv, rv, sprev, (uint16_t)rv);
                    } else {
                        uint16_t base = fv->is_sp ? z80_regs[10] : ix;
                        uint16_t addr = (uint16_t)(base + fv->offset);
                        uint8_t b0 = 0, b1 = 0;
                        if (!fv->is_sp && have_fmem && fv->offset >= -64 && fv->offset <= 62) {
                            b0 = frame_mem[fv->offset + 64];
                            b1 = frame_mem[fv->offset + 65];
                        } else {
                            uint8_t tmp[2] = {0};
                            gdb_read_block(cpu_to_phys24(addr), tmp, 2);
                            b0 = tmp[0]; b1 = tmp[1];
                        }
                        uint16_t w = (fv->size == 1) ? b0 : (uint16_t)(b0 | (b1 << 8));
                        char sprev[160] = "";
                        if (fv->is_str) format_c_string_preview(w, sprev, sizeof(sprev));
                        pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                            "%s{\"name\":\"%s (%s%+d)\",\"value\":\"0x%0*X (%u)%s @%04X\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                            first ? "" : ",", fv->name, fv->is_sp ? "sp" : "ix", fv->offset, fv->size == 1 ? 2 : 4, w, w, sprev, addr, addr);
                    }
                    first = false;
                }
            }
        } else if (vref == 3) {
            const LineMap *lm = lookup_phys_line(cur_phys_pc);
            const char *cur_file = lm ? lm->file : "";
            int cur_mod = lm ? lm->mod_id : -1;

            static GlobItem gitems[512];
            int ng = 0;

            for (int i = 0; i < nsym && ng < 512; i++) {
                if (syms[i].is_const || !syms[i].is_data) continue;
                if (cur_mod >= 0 && syms[i].mod_id != cur_mod) continue;
                if (strncmp(syms[i].name, "__", 2) == 0 || strncmp(syms[i].name, "l_", 2) == 0 ||
                    strstr(syms[i].file, "l/sdcc/") != NULL) continue;
                uint16_t a16 = (uint16_t)(syms[i].addr_raw & 0xFFFF);
                uint32_t p24 = syms[i].phys24;
                bool is_ram = ((p24 >> 16) == 0xC0 && a16 >= 0xEF80 && a16 < 0xFBD0) ||
                              ((p24 >> 16) >= 0xF0 && a16 >= 0x0100);
                if (!is_ram) continue;

                GlobItem *gi = &gitems[ng++];
                gi->same_file = (cur_file[0] && strcmp(syms[i].file, cur_file) == 0);
                gi->p24 = p24;
                gi->a16 = a16;

                const char *raw_name = (syms[i].name[0] == '_') ? syms[i].name + 1 : syms[i].name;
                snprintf(gi->raw, sizeof(gi->raw), "%s", raw_name);
                snprintf(gi->disp, sizeof(gi->disp), "%s", raw_name);

                char *last_u = strrchr(gi->disp, '_');
                if (last_u && isdigit((unsigned char)last_u[1])) {
                    *last_u = 0;
                    char *prev_u = strrchr(gi->disp, '_');
                    if (prev_u && isdigit((unsigned char)prev_u[1])) {
                        *prev_u = 0;
                        char *var_u = strrchr(gi->disp, '_');
                        if (var_u && var_u > gi->disp) {
                            *var_u = 0;
                            char clean_static[128];
                            snprintf(clean_static, sizeof(clean_static), "%s [%s]", var_u + 1, gi->disp);
                            snprintf(gi->disp, sizeof(gi->disp), "%s", clean_static);
                        }
                    }
                }
            }

            if (ng > 1) qsort(gitems, (size_t)ng, sizeof(GlobItem), cmp_glob_items);

            for (int k = 0; k < ng; k++) {
                GlobItem *gi = &gitems[k];
                uint8_t tmp[2] = {0};
                gdb_read_block(gi->p24, tmp, 2);
                uint8_t b0 = tmp[0], b1 = tmp[1];
                uint16_t w = (uint16_t)(b0 | (b1 << 8));
                char sprev[160] = "";
                format_phys_string_preview(gi->p24, sprev, sizeof(sprev));

                if (sprev[0]) {
                    pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                            "%s{\"name\":\"%s\",\"evaluateName\":\"%s\",\"value\":\"%s (@p:%06X)\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                                            first ? "" : ",", gi->disp, gi->raw, sprev + 1, gi->p24, gi->p24);
                } else {
                    pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                            "%s{\"name\":\"%s\",\"evaluateName\":\"%s\",\"value\":\"0x%02X / 0x%04X (%u) @p:%06X\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                                            first ? "" : ",", gi->disp, gi->raw, b0, w, w, gi->p24, gi->p24);
                }
                first = false;
                if (pos + 256 >= sizeof(body)) break;
            }
        }
        snprintf(body + pos, sizeof(body) - pos, "]}");
        dap_send_response(req_seq, cmd, true, body);
        return;
    }
    if (strcmp(cmd, "continue") == 0) {
        if (bps_dirty) sync_all_breakpoints();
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
                if (bps_dirty) sync_all_breakpoints();
                dap_send_event("stopped", "{\"reason\":\"step\",\"threadId\":1}");
            }
            return;
        }

        char start_file[256];
        snprintf(start_file, sizeof(start_file), "%s", lm->file);
        int start_line = lm->line;
        int start_mod = lm->mod_id;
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
            if (cur) {
                if (!is_over && (cur->mod_id != start_mod || ends_with(cur->file, ".asm"))) break;
                if (cur->mod_id == start_mod && (cur->line != start_line || strcmp(cur->file, start_file) != 0)) break;
            }
        }
        step_start_line = 0;
        if (bps_dirty) sync_all_breakpoints();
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
        uint8_t stk[32];
        int stk_len = gdb_read_block(cpu_to_phys24(sp), stk, 32);
        for (int off = 0; off + 1 < stk_len; off += 2) {
            uint16_t ret_pc = (uint16_t)(stk[off] | (stk[off + 1] << 8));
            if (ret_pc < 3) continue;
            int win = (ret_pc >> 14) & 3;
            uint8_t slot = (slots >> (win * 2)) & 3;
            uint8_t bank = banks[(is_sup ? 0 : 4) + win];
            uint32_t mapped_phys = ((uint32_t)slot << 22) | ((uint32_t)bank << 14) | (ret_pc & 0x3FFF);
            uint32_t cands[6] = {
                mapped_phys, 0xC00000u + ret_pc,
                ((ret_pc >> 14) == 1) ? (0xEC0000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC4000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xEC8000u + (ret_pc & 0x3FFF)) : 0,
                ((ret_pc >> 14) == 1) ? (0xECC000u + (ret_pc & 0x3FFF)) : 0
            };
            for (int c = 0; c < 6; c++) {
                uint32_t p = cands[c];
                if (p == 0 || !lookup_phys_line(p)) continue;
                uint8_t op[3] = {0};
                if (gdb_read_block(p - 3, op, 3) == 3) {
                    if (get_call_next_offset(op[0]) == 3 || get_call_next_offset(op[2]) == 1) {
                        target_ret_phys = p;
                        break;
                    }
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

    if (strcmp(cmd, "source") == 0) {
        uint8_t code[96];
        memset(code, 0, sizeof(code));
        uint32_t start_p = cur_phys_pc;
        uint16_t start_pc = z80_regs[11];
        gdb_read_block(start_p, code, 96);
        dasm_buf_ptr = code;
        dasm_base_pc = start_pc;
        dasm_buf_len = 96;
        char txt[4096];
        size_t tp = 0;
        int off = 0;
        while (off < 80 && tp + 128 < sizeof(txt)) {
            char mnem[64];
            int t1 = 0, t2 = 0;
            uint16_t a16 = (uint16_t)(start_pc + off);
            uint32_t p24 = start_p + (uint32_t)off;
            int ilen = z80ex_dasm(mnem, sizeof(mnem), 0, &t1, &t2, dap_dasm_read, a16, NULL);
            if (ilen <= 0) ilen = 1;
            const char *mark = (off == 0) ? ">>> " : "    ";
            char hex[24] = "";
            for (int k = 0; k < ilen && k < 4; k++) {
                char hb[4];
                snprintf(hb, sizeof(hb), "%02X ", code[off + k]);
                strcat(hex, hb);
            }
            tp += (size_t)snprintf(txt + tp, sizeof(txt) - tp,
                "%s%04X [p:%06X]: %-12s %s\n",
                mark, a16, p24, hex, mnem);
            off += ilen;
        }
        char esc[8192];
        size_t ep = 0;
        for (size_t i = 0; txt[i] && ep + 4 < sizeof(esc); i++) {
            if (txt[i] == '\n') { esc[ep++] = '\\'; esc[ep++] = 'n'; }
            else { esc[ep++] = txt[i]; }
        }
        esc[ep] = 0;
        char body[8400];
        snprintf(body, sizeof(body), "{\"content\":\"%s\",\"mimeType\":\"text/plain\"}", esc);
        dap_send_response(req_seq, cmd, true, body);
        return;
    }

    if (strcmp(cmd, "readMemory") == 0) {
        char mref[64] = "";
        int offset = 0, count = 256;
        json_obj_str(msg, "memoryReference", mref, sizeof(mref));
        json_obj_int(msg, "offset", &offset);
        json_obj_int(msg, "count", &count);
        if (count <= 0) count = 16;
        if (count > 1024) count = 1024;
        uint32_t base = (uint32_t)strtoul(mref, NULL, 0);
        uint32_t clean_base = base & 0x00FFFFFFu;
        int64_t target = (int64_t)clean_base + (int64_t)offset;
        int unreadable_prefix = 0;
        if (target < 0) {
            unreadable_prefix = (int)(-target);
            if (unreadable_prefix > count) unreadable_prefix = count;
            target = 0;
        }
        uint8_t mbuf[4096];
        if (count > 4096) count = 4096;
        memset(mbuf, 0, sizeof(mbuf));
        int to_read = count - unreadable_prefix;
        int got = 0;
        for (int off = 0; off < to_read; off += 512) {
            int chunk = (to_read - off > 512) ? 512 : (to_read - off);
            int r = gdb_read_block((uint32_t)(target + off) & 0x00FFFFFFu, mbuf + unreadable_prefix + off, chunk);
            if (r <= 0) break;
            got += r;
        }
        int total_bytes = unreadable_prefix + got;
        if (total_bytes <= 0) total_bytes = count;
        char b64[6000];
        base64_encode(mbuf, total_bytes, b64);
        char body[6400];
        int64_t resp_addr = (int64_t)clean_base + (int64_t)offset;
        if (resp_addr < 0) resp_addr = 0;
        snprintf(body, sizeof(body),
                 "{\"address\":\"0x%X\",\"unreadableBytes\":%d,\"data\":\"%s\"}",
                 (unsigned int)resp_addr, unreadable_prefix, b64);
        dap_send_response(req_seq, cmd, true, body);
        return;
    }

    if (strcmp(cmd, "evaluate") == 0) {
        char expr[128] = "";
        json_obj_str(msg, "expression", expr, sizeof(expr));
        if (strncmp(expr, "hist", 4) == 0 && (expr[4] == 0 || expr[4] == ' ')) {
            char hex_cmd[128] = "qRcmd,";
            size_t hp = 6;
            for (size_t i = 0; expr[i] && hp + 3 < sizeof(hex_cmd); i++) {
                snprintf(hex_cmd + hp, sizeof(hex_cmd) - hp, "%02X", (unsigned char)expr[i]);
                hp += 2;
            }
            char resp[16384];
            if (gdb_cmd(hex_cmd, resp, sizeof(resp)) && strcmp(resp, "OK") != 0) {
                char out[8192], esc[16384];
                size_t op = 0;
                for (size_t i = 0; resp[i] && resp[i+1] && op + 1 < sizeof(out); i += 2) {
                    out[op++] = (char)((hexval(resp[i]) << 4) | hexval(resp[i+1]));
                }
                out[op] = 0;
                size_t ep = 0;
                for (size_t i = 0; out[i] && ep + 4 < sizeof(esc); i++) {
                    if (out[i] == '\n') { esc[ep++] = '\\'; esc[ep++] = 'n'; }
                    else if (out[i] == '"') { esc[ep++] = '\\'; esc[ep++] = '"'; }
                    else { esc[ep++] = out[i]; }
                }
                esc[ep] = 0;
                char ev[16600];
                snprintf(ev, sizeof(ev), "{\"category\":\"console\",\"output\":\"%s\"}", esc);
                dap_send_event("output", ev);
            }
            dap_send_response(req_seq, cmd, true, "{\"result\":\"Execution history printed above\",\"variablesReference\":0}");
            return;
        }
        if (target_running) {
            dap_send_response(req_seq, cmd, false, "{\"message\":\"Target running\"}");
            return;
        }
        const FuncFrame *fr = lookup_phys_frame(cur_phys_pc);
        if (fr) {
            for (int v = 0; v < fr->nvars; v++) {
                if (strcmp(fr->vars[v].name, expr) == 0) {
                    char body[256];
                    if (fr->vars[v].is_reg) {
                        uint32_t rv = eval_reg_value(fr->vars[v].reg);
                        snprintf(body, sizeof(body), "{\"result\":\"0x%X (%u) [reg %s]\",\"variablesReference\":0}",
                                 rv, rv, fr->vars[v].reg);
                    } else {
                        uint16_t base = fr->vars[v].is_sp ? z80_regs[10] : z80_regs[8];
                        uint16_t addr = (uint16_t)(base + fr->vars[v].offset);
                        uint8_t b[2] = {0};
                        gdb_read_block(cpu_to_phys24(addr), b, 2);
                        uint16_t w = (uint16_t)(b[0] | (b[1] << 8));
                        snprintf(body, sizeof(body), "{\"result\":\"0x%04X (%u) [%s%+d @%04X]\",\"variablesReference\":0}",
                                 w, w, fr->vars[v].is_sp ? "sp" : "ix", fr->vars[v].offset, addr);
                    }
                    dap_send_response(req_seq, cmd, true, body);
                    return;
                }
            }
        }
        const LineMap *elm = lookup_phys_line(cur_phys_pc);
        int cur_mod = elm ? elm->mod_id : -1;
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < nsym; i++) {
                if (pass == 0 && cur_mod >= 0 && syms[i].mod_id != cur_mod) continue;
                const char *sn = (syms[i].name[0] == '_') ? syms[i].name + 1 : syms[i].name;
                bool match = (strcmp(syms[i].name, expr) == 0 || strcmp(sn, expr) == 0);
                if (!match) {
                    char pat[128];
                    snprintf(pat, sizeof(pat), "_%s_", expr);
                    if (strstr(sn, pat) != NULL) match = true;
                }
                if (match) {
                    char body[512];
                    if (syms[i].is_const) {
                        snprintf(body, sizeof(body), "{\"result\":\"0x%X (%u)\",\"variablesReference\":0}",
                                 syms[i].addr_raw, syms[i].addr_raw);
                    } else {
                        uint8_t b[2] = {0};
                        gdb_read_block(syms[i].phys24, b, 2);
                        char sprev[160] = "";
                        format_phys_string_preview(syms[i].phys24, sprev, sizeof(sprev));
                        if (sprev[0]) {
                            snprintf(body, sizeof(body),
                                     "{\"result\":\"%s (@p:%06X)\",\"variablesReference\":0}",
                                     sprev + 1, syms[i].phys24);
                        } else {
                            snprintf(body, sizeof(body),
                                     "{\"result\":\"0x%02X / 0x%04X (%u) @p:%06X\",\"variablesReference\":0}",
                                     b[0], (uint16_t)(b[0] | (b[1] << 8)), (uint16_t)(b[0] | (b[1] << 8)), syms[i].phys24);
                        }
                    }
                    dap_send_response(req_seq, cmd, true, body);
                    return;
                }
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
        bool stdin_buffered = (stdin->_IO_read_ptr < stdin->_IO_read_end);
        if (!stdin_buffered) {
            FD_SET(STDIN_FILENO, &rfds);
            int maxfd = STDIN_FILENO;
            if (gdb_sock >= 0 && target_running) {
                FD_SET(gdb_sock, &rfds);
                if (gdb_sock > maxfd) maxfd = gdb_sock;
            }
            if (select(maxfd + 1, &rfds, NULL, NULL, NULL) <= 0) continue;
        }

        if (!stdin_buffered && gdb_sock >= 0 && target_running && FD_ISSET(gdb_sock, &rfds)) {
            char resp[256];
            if (gdb_recv_packet(resp, sizeof(resp), 200) > 0 && (resp[0] == 'T' || resp[0] == 'S')) {
                target_running = false;
                bool was_temp = (temp_step_bp != 0);
                if (was_temp || bps_dirty) {
                    temp_step_bp = 0;
                    sync_all_breakpoints();
                }
                gdb_refresh_state();
                if (was_temp && step_start_line > 0) {
                    for (int guard = 0; guard < 64; guard++) {
                        const LineMap *cur = lookup_phys_line(cur_phys_pc);
                        if (!cur || cur->line != step_start_line || strcmp(cur->file, step_start_file) != 0) break;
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

        if (stdin_buffered || FD_ISSET(STDIN_FILENO, &rfds)) {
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
