// main_lx.cpp - alestelx: Aleste LX emulator (native mode)
// Shaeon (Carlos Palmero), for aleste-xi-bios (hww).
//
//   alestelx [options] boot.rom
//     -a image        disk in drive A (720 KB, MSX-DOS)
//     -b image        disk in drive B
//     --keyboard us|es US (default) or Spanish keyboard, like the
//                      Keyboard option in the OSD (--es = --keyboard es)
//     --scale N        window of 320N x 240N (3 by default)
//     --cmos file      clock RAM (520EX SETUP configuration);
//                      default: aleste.cmo next to boot.rom
//     --tape file      CDT / TZX tape (520EX/CPC mode)
//     --rom520 file    the 520EX ROM (AL512.BIN) if boot.rom does not
//                      include it; without the option, an AL512.BIN next
//                      to boot.rom is used
//     --cpc-mouse      CPC mice (Kempston, SYMBiFACE II, Multiplay)
//     --amx-mouse      AMX mouse via the joystick
//     --boot amstrad   when switching to 520EX (520EX command), SHIFT held
//                      2.5 s: SETUP starts in AMSTRAD mode (CPC BASIC)
//   Debugger (console in the terminal, see debugger.h):
//     --debug          start paused with the console
//     --sym file       symbols from a z88dk map file (repeatable)
//     --break addr     breakpoint (address, symbol or p:physical)
//     --gdb port       GDB remote protocol server (gdb-multiarch,
//                      DeZog): starts paused until GDB continues
//   Headless (tests, like the core test bench):
//     --headless --ms N          run the machine for N ms and exit
//     --type MS:text              type text at MS ms ('|' Enter, '~' Esc;
//                                 \t Tab, \b Backspace, \x Del, \u \d \l \r arrows,
//                                 \h Home, \e End, \C Ctrl+C, \\ backslash)
//     --shot file.ppm             screenshot at the end
//     --pcm file                  audio (stereo, 16-bit, 48 kHz)
//     --save-a file               image of drive A at the end
//     --cmd MS:command            debugger command at MS ms (r, t 50, d C000 ...)
//     --mouse MS:dx,dy,buttons    move the mouse (dy up; buttons 1 left, 2 right, 4 middle)
// Disks: drag a .dsk onto the window to insert it into drive A (with
// Shift, into drive B); Ctrl+F1 / Ctrl+F2 open the file dialog for A /
// B; Ctrl+Shift+F1 / F2 eject. What the machine writes is saved to the
// image file on change, on eject, on exit and every few seconds.
// Tape (520EX/CPC mode): --tape, drag a .cdt/.tzx or Ctrl+F3; Ctrl+F4
// rewinds, Ctrl+Shift+F3 ejects it. It plays with the motor on.
// Mouse: a click in the window (or Ctrl+F5) captures it for the machine;
// Ctrl+F5 releases it. --cpc-mouse (Kempston, SYMBiFACE II, Multiplay) and
// --amx-mouse, like the OSD options; the 520EX serial mouse is always
// present.
// Gamepads: the first one goes to matrix row 9 (520EX/CPC joystick):
// D-pad or left stick, A/Cross fire 1 and B/Circle fire 2.
// Keys in the window: PC keys go to the machine (also to the 520EX/CPC
// matrix, for games); F12 reset, Shift+F12 switch keyboard (applied at
// the next reset, like the OSD option), F11 fullscreen, Pause or
// Scroll Lock pause/resume (debugger).

#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "machine.h"
#include "debugger.h"
#include "gdbserver.h"
#include <thread>
#include <chrono>
#ifdef _WIN32
#define NOMINMAX                    // sin las macros min/max de windows.h (std::min, std::max)
#include <windows.h>
#include <commdlg.h>
#endif

