// machine.h - Aleste LX (modo nativo) para el emulador
// Shaeon (Carlos Palmero), para aleste-xi-bios (hww).
//
// Emula el hardware tal como esta en el RTL del core AlesteLX_MiSTer:
// memoria fisica de 16 MB (la SDRAM), MMU nativa (puertos E0h-FFh), y los
// dispositivos de las paginas MMIO (puerto F1h = pagina; 00h-7Fh =
// FF0000 + pagina * 128 + puerto):
//   0  PIC (00-08), temporizador (40-46), reloj MC146818 (60 indice, 61 dato)
//   2  paleta (00-06) y CRTC (20 indice, 21 dato)
//   6  DMA / blitter            7  Magic Sound 2
//   8  teclado PS/2             9  disquetera uPD765 (00 estado, 01 datos, 02 motor)
// La CPU es z80ex. Reloj: 54 MHz / (divisor F3h + 1) = 18 MHz al arrancar.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <deque>
#include <functional>
#include <z80ex.h>
#include "fdc765.h"
#include "tape.h"
#include "gpu_mmio.h"

namespace lx {

constexpr uint32_t MEM_SIZE   = 16u << 20;
constexpr uint32_t ROM_BASE   = 0xC00000;   // LX.ROM (64 KB)
constexpr uint32_t OVL_BASE   = 0xEC0000;   // los overlays de la BIOS (LX.ROM, 2os 64 KB)
constexpr uint32_t ROM2_BASE  = 0x400000;   // lo que va detras (AL512.BIN)
constexpr int      AUDIO_RATE = 48000;
constexpr int      SCREEN_W   = 640;
constexpr int      SCREEN_H   = 400;        // 200 lineas dobladas
constexpr int      LEG_W      = 768;        // modo legacy: 48 us a 16 MHz
constexpr int      LEG_H      = 272;        // lineas 30-302 tras el VSYNC

struct PS2Event { uint8_t code; bool pressed; bool extended; };

class Machine {
public:
    Machine();
    ~Machine();

    bool load_boot_rom(const std::string& path);       // LX.ROM [+ AL512.BIN]
    bool load_rom520(const std::string& path);         // AL512.BIN aparte (en 400000)
    bool has_rom520 = false;                           // boot.rom traia la ROM del 520EX
    bool load_raw(const std::string& path, uint32_t phys);
    void reset();

    // Ejecuta hasta completar un cuadro de video (60 Hz). Devuelve false si
    // la CPU se ha parado (modo legacy no emulado todavia, etc.).
    bool run_frame();
    // Una instruccion (o la aceptacion de una interrupcion), con el tiempo de
    // los dispositivos; devuelve los ciclos
    int  step();
    // Depurador: se llama antes de cada instruccion; si devuelve true, la
    // ejecucion se para ahi (run_frame vuelve con break_hit = true)
    std::function<bool(uint16_t pc)> break_check;
    bool break_hit = false;
    bool break_ldbb = false;
    bool dbg_stderr = false;
    FILE* dbg_fp = nullptr;
    std::string dbg_ring;
    void dbg_putc(uint8_t ch);

    // Pantalla en ARGB8888: SCREEN_W x SCREEN_H en modo nativo; en modo
    // legacy (520EX/CPC), la ventana visible del monitor (LEG_W x LEG_H)
    const uint32_t* framebuffer() const { return legacy() ? leg_fb.data() : fb.data(); }
    int  fb_width() const  { return legacy() ? LEG_W : SCREEN_W; }
    int  fb_height() const { return legacy() ? LEG_H : SCREEN_H; }
    void render();

    // Audio: muestras estereo de 16 bits producidas desde la ultima llamada
    std::vector<int16_t>& audio() { return audio_buf; }

    // Teclado
    void key_event(uint8_t code, bool pressed, bool extended);

    // Disquetera y cinta
    Fdc765 fdc;
    Tape   tape;
    bool   tape_motor() const { return legacy() && (ppi_c & 0x10); }

    // Estado para el depurador y las pruebas
    Z80EX_CONTEXT* cpu = nullptr;
    std::vector<uint8_t> mem;
    lx::GpuMmio gpu;                 // LX-GPU (hww): pagina MMIO 3, linea 5 del PIC
    uint64_t cycles = 0;
    double   cpu_hz() const { return legacy() ? 4e6 : 54e6 / (mmu_clock + 1); }
    bool     legacy() const { return !(mmu_control & 0x02); }
    std::string stop_reason;
    void     dump_legacy() const;                       // estado del modo legacy (pruebas)
    uint64_t leg_frames = 0, leg_irqs = 0;

