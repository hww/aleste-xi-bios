#include "z80ex_dasm.h"
// gdbserver.cpp - Servidor GDB RSP de alestelx (ver gdbserver.h)
// Shaeon (Carlos Palmero), para aleste-xi-bios (hww).
#include "gdbserver.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
static void sock_close(long long s) { closesocket((SOCKET)s); }
static void sock_nonblock(long long s) { u_long one = 1; ioctlsocket((SOCKET)s, FIONBIO, &one); }
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <fcntl.h>
static void sock_close(long long s) { close((int)s); }
static void sock_nonblock(long long s) { fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL) | O_NONBLOCK); }
#endif

namespace lx {

static const char* TARGET_XML =
    "<?xml version=\"1.0\"?><!DOCTYPE target SYSTEM \"gdb-target.dtd\">"
    "<target version=\"1.0\"><architecture>z80</architecture><feature name=\"mame.z80\">"
    "<reg name=\"af\" bitsize=\"16\" type=\"int\"/><reg name=\"bc\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"de\" bitsize=\"16\" type=\"int\"/><reg name=\"hl\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"af'\" bitsize=\"16\" type=\"int\"/><reg name=\"bc'\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"de'\" bitsize=\"16\" type=\"int\"/><reg name=\"hl'\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"ix\" bitsize=\"16\" type=\"int\"/><reg name=\"iy\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"sp\" bitsize=\"16\" type=\"data_ptr\"/><reg name=\"pc\" bitsize=\"16\" type=\"code_ptr\"/>"
    "<reg name=\"mmu_ctrl\" bitsize=\"16\" type=\"int\"/><reg name=\"mmu_slots\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"mmu_sb01\" bitsize=\"16\" type=\"int\"/><reg name=\"mmu_sb23\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"mmu_ub01\" bitsize=\"16\" type=\"int\"/><reg name=\"mmu_ub23\" bitsize=\"16\" type=\"int\"/>"
    "<reg name=\"mmu_gate\" bitsize=\"16\" type=\"int\"/>"
    "</feature></target>";

static const Z80_REG_T REGS[12] = {regAF, regBC, regDE, regHL, regAF_, regBC_, regDE_, regHL_,
                                   regIX, regIY, regSP, regPC};

GdbServer::~GdbServer() {
    if (client >= 0) sock_close(client);
    if (server >= 0) sock_close(server);
}

bool GdbServer::listen(int port) {
#ifdef _WIN32
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
#endif
    long long s = (long long)socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;
    int one = 1;
    setsockopt((int)s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof(one));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons((uint16_t)port);
    if (bind((int)s, (sockaddr*)&a, sizeof(a)) != 0 || ::listen((int)s, 1) != 0) { sock_close(s); return false; }
    sock_nonblock(s);
    server = s;
    printf("GDB server: listening on localhost:%d (target remote :%d)\n", port, port);
    return true;
}

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0; }
static std::string hex8(uint8_t v) { char b[3]; snprintf(b, sizeof(b), "%02x", v); return b; }

void GdbServer::send(const std::string& d) {
    if (client < 0) return;
    uint8_t cs = 0;
    for (char c : d) cs += (uint8_t)c;
    std::string p = "$" + d + "#" + hex8(cs);
    size_t off = 0;
    while (off < p.size()) {
        int n = (int)::send((int)client, p.data() + off, (int)(p.size() - off), 0);
        if (n > 0) off += n;
#ifdef _WIN32
        else if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
#else
        else if (n < 0 && errno == EAGAIN) continue;
#endif
        else break;
    }
}

void GdbServer::stop_reply(int sig) {
    uint16_t pc = reg(11), sp = reg(10);
    char b[64];
    snprintf(b, sizeof(b), "T%02x0b:%02x%02x;0a:%02x%02x;thread:01;",
             sig, pc & 0xFF, pc >> 8, sp & 0xFF, sp >> 8);
    send(b);
}



uint16_t GdbServer::reg(int n) {
    if (n < 12) return (uint16_t)z80ex_get_reg(m.cpu, REGS[n]);
    const uint8_t* b = m.banks();
    switch (n) {
    case 12: return (uint16_t)(((m.mmu_ctrl() & ~1u) | (m.is_supervisor() ? 1u : 0u)) | ((uint16_t)m.mmio_pg() << 8));
    case 13: return (uint16_t)(m.super_slots() | ((uint16_t)m.user_slots() << 8));
    case 14: return (uint16_t)(b[0] | ((uint16_t)b[1] << 8));
    case 15: return (uint16_t)(b[2] | ((uint16_t)b[3] << 8));
    case 16: return (uint16_t)(b[4] | ((uint16_t)b[5] << 8));
    case 17: return (uint16_t)(b[6] | ((uint16_t)b[7] << 8));
    case 18: return m.gate();
    default: return 0;
    }
}

