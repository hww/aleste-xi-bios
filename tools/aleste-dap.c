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
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_SYMS   32768
#define MAX_LINES  131072
#define MAX_FRAMES 2048
#define MAX_BPS    256

typedef struct {
    char name[128];
    char file[256];
    int line;
    uint32_t addr_raw;
    uint32_t phys24;
    int is_const;
    int mod_id;
} SymInfo;

typedef struct {
    char file[256];
    int line;
    uint32_t phys24;
    int mod_id;
} LineMap;

typedef struct {
    char func_name[64];
    char file[256];
    uint32_t start_phys;
    uint32_t end_phys;
    int mod_id;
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

static uint16_t z80_regs[12];
static uint16_t mmu_regs[7];
static uint32_t cur_phys_pc = 0xC00000;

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

static void make_abs_path(char *dst, size_t cap, const char *rel) {
    fix_win_path(workspace_root);
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", rel);
    fix_win_path(tmp);
    if (tmp[0] == '/') snprintf(dst, cap, "%s", tmp);
    else snprintf(dst, cap, "%s/%s", workspace_root, tmp);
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
    *out = atoi(p + strlen(pat));
    return true;
}

static bool json_obj_u32(const char *obj, const char *key, uint32_t *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "%c%s%c:", 34, key, 34);
    const char *p = strstr(obj, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == 34) p++;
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

static void load_dbg_json(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    nsym = nlmap = nframes = 0;

    enum { SEC_NONE, SEC_LINES, SEC_SYMS, SEC_FRAMES } sec = SEC_NONE;
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "\"lines\"")) { sec = SEC_LINES; continue; }
        if (strstr(line, "\"symbols\"")) { sec = SEC_SYMS; continue; }
        if (strstr(line, "\"frames\"")) { sec = SEC_FRAMES; continue; }
        if (line[0] == ' ' && line[2] == ']') { sec = SEC_NONE; continue; }

        const char *obj = strchr(line, '{');
        if (!obj) continue;

        if (sec == SEC_LINES && nlmap < MAX_LINES) {
            LineMap *lm = &lmap[nlmap];
            if (json_obj_str(obj, "f", lm->file, sizeof(lm->file)) &&
                json_obj_int(obj, "l", &lm->line) &&
                json_obj_u32(obj, "p", &lm->phys24)) {
                json_obj_int(obj, "m", &lm->mod_id);
                nlmap++;
            }
        } else if (sec == SEC_SYMS && nsym < MAX_SYMS) {
            SymInfo *s = &syms[nsym];
            if (json_obj_str(obj, "n", s->name, sizeof(s->name)) &&
                json_obj_u32(obj, "p", &s->phys24)) {
                json_obj_int(obj, "m", &s->mod_id);
                json_obj_str(obj, "f", s->file, sizeof(s->file));
                json_obj_int(obj, "l", &s->line);
                json_obj_u32(obj, "r", &s->addr_raw);
                json_obj_int(obj, "c", &s->is_const);
                nsym++;
            }
        } else if (sec == SEC_FRAMES && nframes < MAX_FRAMES) {
            FuncFrame *fr = &frames[nframes];
            if (json_obj_str(obj, "fn", fr->func_name, sizeof(fr->func_name)) &&
                json_obj_u32(obj, "s", &fr->start_phys) &&
                json_obj_u32(obj, "e", &fr->end_phys)) {
                json_obj_int(obj, "m", &fr->mod_id);
                json_obj_str(obj, "f", fr->file, sizeof(fr->file));
                nframes++;
            }
        }
    }
    fclose(f);
}

static uint32_t lookup_line_phys(const char *file, int req_line, int *actual_line) {
    char rel[256];
    norm_rel_path(rel, sizeof(rel), file);
    if (!rel[0]) return 0;

    int best_line = 0;
    uint32_t best_phys = 0;
    for (int i = 0; i < nlmap; i++) {
        if (strcmp(lmap[i].file, rel) != 0) continue;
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
        if (lmap[i].phys24 == phys) return &lmap[i];
        if (lmap[i].phys24 < phys && (phys - lmap[i].phys24) < 64) {
            uint32_t diff = phys - lmap[i].phys24;
            if (!best || diff < best_diff) {
                best = &lmap[i];
                best_diff = diff;
            }
        }
    }
    return best;
}