static void print_help() {
    printf(
        "alestelx - Aleste LX emulator (native mode)\n"
        "Usage: alestelx [options] boot.rom\n"
        "\n"
        "  -a image           disk in drive A (720 KB, MSX-DOS)\n"
        "  -b image           disk in drive B\n"
        "  --keyboard us|es   US (default) or Spanish keyboard\n"
        "  --es               same as --keyboard es\n"
        "  --scale N          window of 320N x 240N (default 3)\n"
        "  --cmos file        clock RAM (520EX SETUP configuration);\n"
        "                     default: aleste.cmo next to boot.rom\n"
        "  --tape file        CDT / TZX tape (520EX/CPC mode)\n"
        "  --rom520 file      520EX ROM (AL512.BIN) if boot.rom does not\n"
        "                     include it; otherwise AL512.BIN next to boot.rom\n"
        "  --cpc-mouse        CPC mice (Kempston, SYMBiFACE II, Multiplay)\n"
        "  --amx-mouse        AMX mouse via joystick\n"
        "  --boot amstrad     on switching to 520EX (520EX command), SHIFT held\n"
        "                     2.5 s: SETUP starts in AMSTRAD mode (CPC BASIC)\n"
        "\n"
        "Debugger (terminal console, see debugger.h):\n"
        "  --debug            start paused with the console\n"
        "  --sym file         symbols from a z88dk map file (repeatable)\n"
        "  --break addr       breakpoint (address, symbol or p:physical)\n"
        "  --gdb port         GDB remote protocol server (gdb-multiarch,\n"
        "                     DeZog): starts paused until GDB continues\n"
        "\n"
        "Headless (tests, like the core test bench):\n"
        "  --headless         no window\n"
        "  --ms N             run the machine for N ms and exit\n"
        "  --type MS:text      type text at MS ms ('|' Enter, '~' Esc;\n"
        "                     \\t Tab, \\b Backspace, \\x Del, \\u \\d \\l \\r arrows,\n"
        "                     \\h Home, \\e End, \\C Ctrl+C, \\\\ backslash)\n"
        "  --shot file.ppm    screenshot at the end\n"
        "  --pcm file         audio (stereo, 16-bit, 48 kHz)\n"
        "  --save-a file      image of drive A at the end\n"
        "  --cmd MS:command   debugger command at MS ms (r, t 50, d C000 ...)\n"
        "  --mouse MS:dx,dy,buttons  move the mouse (dy up; buttons 1 left,\n"
        "                     2 right, 4 middle)\n"
        "\n"
        "Disks: drag a .dsk onto the window to insert it into drive A (with\n"
        "Shift, drive B); Ctrl+F1 / Ctrl+F2 open the file dialog for A / B;\n"
        "Ctrl+Shift+F1 / F2 eject. What the machine writes is saved to the\n"
        "image file on change, on eject, on exit and every few seconds.\n"
        "Tape (520EX/CPC mode): --tape, drag a .cdt/.tzx or Ctrl+F3; Ctrl+F4\n"
        "rewinds, Ctrl+Shift+F3 ejects. It plays with the motor on.\n"
        "Mouse: a click in the window (or Ctrl+F5) captures it for the machine;\n"
        "Ctrl+F5 releases it. --cpc-mouse (Kempston, SYMBiFACE II, Multiplay)\n"
        "and --amx-mouse, as in the OSD options; the 520EX serial mouse is\n"
        "always present.\n"
        "Gamepads: the first one goes to matrix row 9 (520EX/CPC joystick):\n"
        "D-pad or left stick, A/Cross fire 1 and B/Circle fire 2.\n"
        "Keys in the window: PC keys go to the machine (also to the 520EX/CPC\n"
        "matrix, for games); F12 reset, Shift+F12 switch keyboard (applied at\n"
        "the next reset, like the OSD option), F11 fullscreen, Pause or\n"
        "Scroll Lock pause/resume (debugger).\n"
        "  -h, --help         show this help and exit\n"
    );
}

// ---- Elegir una imagen de disco: el dialogo del sistema (Windows) o zenity
// (Linux, si esta instalado). Devuelve "" si se cancela.
static std::string choose_file(const char* title, bool tape);
static std::string choose_disk(const char* title) { return choose_file(title, false); }
static std::string choose_file(const char* title, bool tape) {
#ifdef _WIN32
    char file[MAX_PATH] = "";
    OPENFILENAMEA ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = tape ? "Tapes (*.cdt, *.tzx)\0*.cdt;*.CDT;*.tzx;*.TZX\0All files\0*.*\0"
                           : "Disk images (*.dsk)\0*.dsk;*.DSK\0All files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = sizeof(file);
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameA(&ofn) ? std::string(file) : std::string();
#else
    std::string cmd = std::string("zenity --file-selection --title='") + title +
                      (tape ? "' --file-filter='Tapes | *.cdt *.CDT *.tzx *.TZX'" : "' --file-filter='Disk images | *.dsk *.DSK'") +
                      " --file-filter='All files | *' 2>/dev/null";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return "";
    char buf[4096] = "";
    if (!fgets(buf, sizeof(buf), p)) buf[0] = 0;
    int rc = pclose(p);
    std::string f(buf);
    while (!f.empty() && (f.back() == '\n' || f.back() == '\r')) f.pop_back();
    if (rc != 0 && f.empty())
        fprintf(stderr, "No file dialog (install zenity), or drag the .dsk file into the window\n");
    return f;
#endif
}

#ifdef _WIN32
// En Windows, SDL puede dejar la entrada y la salida estandar fuera de la
// consola, y el depurador no recibe lo que se escribe hasta cerrar el
// emulador (lo encontro y arreglo Valery / hww). Se devuelven a la consola,
// pero solo las que no se han redirigido a proposito (tuberia o fichero), para
// que sigan valiendo las pruebas automaticas y "alestelx ... > log.txt".
static void console_stdio() {
    if (!GetConsoleWindow()) return;
    auto redirected = [](DWORD h) {
        DWORD t = GetFileType(GetStdHandle(h));
        return t == FILE_TYPE_PIPE || t == FILE_TYPE_DISK;
    };
    if (!redirected(STD_INPUT_HANDLE))  freopen("CONIN$", "r", stdin);
    if (!redirected(STD_OUTPUT_HANDLE)) freopen("CONOUT$", "w", stdout);
    if (!redirected(STD_ERROR_HANDLE))  freopen("CONOUT$", "w", stderr);
}
#endif