void GdbServer::set_reg(int n, uint16_t v) {
    if (n < 12) z80ex_set_reg(m.cpu, REGS[n], v);
}

std::string GdbServer::read_regs() {
    std::string r;
    for (int i = 0; i < 19; i++) { uint16_t v = reg(i); r += hex8(v & 0xFF) + hex8(v >> 8); }
    return r;
}

uint8_t GdbServer::read_mem(uint32_t a) {
    return a < MEM_SIZE ? m.mem[a] : 0xFF;
}

void GdbServer::write_mem(uint32_t a, uint8_t v) {
    if (a < MEM_SIZE && a < 0xFF0000) m.mem[a] = v;
}

static bool is_z80_call_or_rst(uint8_t op, uint8_t op2, int& inst_len) {
    inst_len = 1;
    if (op == 0xCD) { inst_len = 3; return true; }          // CALL nn
    if ((op & 0xC7) == 0xC4) { inst_len = 3; return true; } // CALL cc, nn
    if ((op & 0xC7) == 0xC7) { inst_len = 1; return true; } // RST p
    if (op == 0xED && (op2 == 0xB0 || op2 == 0xB8 || op2 == 0xB1 || op2 == 0xB9 ||
                       op2 == 0xB2 || op2 == 0xBA || op2 == 0xB3 || op2 == 0xBB)) {
        inst_len = 2; // LDIR / LDDR / CPIR / CPDR / INIR / INDR / OTIR / OTDR
        return true;
    }
    return false;
}

void GdbServer::step_range(uint32_t start24, uint32_t end24, bool step_over) {
    int iff1 = z80ex_get_reg(m.cpu, regIFF1);
    const int max_steps = 200000;

    for (int i = 0; i < max_steps; i++) {
        uint16_t pc = (uint16_t)z80ex_get_reg(m.cpu, regPC);
        uint32_t phys = m.cpu_phys(pc);

        if (i > 0 && (phys < start24 || phys >= end24)) {
            break;
        }

        uint8_t op = m.peek(pc);
        uint8_t op2 = m.peek((uint16_t)(pc + 1));

        if (step_over) {
            int ilen = 1;
            if (is_z80_call_or_rst(op, op2, ilen)) {
                uint16_t ret_pc = (uint16_t)(pc + ilen);
                uint32_t ret_phys = m.cpu_phys(ret_pc);
                for (int j = 0; j < 500000; j++) {
                    uint16_t cur_pc = (uint16_t)z80ex_get_reg(m.cpu, regPC);
                    if (j > 0 && cur_pc == ret_pc && m.cpu_phys(cur_pc) == ret_phys) {
                        break;
                    }
                    dbg.step_quiet();
                    uint16_t next_pc = (uint16_t)z80ex_get_reg(m.cpu, regPC);
                    if (next_pc != ret_pc && !dbg.check(next_pc)) {
                        // check() returns true if breakpoint hit and sets pause=true
                    } else if (next_pc != ret_pc) {
                        return;
                    }
                }
                continue;
            }
        }

        // Mask interrupts during single-instruction C-line stepping unless EI/DI
        int cur_iff1 = z80ex_get_reg(m.cpu, regIFF1);
        if (cur_iff1 && op != 0xF3 && op != 0xFB) z80ex_set_reg(m.cpu, regIFF1, 0);
        dbg.step_quiet();
        if (cur_iff1 && op != 0xF3 && op != 0xFB) z80ex_set_reg(m.cpu, regIFF1, cur_iff1);

        uint16_t next_pc = (uint16_t)z80ex_get_reg(m.cpu, regPC);
        if (i > 0 && dbg.check(next_pc)) {
            return;
        }
    }
    (void)iff1;
}