static const FuncFrame *lookup_phys_frame(uint32_t phys) {
    for (int i = 0; i < nframes; i++) {
        if (phys >= frames[i].start_phys && phys <= frames[i].end_phys) return &frames[i];
    }
    return NULL;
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
    while (1) {
        if (timeout_ms >= 0) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(gdb_sock, &rfds);
            struct timeval tv = {timeout_ms / 1000, (timeout_ms % 1000) * 1000};
            int r = select(gdb_sock + 1, &rfds, NULL, NULL, &tv);
            if (r <= 0) return r;
        }
        char ch;
        ssize_t n = recv(gdb_sock, &ch, 1, 0);
        if (n <= 0) return -1;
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
        if (buf[0] == 'O' && buf[1] != 'K') continue; // пропускаем консольный вывод O<hex>
        if (buf[0] == 'E' && isxdigit((unsigned char)buf[1])) return false;
        return true;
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

static void sync_all_breakpoints(void) {
    if (target_running || gdb_sock < 0) { bps_dirty = true; return; }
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

static uint8_t gdb_read_phys_byte(uint32_t phys) {
    char cmd[64], resp[32];
    snprintf(cmd, sizeof(cmd), "m%x,1", phys + 0x10000u);
    if (gdb_cmd(cmd, resp, sizeof(resp)) && strlen(resp) >= 2) {
        return (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
    }
    return 0xFF;
}

static uint32_t get_call_next_offset(uint8_t op) {
    if (op == 0xCD || op == 0xC4 || op == 0xCC || op == 0xD4 ||
        op == 0xDC || op == 0xE4 || op == 0xEC || op == 0xF4 || op == 0xFC) return 3;
    if ((op & 0xC7) == 0xC7) return 1;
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
        json_obj_str(msg, "dbgJson", dbg_json_cfg, sizeof(dbg_json_cfg));
        json_obj_str(msg, "host", gdb_host, sizeof(gdb_host));
        json_obj_int(msg, "port", &gdb_port);

        char abs_json[512];
        make_abs_path(abs_json, sizeof(abs_json), dbg_json_cfg);
        load_dbg_json(abs_json);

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
        dap_send_response(req_seq, cmd, true, NULL);
        return;
    }

    if (strcmp(cmd, "setBreakpoints") == 0) {
        char path[512] = "", rel[256] = "";
        json_obj_str(msg, "path", path, sizeof(path));
        norm_rel_path(rel, sizeof(rel), path);

        int kept = 0;
        for (int i = 0; i < n_active_bps; i++) {
            if (strcmp(active_bps[i].file, rel) != 0) active_bps[kept++] = active_bps[i];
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
                    jpos += (size_t)snprintf(bps_json + jpos, sizeof(bps_json) - jpos,
                                             "%s{\"verified\":true,\"line\":%d}", first ? "" : ",", act_line);
                } else {
                    jpos += (size_t)snprintf(bps_json + jpos, sizeof(bps_json) - jpos,
                                             "%s{\"verified\":false,\"line\":%d}", first ? "" : ",", req_line);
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
        const FuncFrame *fr0 = lookup_phys_frame(cur_phys_pc);
        const char *fn0 = (fr0 && fr0->func_name[0]) ? fr0->func_name : "PC";

        char body[16384];
        size_t pos = (size_t)snprintf(body, sizeof(body), "{\"stackFrames\":[");
        if (lm) {
            char abs_src[512];
            make_abs_path(abs_src, sizeof(abs_src), lm->file);
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                     "{\"id\":1,\"name\":\"%s (%04X) [p:%06X]\",\"line\":%d,\"column\":1,"
                     "\"source\":{\"name\":\"%s\",\"path\":\"%s\"}}",
                     fn0, z80_regs[11], cur_phys_pc, lm->line, lm->file, abs_src);
        } else {
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                     "{\"id\":1,\"name\":\"%s (%04X) [p:%06X]\",\"line\":0,\"column\":0}",
                     fn0, z80_regs[11], cur_phys_pc);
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

        uint16_t sp = z80_regs[10];
        for (int off = 0; off < 128 && total_frames < 16 && pos + 512 < sizeof(body); off += 2) {
            uint16_t addr = (uint16_t)(sp + off);
            char mcmd[64], resp[32];
            snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)addr);
            if (!gdb_cmd(mcmd, resp, sizeof(resp)) || strlen(resp) < 4) continue;

            uint8_t lo = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
            uint8_t hi = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
            uint16_t ret_pc = (uint16_t)(lo | (hi << 8));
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
                uint8_t op3 = gdb_read_phys_byte(p - 3);
                uint8_t op1 = gdb_read_phys_byte(p - 1);
                if (get_call_next_offset(op3) == 3 || get_call_next_offset(op1) == 1) {
                    caller_phys = p;
                    break;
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
                          "{\"name\":\"Z80 Registers\",\"variablesReference\":1,\"expensive\":false},"
                          "{\"name\":\"IX Stack Frame\",\"variablesReference\":2,\"expensive\":false},"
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
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                    "{\"name\":\"PHYS_PC\",\"value\":\"0x%06X\",\"variablesReference\":0}", cur_phys_pc);
            const char *rnames[12] = {"AF","BC","DE","HL","AF'","BC'","DE'","HL'","IX","IY","SP","PC"};
            for (int i = 0; i < 12; i++) {
                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                        ",{\"name\":\"%s\",\"value\":\"0x%04X\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                                        rnames[i], z80_regs[i], z80_regs[i]);
            }
            pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                    ",{\"name\":\"MMU_SUPER\",\"value\":\"slots=0x%02X banks=[%02X %02X %02X %02X]\",\"variablesReference\":0}"
                                    ",{\"name\":\"MMU_USER\",\"value\":\"slots=0x%02X banks=[%02X %02X %02X %02X]\",\"variablesReference\":0}",
                                    mmu_regs[1] & 0xFF, mmu_regs[2] & 0xFF, mmu_regs[2] >> 8, mmu_regs[3] & 0xFF, mmu_regs[3] >> 8,
                                    mmu_regs[1] >> 8, mmu_regs[4] & 0xFF, mmu_regs[4] >> 8, mmu_regs[5] & 0xFF, mmu_regs[5] >> 8);
        } else if (vref == 2) {
            uint16_t ix = z80_regs[8];
            int offs[] = {4, 6, 8, -1, -2, -3, -4, -5, -6, -8, -10};
            for (size_t k = 0; k < sizeof(offs) / sizeof(offs[0]); k++) {
                int d = offs[k];
                uint16_t addr = (uint16_t)(ix + d);
                char mcmd[64], resp[32];
                snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)addr);
                if (!gdb_cmd(mcmd, resp, sizeof(resp)) || strlen(resp) < 4) continue;
                uint8_t lo = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
                uint8_t hi = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
                uint16_t w = (uint16_t)(lo | (hi << 8));
                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                        "%s{\"name\":\"(ix%+d) [%04X]\",\"value\":\"0x%02X (word: 0x%04X / %u)\",\"variablesReference\":0}",
                                        first ? "" : ",", d, addr, lo, w, w);
                first = false;
            }
        } else if (vref == 3) {
            const LineMap *lm = lookup_phys_line(cur_phys_pc);
            const char *cur_file = lm ? lm->file : "";
            int cur_mod = lm ? lm->mod_id : -1;

            for (int i = 0; i < nsym; i++) {
                if (syms[i].is_const) continue;
                if (cur_mod >= 0 && syms[i].mod_id != cur_mod) continue;
                if (cur_file[0] && strcmp(syms[i].file, cur_file) != 0) continue;
                if (strncmp(syms[i].name, "___str_", 7) == 0 || strncmp(syms[i].name, "l_", 2) == 0) continue;

                uint16_t a16 = (uint16_t)(syms[i].addr_raw & 0xFFFF);
                uint32_t p24 = syms[i].phys24;
                bool is_ram = ((p24 >> 16) == 0xC0 && a16 >= 0xEF80 && a16 < 0xFBD0) ||
                              ((p24 >> 16) >= 0xF0 && a16 >= 0x0100);
                if (!is_ram) continue;

                const char *raw_name = (syms[i].name[0] == '_') ? syms[i].name + 1 : syms[i].name;
                uint8_t b0 = gdb_read_phys_byte(p24);
                uint8_t b1 = gdb_read_phys_byte(p24 + 1);
                uint16_t w = (uint16_t)(b0 | (b1 << 8));

                pos += (size_t)snprintf(body + pos, sizeof(body) - pos,
                                        "%s{\"name\":\"%s\",\"value\":\"0x%02X (word: 0x%04X / %u) @p:%06X\",\"variablesReference\":0,\"memoryReference\":\"0x%04X\"}",
                                        first ? "" : ",", raw_name, b0, w, w, p24, a16);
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
            if (cur && (cur->line != start_line || strcmp(cur->file, start_file) != 0)) break;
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
        for (int off = 0; off < 32; off += 2) {
            uint16_t addr = (uint16_t)(sp + off);
            char mcmd[64], resp[32];
            snprintf(mcmd, sizeof(mcmd), "m%x,2", (unsigned int)addr);
            if (!gdb_cmd(mcmd, resp, sizeof(resp)) || strlen(resp) < 4) continue;
            uint8_t lo = (uint8_t)((hexval(resp[0]) << 4) | hexval(resp[1]));
            uint8_t hi = (uint8_t)((hexval(resp[2]) << 4) | hexval(resp[3]));
            uint16_t ret_pc = (uint16_t)(lo | (hi << 8));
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
        json_obj_str(msg, "expression", expr, sizeof(expr));
        if (target_running) {
            dap_send_response(req_seq, cmd, false, "{\"message\":\"Target running\"}");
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