static std::string base_name(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

using lx::Machine;

// ---- SDL -> PS/2 (juego 2): codigo y si es extendida (E0)
struct Ps2 { uint8_t code; bool ext; };
static bool sdl_to_ps2(SDL_Scancode s, Ps2& o) {
    static const struct { SDL_Scancode s; uint8_t c; bool e; } t[] = {
        {SDL_SCANCODE_A,0x1C,0},{SDL_SCANCODE_B,0x32,0},{SDL_SCANCODE_C,0x21,0},{SDL_SCANCODE_D,0x23,0},
        {SDL_SCANCODE_E,0x24,0},{SDL_SCANCODE_F,0x2B,0},{SDL_SCANCODE_G,0x34,0},{SDL_SCANCODE_H,0x33,0},
        {SDL_SCANCODE_I,0x43,0},{SDL_SCANCODE_J,0x3B,0},{SDL_SCANCODE_K,0x42,0},{SDL_SCANCODE_L,0x4B,0},
        {SDL_SCANCODE_M,0x3A,0},{SDL_SCANCODE_N,0x31,0},{SDL_SCANCODE_O,0x44,0},{SDL_SCANCODE_P,0x4D,0},
        {SDL_SCANCODE_Q,0x15,0},{SDL_SCANCODE_R,0x2D,0},{SDL_SCANCODE_S,0x1B,0},{SDL_SCANCODE_T,0x2C,0},
        {SDL_SCANCODE_U,0x3C,0},{SDL_SCANCODE_V,0x2A,0},{SDL_SCANCODE_W,0x1D,0},{SDL_SCANCODE_X,0x22,0},
        {SDL_SCANCODE_Y,0x35,0},{SDL_SCANCODE_Z,0x1A,0},
        {SDL_SCANCODE_1,0x16,0},{SDL_SCANCODE_2,0x1E,0},{SDL_SCANCODE_3,0x26,0},{SDL_SCANCODE_4,0x25,0},
        {SDL_SCANCODE_5,0x2E,0},{SDL_SCANCODE_6,0x36,0},{SDL_SCANCODE_7,0x3D,0},{SDL_SCANCODE_8,0x3E,0},
        {SDL_SCANCODE_9,0x46,0},{SDL_SCANCODE_0,0x45,0},
        {SDL_SCANCODE_RETURN,0x5A,0},{SDL_SCANCODE_ESCAPE,0x76,0},{SDL_SCANCODE_BACKSPACE,0x66,0},
        {SDL_SCANCODE_TAB,0x0D,0},{SDL_SCANCODE_SPACE,0x29,0},{SDL_SCANCODE_MINUS,0x4E,0},
        {SDL_SCANCODE_EQUALS,0x55,0},{SDL_SCANCODE_LEFTBRACKET,0x54,0},{SDL_SCANCODE_RIGHTBRACKET,0x5B,0},
        {SDL_SCANCODE_BACKSLASH,0x5D,0},{SDL_SCANCODE_SEMICOLON,0x4C,0},{SDL_SCANCODE_APOSTROPHE,0x52,0},
        {SDL_SCANCODE_GRAVE,0x0E,0},{SDL_SCANCODE_COMMA,0x41,0},{SDL_SCANCODE_PERIOD,0x49,0},
        {SDL_SCANCODE_SLASH,0x4A,0},{SDL_SCANCODE_NONUSBACKSLASH,0x61,0},{SDL_SCANCODE_CAPSLOCK,0x58,0},
        {SDL_SCANCODE_LSHIFT,0x12,0},{SDL_SCANCODE_RSHIFT,0x59,0},{SDL_SCANCODE_LCTRL,0x14,0},
        {SDL_SCANCODE_RCTRL,0x14,1},{SDL_SCANCODE_LALT,0x11,0},{SDL_SCANCODE_RALT,0x11,1},
        {SDL_SCANCODE_F1,0x05,0},{SDL_SCANCODE_F2,0x06,0},{SDL_SCANCODE_F3,0x04,0},{SDL_SCANCODE_F4,0x0C,0},
        {SDL_SCANCODE_F5,0x03,0},{SDL_SCANCODE_F6,0x0B,0},{SDL_SCANCODE_F7,0x83,0},{SDL_SCANCODE_F8,0x0A,0},
        {SDL_SCANCODE_F9,0x01,0},{SDL_SCANCODE_F10,0x09,0},
        {SDL_SCANCODE_UP,0x75,1},{SDL_SCANCODE_DOWN,0x72,1},{SDL_SCANCODE_LEFT,0x6B,1},{SDL_SCANCODE_RIGHT,0x74,1},
        {SDL_SCANCODE_HOME,0x6C,1},{SDL_SCANCODE_END,0x69,1},{SDL_SCANCODE_PAGEUP,0x7D,1},
        {SDL_SCANCODE_PAGEDOWN,0x7A,1},{SDL_SCANCODE_INSERT,0x70,1},{SDL_SCANCODE_DELETE,0x71,1},
        {SDL_SCANCODE_KP_ENTER,0x5A,1},{SDL_SCANCODE_KP_DIVIDE,0x4A,1},{SDL_SCANCODE_KP_MULTIPLY,0x7C,0},
        {SDL_SCANCODE_KP_MINUS,0x7B,0},{SDL_SCANCODE_KP_PLUS,0x79,0},{SDL_SCANCODE_KP_PERIOD,0x71,0},
        {SDL_SCANCODE_KP_0,0x70,0},{SDL_SCANCODE_KP_1,0x69,0},{SDL_SCANCODE_KP_2,0x72,0},{SDL_SCANCODE_KP_3,0x7A,0},
        {SDL_SCANCODE_KP_4,0x6B,0},{SDL_SCANCODE_KP_5,0x73,0},{SDL_SCANCODE_KP_6,0x74,0},{SDL_SCANCODE_KP_7,0x6C,0},
        {SDL_SCANCODE_KP_8,0x75,0},{SDL_SCANCODE_KP_9,0x7D,0},
    };
    for (auto& e : t) if (e.s == s) { o = {e.c, e.e}; return true; }
    return false;
}

// ---- --type: \t Tab, \b retroceso, \x Supr, \u \d \l \r flechas, \h Inicio,
// \e Fin, \C Ctrl+C, \\ barra (los codigos 1-7 los traduce ascii_to_ps2)
static std::string type_escapes(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
        switch (s[++i]) {
        case 't': o += '\t'; break;   case 'b': o += '\b'; break;
        case 'u': o += '\1'; break;   case 'd': o += '\2'; break;
        case 'l': o += '\3'; break;   case 'r': o += '\4'; break;
        case 'h': o += '\5'; break;   case 'e': o += '\6'; break;
        case 'x': o += '\7'; break;   case 'C': o += '\x11'; break;
        default:  o += s[i];
        }
    }
    return o;
}