    uint32_t translate(uint16_t addr) const;            // direccion de la CPU -> fisica (MMU nativa)
    uint32_t cpu_phys(uint16_t a) const { return legacy() ? leg_translate(a, false) : translate(a); }
    uint8_t  peek(uint16_t addr) const { uint32_t p = legacy() ? leg_translate(addr, false) : translate(addr); return p < 0xFF0000 ? mem[p] : 0xFF; }
    // estado de la MMU para el depurador
    bool     is_supervisor() const { return supervisor; }
    uint8_t  mmu_ctrl() const { return mmu_control; }
    uint8_t  mmio_pg() const { return supervisor ? mmu_page_s : mmu_page_u; }   // la del modo en curso (v4a)
    uint8_t  super_slots() const { return slot_super; }
    uint8_t  user_slots() const { return slot_user; }
    const uint8_t* banks() const { return bank; }      // [0..3] supervisor, [4..7] user (mapper v3)
    uint16_t gate() const { return mmu_gate; }
    uint16_t pic_pend() const { return pic_pending; }
    uint16_t pic_msk() const { return pic_enable; }

    // Callbacks de z80ex
    uint8_t  mread(uint16_t addr, int m1);
    void     mwrite(uint16_t addr, uint8_t v);
    uint8_t  pread(uint16_t port);
    void     pwrite(uint16_t port, uint8_t v);
    uint8_t  intread();

private:
    // ---- MMU nativa
    uint8_t mmu_control = 0x33, mmu_clock = 2;
    // MMU v4a (hww, 23-12-2026), como mmu_native.sv: una pagina MMIO por modo
    // (EAh supervisor, FAh usuario), GATE en E2h-E3h, MMU_VERSION en E7h,
    // F1h = EXIT_STATUS (escribir arma la salida; leer: supervisor, salida
    // armada, prev_super), bit 0 de F0h de solo lectura, E8h-E9h/F8h-F9h = 00h.
    uint8_t mmu_page_s = 0, mmu_page_u = 0;
    bool    prev_super = false;   // F1h bit 2: la ultima entrada llego ya en supervisor
    uint8_t slot_super = 0xFF, slot_user = 0xFF;
    // Mapper v3 (hww, 9-12-2026), como mmu_native.sv: un juego por modo.
    // EBh/ECh-EFh supervisor, FBh/FCh-FFh usuario, GATE en E2h-E3h (v4a).
    uint8_t bank[8] = {};         // [0..3] supervisor, [4..7] usuario
    uint16_t mmu_gate = 0, last_m1 = 0;
    bool    int_ack = false;      // INTA en modo usuario: el M1 del vector, ya en supervisor
    bool    supervisor = true, exit_pending = false;
    // MMU v4b (hww, 26-12-2026), como mmu_native.sv: contadores INT_OFF/INT_ON
    // (E8h/E9h supervisor, F8h/F9h usuario); las interrupciones llegan solo con
    // los dos a 0 (bit 3 de F0h, de solo lectura). Fuera de 0..255: depth_error
    // (F1h bit 3, lo borra el supervisor escribiendo F1h con el bit 3 a 1) y una
    // NMI. Cada entrada desde el usuario suma 1 al del supervisor; la salida
    // (RET, o RETN = ED 45h) resta 1. RST 20h desde el usuario entra al
    // supervisor; RST_SRC (E0h-E1h) = la direccion de vuelta.
    int     sup_depth = 0, usr_depth = 0;
    bool    depth_error = false, mmu_nmi = false, nmi_masked = false;
    uint8_t nmi_cause = 0;
    uint16_t rst_src = 0;
    bool    ed_prev = false, cb_prev = false, ix_prev = false;   // prefijos del ultimo M1
    bool    int_masked() const { return sup_depth != 0 || usr_depth != 0; }
    void    depth_add(int& d, int delta);
    void    enter_super() { supervisor = true; exit_pending = false; prev_super = false; depth_add(sup_depth, 1); }
    uint8_t cur_slot(int page) const;
    uint8_t mmu_read(uint8_t reg, uint16_t port);
    void    mmu_write(uint8_t reg, uint8_t v);

    // ---- MMIO
    uint8_t mmio_read(uint32_t a);
    void    mmio_write(uint32_t a, uint8_t v);

