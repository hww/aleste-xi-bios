// debugger.h - Depurador de alestelx (consola en la terminal)
// Shaeon (Carlos Palmero), para aleste-xi-bios (hww). Usa el desensamblador
// de z80ex y lee los mapas de z88dk (.map) para los nombres, como el
// depurador de z80_emu de hww.
//
// Ordenes (en la terminal; la tecla Pausa o Bloq Despl de la ventana para y
// sigue):
//   c | g              continuar            p        parar
//   s [n]              n instrucciones      n        saltar CALL/RST/LDIR...
//   t [n]              traza de n instrucciones
//   r                  registros, MMU y PIC
//   d [dir] [n]        desensamblar         m [dir] [n]   memoria (CPU)
//   pm fisica [n]      memoria fisica (24 bits)
//   b dir|simbolo      punto de ruptura (logico)    b p:fisica  (fisico)
//   b pg:NN            al ejecutar cualquier cosa de la pagina fisica NN (16 KB)
//   bl                 lista                bc n | bc all  borrar
//   disk a|b fichero   cambiar el disco        eject a|b   expulsar
//   hist [n]           las ultimas n instrucciones ejecutadas, con su SP (hasta 262144)
//   sym fichero.map    cargar simbolos      q        salir
// Las direcciones van en hexadecimal (C000, 0xC000, $C000) o por simbolo.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <thread>
#include <functional>
#include "machine.h"

namespace lx {

class Debugger {
    friend class GdbServer;
public:
    explicit Debugger(Machine& m);
    ~Debugger();

    void start_console();                       // hilo que lee la terminal
    void poll();                                // ejecuta las ordenes pendientes
    bool paused() const { return pause; }
    void set_paused(bool p);
    bool quit_requested() const { return quit; }
    bool load_symbols(const std::string& path);
    bool add_breakpoint(const std::string& spec);
    bool check(uint16_t pc);                    // enganche de Machine::break_check
    void run_command(const std::string& line) { exec(line); }
    // para el servidor GDB
    void step_quiet();
    void add_bp(uint16_t a) { bps.insert(a); }
    void remove_bp(uint16_t a) { bps.erase(a); }
    // disk a|b fichero, eject a|b: lo hace el programa principal (fichero "" = expulsar)
    std::function<void(int, const std::string&)> disk_hook;
    void add_phys_bp(uint32_t phys) { pbps.insert(phys & 0xFFFFFF); }
    void remove_phys_bp(uint32_t phys) { pbps.erase(phys & 0xFFFFFF); }
    
private:
    Machine& m;
    bool pause = false, quit = false;
    std::set<uint16_t> bps;
    std::set<uint32_t> pbps;
    std::set<uint32_t> pgbps;                   // paginas fisicas de 16 KB
    int  temp_bp = -1;                          // para "n"
    uint16_t resume_pc = 0;                      // no parar en el mismo sitio al seguir
    bool resuming = false;
    static const int HIST_N = 1 << 18;                 // 262144 instrucciones (en el monton)
    std::vector<uint16_t> hist_pc = std::vector<uint16_t>(HIST_N);
    std::vector<uint16_t> hist_sp = std::vector<uint16_t>(HIST_N);
    std::vector<uint32_t> hist_ph = std::vector<uint32_t>(HIST_N);
    int      hist_n = 0;
    std::map<uint16_t, std::string> sym_by_addr;
    std::map<std::string, uint16_t> addr_by_sym;

    std::deque<std::string> queue;
    std::mutex qm;
    std::thread reader;

    void exec(const std::string& line);
    void prompt();
    bool parse_addr(const std::string& s, uint32_t& out);
    std::string label(uint16_t a) const;
    int  disasm(uint16_t a, std::string& text);
    void show_regs();
    void show_disasm(uint16_t a, int n);
    void dump(uint32_t a, int n, bool phys);
    void step_n(int n, bool trace);
    void step_over();
    void continue_run();
};

} // namespace lx