// ---- ASCII -> PS/2 con el teclado de EE. UU. (para --type)
static bool ascii_to_ps2(char ch, uint8_t& code, bool& shift, bool& ext) {
    // teclas especiales de --type (ver type_escapes): Tab, retroceso y las extendidas (E0)
    static const struct { char c; uint8_t k; bool e; } special[] = {
        {'\t',0x0D,0},{'\b',0x66,0},{1,0x75,1},{2,0x72,1},{3,0x6B,1},{4,0x74,1},{5,0x6C,1},{6,0x69,1},{7,0x71,1},
    };
    ext = false;
    for (auto& o : special) if (o.c == ch) { code = o.k; shift = false; ext = o.e; return true; }
    static const char* lower = "abcdefghijklmnopqrstuvwxyz";
    static const uint8_t letters[] = {0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,
                                      0x31,0x44,0x4D,0x15,0x2D,0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A};
    static const char* digits = "1234567890";
    static const uint8_t dcode[] = {0x16,0x1E,0x26,0x25,0x2E,0x36,0x3D,0x3E,0x46,0x45};
    static const char* shd = "!@#$%^&*()";
    static const struct { char c; uint8_t k; bool s; } other[] = {
        {' ',0x29,0},{'|',0x5A,0},{'~',0x76,0},{'\n',0x5A,0},{'-',0x4E,0},{'_',0x4E,1},{'=',0x55,0},
        {'+',0x55,1},{'[',0x54,0},{']',0x5B,0},{';',0x4C,0},{':',0x4C,1},{'\'',0x52,0},{'"',0x52,1},
        {',',0x41,0},{'<',0x41,1},{'.',0x49,0},{'>',0x49,1},{'/',0x4A,0},{'?',0x4A,1},{'\\',0x5D,0},
        {'{',0x54,1},{'}',0x5B,1},
    };
    shift = false;
    if (ch >= 'A' && ch <= 'Z') { shift = true; ch = ch - 'A' + 'a'; }
    if (const char* p = strchr(lower, ch); p && ch) { code = letters[p - lower]; return true; }
    if (const char* p = strchr(digits, ch); p && ch) { code = dcode[p - digits]; return true; }
    if (const char* p = strchr(shd, ch); p && ch) { code = dcode[p - shd]; shift = true; return true; }
    for (auto& o : other) if (o.c == ch) { code = o.k; shift = o.s; return true; }
    return false;
}

// ---- Mandos -> fila 9 de la matriz: bit 0 arriba, 1 abajo, 2 izquierda,
// 3 derecha, 4 fuego 2, 5 fuego 1 (como kbd_520ex.sv)
static uint8_t read_joystick(SDL_GameController* gc, SDL_Joystick* js) {
    uint8_t j = 0;
    const int dz = 12000;
    if (gc) {
        int x = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -dz)    j |= 0x01;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > dz)   j |= 0x02;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || x < -dz)  j |= 0x04;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x > dz)  j |= 0x08;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B))                     j |= 0x10;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A))                     j |= 0x20;
    } else if (js) {
        int x = SDL_JoystickGetAxis(js, 0), y = SDL_JoystickGetAxis(js, 1);
        uint8_t hat = SDL_JoystickNumHats(js) ? SDL_JoystickGetHat(js, 0) : 0;
        if ((hat & SDL_HAT_UP) || y < -dz)    j |= 0x01;
        if ((hat & SDL_HAT_DOWN) || y > dz)   j |= 0x02;
        if ((hat & SDL_HAT_LEFT) || x < -dz)  j |= 0x04;
        if ((hat & SDL_HAT_RIGHT) || x > dz)  j |= 0x08;
        if (SDL_JoystickNumButtons(js) > 1 && SDL_JoystickGetButton(js, 1)) j |= 0x10;
        if (SDL_JoystickNumButtons(js) > 0 && SDL_JoystickGetButton(js, 0)) j |= 0x20;
    }
    return j;
}

struct TypeJob { double ms; std::string text; size_t pos = 0; int phase = 0; double next = 0; };

static void save_ppm(const Machine& m, const std::string& path) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    int w = m.fb_width(), h = m.fb_height();
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    const uint32_t* p = m.framebuffer();
    for (int i = 0; i < w * h; i++) {
        uint8_t rgb[3] = {(uint8_t)(p[i] >> 16), (uint8_t)(p[i] >> 8), (uint8_t)p[i]};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

#ifdef _WIN32
static WNDPROC orig_wndproc = nullptr;
static bool* p_quit = nullptr;

static LRESULT CALLBACK custom_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CLOSE || (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_CLOSE)) {
        if (p_quit) *p_quit = true;
        return 0;
    }
    return CallWindowProc(orig_wndproc, hwnd, msg, wp, lp);
}
#endif