    // ---- PIC v2 (pagina 0, 00h-1Fh) y temporizador rev 6 (puertos F4h-F6h),
    //      como lx_sys.sv
    uint16_t pic_pending = 0, pic_enable = 0, pic_repeat = 0, pic_insvc = 0;
    uint8_t  pic_prio[16] = {};
    uint8_t  pic_vector = 0xFF;
    uint16_t irq_lines = 0, irq_prev = 0;
    void     set_line(int n, bool level);
    void     pic_raise(uint16_t b);
    void     pic_update();
    uint16_t pic_eligible() const { return pic_pending & pic_enable & ~pic_insvc; }
    uint8_t  pic_claim();
    void     pic_command(uint8_t v);
    uint16_t rt = 0, rt_snap_sup = 0, rt_snap_usr = 0, tmr_cmp = 0;
    uint8_t  tmr_buf_lo = 0;
    bool     tmr_window = false, tmr_armed = false, tmr_en = false, tmr_fired = false, tmr_due_q = false;
    int      tmr_win_us = 0;
    bool     tmr_due() const { return tmr_armed && !((uint16_t)(rt - tmr_cmp) & 0x8000); }
    void     tmr_fire() { tmr_fired = true; pic_raise(1u << 6); }
    uint8_t  tmr_read(uint8_t p);
    void     tmr_write(uint8_t p, uint8_t v);
    double   us_acc = 0;
    void     timer_us(int n);

    // ---- Reloj MC146818 (pagina 0, 60h/61h)
    uint8_t  rtc_idx = 0, rtc_ram[64] = {};
    int64_t  rtc_offset = 0;                            // segundos respecto al reloj del PC
    int64_t  rtc_last_sec = 0;                          // para UF (registro C)
    bool     rtc_uf = false;
    uint8_t  rtc_read(uint8_t r);
    void     rtc_write(uint8_t r, uint8_t v);
public:
    // RAM del reloj (0E-3F: configuracion del SETUP del 520EX), como el
    // ALESTE.CMO del core
    bool     load_cmos(const std::string& path);
    bool     save_cmos(const std::string& path) const;
    bool     cmos_dirty = false;
private:
    uint8_t  rtc_leg_addr = 0;                          // modo legacy: PPI PC2..0 = 2 direccion

    // ---- Paleta y CRTC (pagina 2)
    uint8_t  pal_index = 0, pal_ctrl = 0, pal_mod = 0, pal_lo = 0;
    uint16_t palette[256] = {}, border = 0x888;
    uint8_t  crtc_idx = 0, crtc[32] = {};

    // ---- DMA (pagina 6)
    uint8_t  dma_reg[0x11] = {}, dma_ctrl = 0;
    bool     dma_done = false;
    void     dma_start(uint8_t ctrl);

public:
    // ---- Magic Sound 2 (pagina 7)
    struct Ms2Ch {
        uint8_t  ctrl = 0;
        uint32_t start = 0, end = 0, loop = 0, step = 0x10000;
        uint8_t  vol_l = 255, vol_r = 255;
        uint64_t pos = 0;                               // 24.16
        int16_t  smp = 0;
        uint16_t tmp = 0;
        bool     eof = false;
    } ch[4];
private:
    uint8_t  ms2_ctrl = 0, ms2_vol_l = 255, ms2_vol_r = 255, ms2_irq_ctrl = 0, ms2_irq_stat = 0;
    uint16_t ms2_tmr_period = 0, ms2_tmr_cnt = 0;
    double   sample_acc = 0;
    uint8_t  ms2_read(uint8_t r);
    void     ms2_write(uint8_t r, uint8_t v);
    void     ms2_tick();
    std::vector<int16_t> audio_buf;

    // ---- Teclado (pagina 8)
    std::deque<PS2Event> kq;
    bool     kq_ovf = false;
    uint8_t  kin_ctrl = 0;
    uint8_t  kmatrix[11] = {};                          // filas del 520EX/CPC, 1 = pulsada
    bool     kfshift = false;                           // F6-F10: SHIFT (fila 2) en la lectura del CPC
public:
    uint8_t  joy = 0;                                   // fila 9 (joystick), 1 = pulsado
    const uint8_t* matrix() const { return kmatrix; }
private:
public:
    bool     layout_es = false;                         // opcion del OSD
    bool     boot_shift = false;                        // SHIFT al entrar en el 520EX: modo AMSTRAD
    bool     cpc_mouse = false, amx_mouse = false;      // opciones del OSD
    // Un paquete del raton del PC (PS/2: dy positivo hacia arriba; botones
    // bit 0 izquierdo, 1 derecho, 2 central)
    void     mouse_packet(int dx, int dy, uint8_t buttons);
    uint64_t leg_since = 0;                             // ciclos desde la entrada en modo legacy
    bool     leg_key = false;                           // se ha pulsado una tecla desde entonces
    bool     was_legacy = false;
private:

    // ---- Modo legacy (520EX/CPC): legacy.cpp, segun mmu_legacy.sv,
    //      cpc_video.sv y la E/S legacy de aleste_lx_core.sv
    uint8_t  leg_rmr = 0x80, leg_mmr = 0xC0, leg_upper = 0, leg_map[4] = {0, 1, 2, 3};
    uint8_t  extport = 0;                               // FABF: D1 alta res., D2 MAPMOD, D3 pantalla
    uint32_t leg_translate(uint16_t a, bool write) const;
    uint8_t  leg_pread(uint16_t port);
    void     leg_pwrite(uint16_t port, uint8_t v);
    void     leg_time(int tstates);                     // avanza el CRTC y el video
    void     leg_reset();
    // CRTC (UM6845, tipo 0)
    uint8_t  crt_idx = 0, crt[18] = {};
    int      crt_hc = 0, crt_vlc = 0, crt_vc = 0, crt_adj = 0, crt_hsc = 0, crt_vsc = 0;
    bool     crt_in_adj = false, crt_hs = false, crt_vs = false;
    uint16_t crt_ma = 0, crt_ma_row = 0;
    double   char_acc = 0;
    void     crtc_char();
    // Gate Array
    uint8_t  ga_pen = 0, ga_ink[16] = {}, ga_border = 0x14, ga_mode = 1;
    int      ga_hcnt = 0, ga_vcnt = 7;
    bool     ga_hs = false, ga_vs = false, prev_crt_hs = false, prev_crt_vs = false, vs_seen = false;
    int      irq_cnt = 0, vs_wait = 0;
    bool     ga_irq = false;
    // PPI 8255 y AY (registros; el sonido, en la fase 2)
    uint8_t  ppi_a = 0, ppi_c = 0, ppi_ctrl = 0x9B, ay_addr = 0, ay_reg[16] = {};
    void     ppi_c_changed();
    // AY-3-8910 (YM2149, 1 MHz): sonido
    int      ay_tcnt[3] = {}, ay_ncnt = 0, ay_ecnt = 0, ay_estep = 0;
    bool     ay_tout[3] = {}, ay_eatt = false, ay_ehold = false;
    uint32_t ay_lfsr = 1;
    double   ay_acc = 0;
    void     ay_env_restart();
    void     ay_sample(int& l, int& r);
    // MagicSound del 520EX (magic_sound.sv): 8237 + 2 x 8254 + DAC por canal
    struct MagicSound {
        uint16_t base_adr[4] = {}, cur_adr[4] = {}, base_cnt[4] = {}, cur_cnt[4] = {};
        uint8_t  dmode[4] = {}, dmask = 0x0F, tc_stat = 0;
        bool     ff = false;
        uint16_t reload[6] = {};
        int32_t  tcount[6] = {};
        uint8_t  rwmode[6] = {3, 3, 3, 3, 3, 3};
        bool     lsb_next[6] = {true, true, true, true, true, true};
        uint8_t  vol[4] = {}, page[4][4] = {{0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 3}};
        uint8_t  dac[4] = {0x80, 0x80, 0x80, 0x80};
        bool     nmi = false;
    } ms;
    uint8_t  ms_read(uint16_t port);
    void     ms_write(uint16_t port, uint8_t v);
    void     ms_time(int tstates);
    void     ms_dma(int ch);

    // Ratones (como el core): serie del 520EX en el 8251 (Mouse Systems, la
    // BIOS de MSX-DOS), y los de CPC: Kempston, SYMBiFACE II, Multiplay, AMX
    struct Mice {
        // 8251 + raton serie
        bool     expect_mode = true, rx_rdy = false, overrun = false;
        uint8_t  cmd = 0, rx_data = 0, pkt[5] = {}, btn_sent = 0;
        int      pkt_idx = 5, acc_x = 0, acc_y = 0;
        double   tick = 0;
        // CPC
        uint16_t kx = 128, ky = 0;                      // Kempston (12 bits)
        int      last_dx = 0, last_dy = 0;              // el ultimo paquete PS/2
        uint8_t  sf2_avail = 0, mp_avail = 0;
        int      amx_dx = 0, amx_dy = 0;
        uint8_t  amx_data = 0;
        bool     amx_sel = false;
        uint8_t  buttons = 0;                           // PS/2: bit 0 izq., 1 der., 2 central
    } mouse;
    uint8_t  serial_read(bool a8);
    void     serial_write(bool a8, uint8_t v);
    void     serial_time(int tstates);
    uint8_t  amx_read();

    // Monitor: imagen en bruto y ventana visible
    std::vector<uint32_t> leg_raw, leg_fb;
    int      beam_x = 0, beam_y = 0;
    double   beam_t = 0;                                // ns desde el HSYNC de salida
    void     leg_frame_done();
    uint32_t leg_color(uint8_t c7) const;

    // ---- Video
    std::vector<uint32_t> fb;
    uint32_t rgb12(uint16_t c) const;
    double   frame_acc = 0;
    bool     vblank = false;
};

} // namespace lx