bool GdbServer::poll() {
    if (server < 0) return false;
    bool did_work = false;
    if (client < 0) {
        long long c = (long long)accept((int)server, nullptr, nullptr);
        if (c < 0) return false;
        client = c;
        sock_nonblock(client);
        int one = 1;
        setsockopt((int)client, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
        in.clear(); running = false; no_ack = false;
        dbg.set_paused(true);
        printf("GDB: connected\n");
        did_work = true;
    }
    char buf[4096];
    for (;;) {
        int n = (int)recv((int)client, buf, sizeof(buf), 0);
        if (n > 0) { in.append(buf, n); did_work = true; continue; }
        if (n == 0) {
            printf("GDB: disconnected\n");
            sock_close(client); client = -1; running = false;
            dbg.set_paused(false);
            return true;
        }
        break;
    }
    size_t p;
    while ((p = in.find('\x03')) != std::string::npos && (in.find('$') == std::string::npos || p < in.find('$'))) {
        in.erase(p, 1);
        did_work = true;
        if (running) { dbg.set_paused(true); running = false; stop_reply(2); }
    }
    for (;;) {
        size_t s = in.find('$');
        if (s == std::string::npos) { in.clear(); break; }
        size_t e = in.find('#', s);
        if (e == std::string::npos || e + 2 >= in.size()) { in.erase(0, s); break; }
        std::string pkt = in.substr(s + 1, e - s - 1);
        in.erase(0, e + 3);
        if (!no_ack) ::send((int)client, "+", 1, 0);
        handle(pkt);
        did_work = true;
    }
    if (running && dbg.paused()) { running = false; stop_reply(5); did_work = true; }
    return did_work;
}

void GdbServer::handle(const std::string& p) {
    if (p.empty()) return;
    char c = p[0];
    fprintf(stderr, "GDB RX: %s\n", p.c_str());
    fflush(stderr);
    switch (c) {
    case '?': stop_reply(5); return;
    case 'g': send(read_regs()); return;
    case 'G':
        for (int i = 0; i < 12 && (size_t)(1 + i * 4 + 4) <= p.size(); i++) {
            const char* h = p.c_str() + 1 + i * 4;
            set_reg(i, (uint16_t)((hexv(h[0]) << 4 | hexv(h[1])) | (hexv(h[2]) << 12 | hexv(h[3]) << 8)));
        }
        send("OK"); return;
    case 'p': {
        int n = (int)strtol(p.c_str() + 1, nullptr, 16);
        if (n < 19) { uint16_t v = reg(n); send(hex8(v & 0xFF) + hex8(v >> 8)); }
        else send("0000");
        return;
    }
    case 'P': {
        int n = (int)strtol(p.c_str() + 1, nullptr, 16);
        size_t eq = p.find('=');
        if (n < 12 && eq != std::string::npos && p.size() >= eq + 5) {
            const char* h = p.c_str() + eq + 1;
            set_reg(n, (uint16_t)((hexv(h[0]) << 4 | hexv(h[1])) | (hexv(h[2]) << 12 | hexv(h[3]) << 8)));
        }
        send("OK"); return;
    }
    case 'm': {
        uint32_t a = (uint32_t)strtoul(p.c_str() + 1, nullptr, 16);
        size_t comma = p.find(',');
        uint32_t n = comma == std::string::npos ? 0 : (uint32_t)strtoul(p.c_str() + comma + 1, nullptr, 16);
        std::string r;
        for (uint32_t i = 0; i < n && i < 2048; i++) r += hex8(read_mem(a + i));
        send(r); return;
    }
    case 'M': {
        uint32_t a = (uint32_t)strtoul(p.c_str() + 1, nullptr, 16);
        size_t comma = p.find(','), colon = p.find(':');
        if (comma == std::string::npos || colon == std::string::npos) { send("E01"); return; }
        uint32_t n = (uint32_t)strtoul(p.c_str() + comma + 1, nullptr, 16);
        const char* h = p.c_str() + colon + 1;
        for (uint32_t i = 0; i < n && h[i * 2] && h[i * 2 + 1]; i++)
            write_mem(a + i, (uint8_t)(hexv(h[i * 2]) << 4 | hexv(h[i * 2 + 1])));
        send("OK"); return;
    }
    case 'c':
        if (p.size() > 1) set_reg(11, (uint16_t)strtoul(p.c_str() + 1, nullptr, 16));
        dbg.set_paused(false); running = true; return;
    case 's': {
        if (p.size() > 1) set_reg(11, (uint16_t)strtoul(p.c_str() + 1, nullptr, 16));
        uint16_t pc_before = reg(11);
        uint8_t op = m.peek(pc_before);
        int iff1 = z80ex_get_reg(m.cpu, regIFF1);
        if (iff1 && op != 0xF3 && op != 0xFB) z80ex_set_reg(m.cpu, regIFF1, 0);
        dbg.step_quiet();
        if (iff1 && op != 0xF3 && op != 0xFB) z80ex_set_reg(m.cpu, regIFF1, iff1);
        stop_reply(5);
        return;
    };
    case 'Z': case 'z': {
        int type = p[1] - '0';
        if (type != 0 && type != 1) { send(""); return; }          // solo de ejecucion
        uint32_t a = (uint32_t)strtoul(p.c_str() + 3, nullptr, 16);
        if (c == 'Z') dbg.add_bp((uint16_t)a); else dbg.remove_bp((uint16_t)a);
        send("OK"); return;
    }
    case 'D': send("OK"); dbg.set_paused(false); running = false;
              sock_close(client); client = -1; printf("GDB: detached\n"); return;
    case 'k': killed = true; return;
    case 'H': send("OK"); return;
    case 'T': send("OK"); return;
    case 'v':
        if (p == "vCont?") { send("vCont;c;C;s;S;t"); return; }
        if (p.rfind("vCont;c", 0) == 0 || p.rfind("vCont;C", 0) == 0) { dbg.set_paused(false); running = true; return; }
        if (p.rfind("vCont;s", 0) == 0 || p.rfind("vCont;S", 0) == 0) { dbg.step_quiet(); stop_reply(5); return; }
        if (p.rfind("vCont;t", 0) == 0) { dbg.set_paused(true); running = false; stop_reply(2); return; }
        if (p.rfind("vStepRange:", 0) == 0) {
            uint32_t start24 = 0, end24 = 0;
            int over = 0;
            if (sscanf(p.c_str() + 11, "%x,%x,%d", &start24, &end24, &over) >= 2) {
                step_range(start24, end24, over != 0);
                stop_reply(5);
            } else {
                send("E01");
            }
            return;
        }
        if (p.rfind("vKill", 0) == 0) { send("OK"); killed = true; return; }
        send(""); return;
    case 'q':
        if (p.rfind("qSupported", 0) == 0) { send("PacketSize=4000;qXfer:features:read+;swbreak+;QStartNoAckMode+"); return; }
        if (p.rfind("qXfer:features:read:target.xml:", 0) == 0) {
            size_t o = p.find(':', 31);
            unsigned long off = strtoul(p.c_str() + 31, nullptr, 16);
            unsigned long len = o == std::string::npos ? 4000 : strtoul(p.c_str() + p.find(',', 31) + 1, nullptr, 16);
            std::string x = TARGET_XML;
            if (off >= x.size()) { send("l"); return; }
            std::string part = x.substr(off, len);
            send((off + part.size() >= x.size() ? "l" : "m") + part);
            return;
        }
        if (p == "qAttached") { send("1"); return; }
        if (p == "qC") { send("QC1"); return; }
        if (p == "qfThreadInfo") { send("m1"); return; }
        if (p == "qsThreadInfo") { send("l"); return; }
        if (p == "qOffsets") { send("Text=0;Data=0;Bss=0"); return; }
        if (p == "qSymbol::") { send("OK"); return; }
        if (p.rfind("qRcmd,", 0) == 0) {                         // monitor <orden del depurador>
            std::string cmd;
            for (size_t i = 6; i + 1 < p.size(); i += 2) cmd += (char)(hexv(p[i]) << 4 | hexv(p[i + 1]));
            if (cmd.rfind("hist", 0) == 0) {
                int n = cmd.size() > 5 ? atoi(cmd.c_str() + 5) : 32;
                if (n <= 0) n = 32;
                if (n > 128) n = 128;
                n = std::min(n, dbg.hist_n);
                std::string out_txt, hex_out;
                for (int i = dbg.hist_n - n; i < dbg.hist_n; i++) {
                    char line[128], dis[64];
                    int t1 = 0, t2 = 0, idx = i & (Debugger::HIST_N - 1);
                    uint16_t hpc = dbg.hist_pc[idx];
                    uint32_t hph = dbg.hist_ph[idx];
                    struct { Machine* m; uint16_t pc; uint32_t ph; } pr{&m, hpc, hph};
                    auto rd = [](Z80EX_WORD a, void* ud) -> Z80EX_BYTE {
                        auto* p = (decltype(pr)*)ud;
                        uint32_t addr = p->ph + (uint16_t)(a - p->pc);
                        return addr < MEM_SIZE ? p->m->mem[addr] : 0xFF;
                    };
                    z80ex_dasm(dis, sizeof(dis), 0, &t1, &t2, rd, hpc, &pr);
                    snprintf(line, sizeof(line), "%04X [p:%06X] %-20s SP=%04X\n", hpc, hph, dis, dbg.hist_sp[idx]);
                    out_txt += line;
                }
                for (unsigned char ch : out_txt) hex_out += hex8(ch);
                send(hex_out.empty() ? "OK" : hex_out);
                return;
            }
            printf("GDB monitor: %s\n", cmd.c_str());
            dbg.run_command(cmd);
            fflush(stdout);
            send("OK");
            return;
        }
        send(""); return;
    case 'Q':
        if (p == "QStartNoAckMode") { send("OK"); no_ack = true; return; }
        send(""); return;
    default: send(""); return;
    }
}

} // namespace lx