int main(int argc, char** argv) {
    std::string rom, dska, dskb, shot, pcm, save_a, cmos, tapef, rom520, dbg_log;
    bool dbg_stderr = false, break_ldbb = false;
    bool cpc_mouse = false, amx_mouse = false;
    int gdb_port = 0;
    bool headless = false, es = false, debug = false, boot_amstrad = false;
    std::vector<std::string> syms, breaks;
    double run_ms = 0;
    int scale = 3;
    std::vector<TypeJob> jobs;
    std::vector<std::pair<double, std::string>> cmds;      // --cmd MS:orden (depurador, sin ventana)
    struct MouseJob { double ms; int dx, dy, b; bool done = false; };
    std::vector<MouseJob> mjobs;                            // --mouse MS:dx,dy,botones (sin ventana)
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "-a") dska = next();
        else if (a == "-h" || a == "--help") { print_help(); return 0; }
        else if (a == "-b") dskb = next();
        else if (a == "--es") es = true;
        else if (a == "--keyboard") { std::string k = next(); es = (k == "es" || k == "ES"); }
        else if (a == "--debug") debug = true;
        else if (a == "--dbg-log") dbg_log = next();
        else if (a == "--dbg-stderr") dbg_stderr = true;
        else if (a == "--break-ldbb") break_ldbb = true;
        else if (a == "--cmos") cmos = next();
        else if (a == "--tape") tapef = next();
        else if (a == "--rom520") rom520 = next();
        else if (a == "--gdb") gdb_port = atoi(next().c_str());
        else if (a == "--cpc-mouse") cpc_mouse = true;
        else if (a == "--amx-mouse") amx_mouse = true;
        else if (a == "--boot") { std::string b = next(); boot_amstrad = (b == "amstrad"); }
        else if (a == "--sym") syms.push_back(next());
        else if (a == "--break") breaks.push_back(next());
        else if (a == "--scale") scale = std::max(1, atoi(next().c_str()));
        else if (a == "--headless") headless = true;
        else if (a == "--ms") run_ms = atof(next().c_str());
        else if (a == "--shot") shot = next();
        else if (a == "--pcm") pcm = next();
        else if (a == "--save-a") save_a = next();
        else if (a == "--type") {
            std::string v = next();
            size_t c = v.find(':');
            if (c != std::string::npos) jobs.push_back({atof(v.substr(0, c).c_str()), type_escapes(v.substr(c + 1))});
        }
        else if (a == "--mouse") {
            MouseJob j{};
            if (sscanf(next().c_str(), "%lf:%d,%d,%d", &j.ms, &j.dx, &j.dy, &j.b) >= 3) mjobs.push_back(j);
        }
        else if (a == "--cmd") {
            std::string v = next();
            size_t c = v.find(':');
            if (c != std::string::npos) cmds.push_back({atof(v.substr(0, c).c_str()), v.substr(c + 1)});
        }
        else if (a[0] != '-') rom = a;
        else { fprintf(stderr, "Unknown option %s\n", a.c_str()); return 1; }
    }
    if (rom.empty()) {
        fprintf(stderr, "Usage: alestelx [-a disk] [-b disk] [--keyboard us|es] [--debug] [--sym file.map]\n"
                        "                [--break addr] [--headless --ms N --type MS:text --shot file.ppm] boot.rom\n");
        return 1;
    }

    static Machine m;
    if (!m.load_boot_rom(rom)) { fprintf(stderr, "Cannot load %s\n", rom.c_str()); return 1; }
    // La ROM del 520EX: --rom520, o un AL512.BIN junto a boot.rom si esta no
    // la trae (boot.rom = LX.ROM sola, como en los paquetes de GitHub)
    if (!rom520.empty()) {
        if (!m.load_rom520(rom520)) { fprintf(stderr, "Cannot load %s\n", rom520.c_str()); return 1; }
    } else if (!m.has_rom520) {
        std::string dir = rom.substr(0, rom.find_last_of("/\\") == std::string::npos ? 0 : rom.find_last_of("/\\") + 1);
        for (const char* nm : {"AL512.BIN", "al512.bin", "Al512.bin"})
            if (m.load_rom520(dir + nm)) { printf("520EX ROM: %s%s\n", dir.c_str(), nm); break; }
    }
    if (!dska.empty() && !m.fdc.mount(0, dska)) fprintf(stderr, "Cannot mount %s\n", dska.c_str());
    if (!dskb.empty() && !m.fdc.mount(1, dskb)) fprintf(stderr, "Cannot mount %s\n", dskb.c_str());
    m.layout_es = es;
    // RAM del reloj (configuracion del SETUP del 520EX), como ALESTE.CMO
    if (cmos.empty()) {
        size_t sl = rom.find_last_of("/\\");
        cmos = (sl == std::string::npos ? std::string() : rom.substr(0, sl + 1)) + "aleste.cmo";
    }
    m.load_cmos(cmos);
    m.boot_shift = boot_amstrad;
    m.cpc_mouse = cpc_mouse;
    m.amx_mouse = amx_mouse;
    if (!tapef.empty() && !m.tape.load(tapef)) fprintf(stderr, "Cannot load tape %s\n", tapef.c_str());
    m.dbg_stderr = dbg_stderr;
    m.break_ldbb = break_ldbb;
    if (!dbg_log.empty()) m.dbg_fp = fopen(dbg_log.c_str(), "wb");
    m.reset();
    lx::Debugger dbg(m);
    for (auto& f : syms) dbg.load_symbols(f);
    for (auto& b : breaks) dbg.add_breakpoint(b);
    lx::GdbServer gdb(m, dbg);
    if (gdb_port && !gdb.listen(gdb_port)) { fprintf(stderr, "GDB: cannot listen on port %d\n", gdb_port); return 1; }
    if (gdb_port) dbg.set_paused(true);                          // como MAME -debug: espera a GDB

    FILE* pcmf = pcm.empty() ? nullptr : fopen(pcm.c_str(), "wb");

    // teclea los trabajos de --type (6 ms por pulsacion y otros tantos al soltar)
    auto do_typing = [&](double now_ms) {
        for (auto& j : jobs) {
            if (now_ms < j.ms || j.pos >= j.text.size() || now_ms < j.next) continue;
            uint8_t code; bool sh, ext;
            if (j.text[j.pos] == '\x11') {             // \C: Ctrl+C
                if (j.phase == 0) { m.key_event(0x14, true, false); m.key_event(0x21, true, false); j.phase = 1; }
                else { m.key_event(0x21, false, false); m.key_event(0x14, false, false); j.phase = 0; j.pos++; }
                j.next = now_ms + (m.legacy() ? 40 : 6);
                continue;
            }
            if (!ascii_to_ps2(j.text[j.pos], code, sh, ext)) { j.pos++; continue; }
            if (j.phase == 0) { if (sh) m.key_event(0x12, true, false); m.key_event(code, true, ext); j.phase = 1; }
            else { m.key_event(code, false, ext); if (sh) m.key_event(0x12, false, false); j.phase = 0; j.pos++; }
            j.next = now_ms + (m.legacy() ? 40 : 6);    // el CPC explora la matriz cada 20 ms
        }
    };

    if (headless && gdb_port) {
        // sin ventana con GDB: corre mientras GDB no la pare, hasta que la mate
        while (!gdb.kill_requested()) {
            // Poll GDB server; while paused, drain all incoming GDB commands immediately
            // without waiting 16.6ms VSync per packet.
            gdb.poll();
            if (dbg.paused()) {
                uint32_t spin_start = SDL_GetTicks();
                while (dbg.paused() && (SDL_GetTicks() - spin_start) < 15) {
                    if (!gdb.poll()) {
                        SDL_Delay(1);
                    }
                    if (gdb.kill_requested()) break;
                }
            }

            if (!m.run_frame()) break;
            m.audio().clear();
        }
        m.fdc.flush_all();
        return 0;
    }
    if (headless) {
        double ms = 0;
        while (ms < run_ms) {
            do_typing(ms);
            for (auto& c : cmds) if (c.first >= 0 && ms >= c.first) { dbg.run_command(c.second); c.first = -1; }
            for (auto& j : mjobs) if (!j.done && ms >= j.ms) { m.mouse_packet(j.dx, j.dy, (uint8_t)j.b); j.done = true; }
            if (!m.run_frame()) { fprintf(stderr, "Stopped: %s\n", m.stop_reason.c_str()); break; }
            if (m.break_hit) { dbg.run_command("hist 256"); break; }  // sin ventana: se para ahi
            ms += 1000.0 / 60.0;
            if (pcmf) fwrite(m.audio().data(), 2, m.audio().size(), pcmf);
            m.audio().clear();
        }
        m.render();
        if (!shot.empty()) save_ppm(m, shot);
        if (!save_a.empty()) m.fdc.save(0, save_a);
        m.fdc.flush_all();
        if (pcmf) fclose(pcmf);
        if (m.cmos_dirty) m.save_cmos(cmos);
        printf("cycles %llu, %.3f s\n", (unsigned long long)m.cycles, m.cycles / m.cpu_hz());
        if (m.legacy()) m.dump_legacy();
        return 0;
    }
#ifndef _WIN32
    setenv("SDL_VIDEODRIVER", "wayland", 0); // Использовать нативный Wayland в WSLg вместо XWayland
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
#ifdef _WIN32
    console_stdio();
#endif
#ifdef _WIN32
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d11");
#endif
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");
        SDL_Window* win = SDL_CreateWindow("Aleste LX", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       320 * scale, 240 * scale, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    // la imagen siempre a 4:3; su tamano cambia con el modo (LX o 520EX/CPC)
    SDL_Texture* tex = nullptr;
    int tex_w = 0, tex_h = 0;
    auto fit_texture = [&]() {
        if (tex && tex_w == m.fb_width() && tex_h == m.fb_height()) return;
        if (tex) SDL_DestroyTexture(tex);
        tex_w = m.fb_width(); tex_h = m.fb_height();
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, tex_w, tex_h);
        SDL_RenderSetLogicalSize(ren, tex_w, tex_w * 3 / 4);
    };
    fit_texture();
    SDL_AudioSpec want = {}, have = {};
    want.freq = lx::AUDIO_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    SDL_AudioDeviceID audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);

    SDL_GameController* gc = nullptr;
    SDL_Joystick* js = nullptr;
    auto open_pad = [&]() {
        if (gc || js) return;
        for (int i = 0; i < SDL_NumJoysticks(); i++) {
            if (SDL_IsGameController(i) && (gc = SDL_GameControllerOpen(i))) {
                printf("Joystick: %s\n", SDL_GameControllerName(gc)); return;
            }
            if ((js = SDL_JoystickOpen(i))) { printf("Joystick: %s\n", SDL_JoystickName(js)); return; }
        }
    };
    open_pad();
    bool quit = false, full = false, console = false, mouse_grab = false;
    uint8_t mouse_btn = 0;
    auto set_title = [&]() {
        auto dn = [&](int d) { return m.fdc.image(d).empty() ? std::string("-") : base_name(m.fdc.image(d)); };
        std::string t = std::string("Aleste LX - A: ") + dn(0) + "  B: " + dn(1);
        if (m.tape.loaded()) t += "  tape: " + base_name(m.tape.path()) + " " + std::to_string(m.tape.percent()) + "%";
        t += std::string(" - keyboard ") + (m.layout_es ? "ES" : "US");
        if (mouse_grab) t += " - mouse captured (Ctrl+F5 releases)";
        if (dbg.paused()) t += " - PAUSED (debugger in the terminal)";
        SDL_SetWindowTitle(win, t.c_str());
    };
    auto insert_tape = [&](const std::string& f) {
        if (f.empty()) return;
        if (m.tape.load(f)) printf("Tape: %s\n", f.c_str()); else printf("Cannot load tape %s\n", f.c_str());
        set_title();
    };
    auto set_grab = [&](bool g) { mouse_grab = g; SDL_SetRelativeMouseMode(g ? SDL_TRUE : SDL_FALSE); set_title(); };
    auto insert_disk = [&](int d, const std::string& f) {
        if (f.empty()) return;
        if (m.fdc.mount(d, f)) printf("Drive %c: %s\n", 'A' + d, f.c_str());
        else printf("Cannot mount %s\n", f.c_str());
        set_title();
    };
    dbg.disk_hook = [&](int d, const std::string& f) {
        if (f.empty()) { m.fdc.eject(d); printf("Drive %c: empty\n", 'A' + d); set_title(); }
        else insert_disk(d, f);
    };
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
    if (debug || !breaks.empty()) { dbg.start_console(); console = true; }
    if (debug) dbg.set_paused(true);
    set_title();
    bool was_paused = dbg.paused();
    double emu_ms = 0;
    uint32_t last_flush = SDL_GetTicks();
    int last_title_s = 0;
    uint64_t vblank_count = 0;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)) {
                quit = true;
            }
#ifdef _WIN32
            else if (e.type == SDL_SYSWMEVENT) { UINT msg = e.syswm.msg->msg.win.msg; WPARAM wp = e.syswm.msg->msg.win.wParam; if (msg == WM_NCLBUTTONDOWN) { set_grab(false); if (wp == HTCLOSE) quit = true; } else if (msg == WM_CLOSE || (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_CLOSE)) { quit = true; } }
#endif            
            if (quit) break; // Мгновенный выход без эмуляции кадра и ожидания VSync

            if (e.type == SDL_WINDOWEVENT) {
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    set_grab(false);
                    mouse_btn = 0;
                }
            }

            else if (e.type == SDL_DROPFILE) {
                std::string f = e.drop.file;
                std::string ext = f.size() > 4 ? f.substr(f.size() - 4) : "";
                for (auto& c : ext) c = (char)tolower(c);
                if (ext == ".cdt" || ext == ".tzx") insert_tape(f);
                else insert_disk((SDL_GetModState() & KMOD_SHIFT) ? 1 : 0, f);
                SDL_free(e.drop.file);
            }
            else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
                if (!mouse_grab) { if (e.type == SDL_MOUSEBUTTONDOWN) { bool in_client = true;
#ifdef _WIN32
POINT pt; RECT rc; HWND hwnd = GetActiveWindow(); if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt) && GetClientRect(hwnd, &rc)) in_client = PtInRect(&rc, pt);
#endif
 if (in_client) set_grab(true); } continue; }
                uint8_t b = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 :
                            e.button.button == SDL_BUTTON_MIDDLE ? 4 : 0;
                if (e.type == SDL_MOUSEBUTTONDOWN) mouse_btn |= b; else mouse_btn &= ~b;
                m.mouse_packet(0, 0, mouse_btn);
            }
            else if (e.type == SDL_MOUSEMOTION && mouse_grab) {
                m.mouse_packet(e.motion.xrel, -e.motion.yrel, mouse_btn);   // PS/2: Y hacia arriba
            }
            else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_JOYDEVICEADDED) open_pad();
            else if (e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEREMOVED) {
                if (gc) { SDL_GameControllerClose(gc); gc = nullptr; }
                if (js) { SDL_JoystickClose(js); js = nullptr; }
                open_pad();
            }
            else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
                bool down = e.type == SDL_KEYDOWN;
                if (e.key.keysym.scancode == SDL_SCANCODE_F12) {
                    if (down && (SDL_GetModState() & KMOD_SHIFT)) {
                        m.layout_es = !m.layout_es;
                        printf("Keyboard: %s (applies at the next reset, F12)\n", m.layout_es ? "Spanish" : "US");
                        set_title();
                    } else if (down) m.reset();
                    continue;
                }
                // Эмуляторные хоткеи перенесены на Ctrl+Alt+F1..F5, чтобы Ctrl+F1..F8 уходили в Aleste LX
                bool ctrl_alt = (SDL_GetModState() & KMOD_CTRL) && (SDL_GetModState() & KMOD_SHIFT);
                if (ctrl_alt && e.key.keysym.scancode == SDL_SCANCODE_F5) {
                    if (down) set_grab(!mouse_grab);
                    continue;
                }
                if (ctrl_alt && e.key.keysym.scancode == SDL_SCANCODE_F3) {
                    if (down) {
                        if (SDL_GetModState() & KMOD_SHIFT) { m.tape.eject(); printf("Tape removed\n"); set_title(); }
                        else insert_tape(choose_file("Tape (CDT / TZX)", true));
                    }
                    continue;
                }
                if (ctrl_alt && e.key.keysym.scancode == SDL_SCANCODE_F4) {
                    if (down) { m.tape.rewind(); printf("Tape rewound\n"); set_title(); }
                    continue;
                }
                if (ctrl_alt &&
                    (e.key.keysym.scancode == SDL_SCANCODE_F1 || e.key.keysym.scancode == SDL_SCANCODE_F2)) {
                    int d = e.key.keysym.scancode == SDL_SCANCODE_F2;
                    if (down) {
                        if (SDL_GetModState() & KMOD_SHIFT) { m.fdc.eject(d); printf("Drive %c: empty\n", 'A' + d); set_title(); }
                        else insert_disk(d, choose_disk(d ? "Disk for drive B:" : "Disk for drive A:"));
                    }
                    continue;
                }
                // Alt+1..8 синтезирует Ctrl+F1..F8 для переключения экранов Screen Manager без перехвата ОС
                if ((SDL_GetModState() & KMOD_ALT) && !(SDL_GetModState() & KMOD_CTRL) &&
                    e.key.keysym.scancode >= SDL_SCANCODE_1 && e.key.keysym.scancode <= SDL_SCANCODE_8) {
                    static const uint8_t f_codes[8] = {0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A};
                    uint8_t fc = f_codes[e.key.keysym.scancode - SDL_SCANCODE_1];
                    if (e.key.repeat) continue;
                    if (down) {
                        m.key_event(0x14, true, false);
                        m.key_event(fc, true, false);
                    } else {
                        m.key_event(fc, false, false);
                        m.key_event(0x14, false, false);
                    }
                    continue;
                }
                if (e.key.keysym.scancode == SDL_SCANCODE_PAUSE || e.key.keysym.scancode == SDL_SCANCODE_SCROLLLOCK) {
                    if (down) {
                        if (!console) { dbg.start_console(); console = true; }
                        dbg.set_paused(!dbg.paused());
                    }
                    continue;
                }
                if (e.key.keysym.scancode == SDL_SCANCODE_F11) {
                    if (down) { full = !full; SDL_SetWindowFullscreen(win, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
                    continue;
                }
                if (e.key.repeat) continue;
                Ps2 k;
                if (sdl_to_ps2(e.key.keysym.scancode, k)) m.key_event(k.code, down, k.ext);
            }
        }
        m.joy = read_joystick(gc, js);
        if (console) dbg.poll();
        if (gdb_port) {
            gdb.poll();
            if (dbg.paused()) {
                uint32_t spin_start = SDL_GetTicks();
                while (dbg.paused() && (SDL_GetTicks() - spin_start) < 15) {
                    if (!gdb.poll()) {
                        SDL_Delay(1);
                    }
                    if (gdb.kill_requested()) break;
                }
            }
            if (gdb.kill_requested()) break;
        }
        if (dbg.quit_requested()) break;

        SDL_DisplayMode dm{};
        int disp_idx = SDL_GetWindowDisplayIndex(win);
        int mon_hz = (disp_idx >= 0 && SDL_GetCurrentDisplayMode(disp_idx, &dm) == 0 && dm.refresh_rate > 0) ? dm.refresh_rate : 60;
        int vsync_div = (mon_hz >= 90) ? ((mon_hz + 30) / 60) : 1;
        double emu_hz = (double)mon_hz / vsync_div;
        if (!dbg.paused() && (vblank_count % vsync_div == 0)) {
            do_typing(emu_ms);
            emu_ms += 1000.0 / emu_hz;
            if (run_ms > 0 && emu_ms >= run_ms) break;
            if (!m.run_frame()) {
                static bool told = false;
                if (!told) { fprintf(stderr, "Stopped: %s\n", m.stop_reason.c_str()); told = true; }
            }
            if (audio) {
                auto& a = m.audio();
                if (SDL_GetQueuedAudioSize(audio) < (uint32_t)lx::AUDIO_RATE * 2) SDL_QueueAudio(audio, a.data(), a.size() * 2);
                a.clear();
            } else m.audio().clear();
        }
        vblank_count++;

        if (dbg.paused() != was_paused) { was_paused = dbg.paused(); set_title(); }
        if (SDL_GetTicks() - last_flush > 3000) { m.fdc.flush_all(); last_flush = SDL_GetTicks(); }
        if (m.tape.loaded() && m.tape_motor() && (int)(SDL_GetTicks() / 1000) != last_title_s) {
            last_title_s = SDL_GetTicks() / 1000; set_title();      // posicion de la cinta
        }
        m.render();
        fit_texture();
        SDL_UpdateTexture(tex, nullptr, m.framebuffer(), tex_w * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
    }
    SDL_HideWindow(win); // Окно пропадает мгновенно

    if (!shot.empty()) { m.render(); save_ppm(m, shot); }
    if (audio) SDL_CloseAudioDevice(audio);
    m.fdc.flush_all();
    if (m.cmos_dirty) m.save_cmos(cmos);
    SDL_Quit();
    return 0;
}
