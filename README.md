# Aleste LX — A Virtual 8-Bit Platform and BIOS Development Kit

**Aleste LX** is a design-first 8-bit computer platform. It does not yet exist as physical hardware — and that is intentional. The project is built around a simple observation:

> You cannot boot a machine without firmware, and you cannot develop firmware for a machine that does not yet exist.

Aleste LX breaks this deadlock by providing a **virtual hardware platform, BIOS, driver model, and debugger**, all integrated into a self-contained emulator (`alestelx`, with a GDB remote debugging server). You can design the hardware, declare drivers in assembly, build a ROM image, and run it — before flashing a single FPGA.

Aleste LX is a successor to the original *Aleste EX* architecture. It retains what worked while addressing several of the original design's shortcomings: a cleaner memory map, a proper driver dispatch mechanism, well-defined error handling, and a stable ABI for applications.

![alestelx running LX-DOS and the LX-GPU tests](./doc/alestelx.png)

---

## Why This Project Might Be Useful to You

This repository is published in an unfinished, frozen state. Its primary value lies in the **architecture and development workflow**, rather than in a complete feature set.

It demonstrates a practical approach to developing software for hardware that does not yet exist — or for hardware that lacks a usable emulator.

You may find it useful if you want to:

- Write Z80 software for a computer that has no existing emulator.
- Prototype a retro-style FPGA-based system and develop its firmware before the hardware is ready.
- Design a BIOS and driver model with a stable call table and test it entirely in software.
- Study an example of **hardware abstraction implemented through virtualization**: the emulator does more than execute Z80 instructions; it also implements the video modes, sound interfaces, and memory mapping planned for the eventual hardware.

In short, Aleste LX is a **forkable foundation for bootstrapping your own platform**.

---

## The Core Idea

The project is built around three layers developed in parallel.

### 1. Virtual Hardware

The emulator, `alestelx`, lives in `emulator/lx/`. It runs the Z80 on the bundled `z80ex` core and implements the Aleste LX devices register by register, as in the FPGA core:

- MMU (slots and banks, supervisor/user mode, syscalls), PIC and system timer, MC146818 clock
- CRTC with the LX extended modes (640x200x2 text, 320x200x256) and the 12-bit palette
- DMA blitter
- LX-GPU, from the C++ model in [lx-gpu-rtl](https://github.com/hww/lx-gpu-rtl) (`deps/lx-gpu-rtl`), the same repository the FPGA takes the RTL from
- Magic Sound 2, PS/2 keyboard and the uPD765 floppy controller
- The Aleste 520EX compatible mode (legacy MMU, CPC CRTC and Gate Array, AY, tape)
- A debugger in the terminal and a GDB remote protocol server (gdb-multiarch, DeZog)

### 2. BIOS and Drivers

The BIOS and drivers are written in Z80 assembly and live under `rom/`, `drivers/`, and `fonts/`.

Drivers are registered in a **driver table** with a defined method layout. Applications can invoke driver functionality through a stable interface rather than relying on hard-coded hardware addresses.

### 3. Applications

Applications can be written in C or assembly. See `rom/main.c` and `dos/` for examples.

They access the BIOS interface through the headers and definitions provided in `include/` and `inc/`.

### Single Source of Truth for Headers (`inc/` -> `build/`)

Hardware ports, memory map layout, error codes, and driver constants are defined once in `inc/`:

- `inc/` — canonical assembly definitions (`inc/hardware/memmap.inc`, `inc/hardware/ports_aleste.inc`, `inc/bios/errors.inc`, `inc/bios/drivers.inc`).
- `build/inc/` & `build/include/` — auto-generated at build time by `tools/geninc` (VTable/overlay `.inc` exports) and `tools/inc2h` (C `#define` headers matching `.inc` definitions).
- `include/` — public C function prototypes, structs, and inline helpers (`include/drivers/*.h`, `include/bios/*.h`, `include/hardware/*.h`).
- `drivers/` — internal driver implementations built into `LX.ROM`.

---

## Repository Layout

```text
aleste-xi-bios/
├── rom/                 ROM kernel, linker sections, startup, gates, and ROM monitor
│   ├── sections.asm     Fixed ROM & overlay memory layout (uses inc/hardware/memmap.inc)
│   ├── crt0.asm         Reset vector, IM 1 entry, and initial stack setup
│   ├── boot.asm         LXDOS.SYS loader and context switch
│   ├── dosgate.asm      Gates between .COM programs and LX-DOS
│   ├── errors.asm       Error status helpers
│   ├── irqsave.asm      Interrupt state save/restore helpers
│   ├── undefined_method.asm  Fallback handler for unimplemented driver methods
│   └── main.c           The ROM monitor
├── drivers/             Driver and system service implementations (assembly)
│   ├── audio/           AY-8910 sound driver
│   ├── crtc/            Legacy CRTC register driver (520EX compatibility)
│   ├── display/         Display modes, double-buffering, VBlank hooks, and 12-bit palette
│   ├── dma/             DMA blitter and asynchronous DMA queue
│   ├── fdc/             uPD765 floppy controller
│   ├── gpu/             LX-GPU driver and default firmware
│   ├── int/             Interrupt dispatcher for the native PIC (IM 1)
│   ├── kbd/             PS/2 keyboard driver and event queue
│   ├── mmu/             Memory management unit HAL, segment allocator, and environments
│   ├── ovl/             16 KB ROM overlay manager
│   ├── palette/         Legacy 12-bit palette helper (520EX compatibility)
│   ├── screen/          Screen manager (multi-screen focus, input routing, render queue)
│   ├── snd/             Magic Sound 2 driver
│   ├── storage/         Block storage abstraction
│   └── timer/           System timer
├── fonts/               Bitmap fonts (Windows-1252)
├── inc/                 Canonical assembly definitions (bios/, hardware/) and generator Makefile
├── include/             Public C headers: prototypes, structs, inline wrappers
├── src/                 Console, 2D graphics, FAT12, MOD player, boot tune
├── src/drivers/         C-side driver wrappers
├── dos/                 LX-DOS (loaded from floppy as LXDOS.SYS), 3D demos (p3de/), and tests
├── tools/               Host build tools (mkrom, mkdos, geninc, inc2h, bin2font, mkdbg, msxdisk, p3pack)
├── emulator/            The emulator
│   ├── lx/              alestelx: the machine, debugger, GDB server (README, USAGE, GDB guides)
│   ├── tests/           Keyboard matrix and GDB server tests, Z80 test programs
│   ├── launchers/       Ready-made .bat/.sh scripts
│   └── disks/, roms/    520EX disks, test tape and ROM for the packages
├── deps/z80ex/          Bundled Z80 CPU emulation library
├── deps/lx-gpu-rtl/     The LX-GPU: RTL, C++ model and assembler (submodule)
└── output/              LX.ROM (128 KB), bios_abi.asm, LXDOS.SYS, LXDOS.DSK (built)
```

## Documentation

The Aleste LX documentation repository contains architectural documentation, BIOS design notes, and supporting technical specifications.

**Start here:**

- **[Aleste LX Documentation](https://github.com/hww/aleste-xi-doc)** — the main documentation repository.
- [Aleste LX Platform Documentation](https://github.com/hww/aleste-xi-doc/blob/main/aleste-lx/aleste-xi.pdf) — platform architecture and design.
- [BIOS Architecture](https://github.com/hww/aleste-xi-doc/blob/main/bios/aleste-bios.pdf) — BIOS architecture and the driver interface.

The documentation complements the source code by explaining the architectural concepts behind the platform, including the BIOS, driver model, and hardware abstractions.

---

## Installation (Ubuntu)

The toolchain requires a **native Z88DK build with the SDCC compiler engine enabled (`BUILD_SDCC=1`)**, rather than a prebuilt package that lacks the required compiler.

The following steps describe the intended setup.

### 1. Install Prerequisites

```bash
sudo apt update
sudo apt install -y bison flex subversion
sudo apt install -y libsdl2-dev libreadline-dev libgmp-dev libboost-graph-dev
```

### 2. Build Z88DK from Source

Download and build Z88DK with the SDCC compiler engine enabled:

```bash
cd ~
wget https://github.com/z88dk/z88dk/releases/download/v2.4/z88dk-src-2.4.tgz
tar -xvzf z88dk-src-2.4.tgz
cd z88dk
make BUILD_SDCC=1
sudo make install
```

The `BUILD_SDCC=1` option is required because the Aleste BIOS build depends on the SDCC-based `zsdcc` compiler. A default Z88DK build may not provide this compiler.

### 3. Configure the Environment

Set the environment variables for the current shell session:

```bash
export Z88DK_PATH="$HOME/z88dk"
export PATH="$Z88DK_PATH/bin:$PATH"
export ZCCCFG="$Z88DK_PATH/lib/config/"
```

To persist these settings across terminal sessions, add them to `~/.bashrc`:

```bash
echo 'export Z88DK_PATH="$HOME/z88dk"' >> ~/.bashrc
echo 'export PATH="$Z88DK_PATH/bin:$PATH"' >> ~/.bashrc
echo 'export ZCCCFG="$Z88DK_PATH/lib/config/"' >> ~/.bashrc
```

Reload the configuration or open a new terminal session to apply the changes.

---

## Building

### 1. Build the Emulator

`alestelx` is built with CMake and SDL2 (`sudo apt install cmake libsdl2-dev`
on Ubuntu; Windows uses Visual Studio and vcpkg, see
[`emulator/lx/README.md`](emulator/lx/README.md)). CMake also builds `z80ex`
and the LX-GPU model, which comes from the `deps/lx-gpu-rtl` submodule, so
clone with `--recursive` (or run `git submodule update --init --recursive`).

Replace the example project paths below with the actual location of your checkout.

```bash
cd ~/projects/hww/_z80/aleste-xi-bios/emulator
cmake -S . -B build && cmake --build build
```

### 2. Build the BIOS (LX.ROM) and LX-DOS (LXDOS.SYS)

From the project root. `Z88DK_PATH` defaults to the path in the `Makefile`;
set it on the command line if yours is different (or leave `zcc` in the PATH).

```bash
cd ~/projects/hww/_z80/aleste-xi-bios
make clean
make Z88DK_PATH=$HOME/z88dk     # or: make rom / make dos
```

The results are written to `output/`:

- `LX.ROM` — 128 KB: the BIOS image (64 KB, loaded at C00000h) and the
  overlay area (64 KB, loaded at EC0000h: the `OVL_<NAME>_P<n>` sections, see
  `drivers/ovl/ovl.asm`). It is the MiSTer core's `boot.rom`, optionally
  followed by the 520EX ROM, AL512.BIN;
- `bios_abi.asm` — the addresses of the resident drivers, for programs linked
  against the ROM; its fingerprint is stored in the ROM and checked by LX-DOS;
- `LXDOS.SYS` — LX-DOS;
- `LXDOS.DSK` (`make disk`, needs python3) — the LX-DOS boot floppy: LXDOS.SYS,
  the test programs, the images and the test MOD (`dos/disk/README.TXT`
  lists them).

---

## Running

```bash
cd ~/projects/hww/_z80/aleste-xi-bios/emulator
./build/alestelx -a ../output/LXDOS.DSK ../output/LX.ROM
```

[`emulator/lx/README.md`](emulator/lx/README.md) lists the options, and the
user guide is `emulator/lx/USAGE.md`. To debug with GDB or DeZog (VS Code),
start it with `--gdb 2159` (guide: `emulator/lx/GDB.md`); `--headless` runs it
without a window for automated tests (the CI boots LX-DOS this way).

---

## The LX BIOS, LX-DOS and the MiSTer Core

The BIOS in this repository is the one the **Aleste LX MiSTer core** boots:

- **Core:** [shaeon/AlesteLX_MiSTer](https://github.com/shaeon/AlesteLX_MiSTer)
  (Shaeon, Carlos Palmero) — the FPGA implementation of this design, with the
  PIC and system timer, Magic Sound 2 (4 DMA sample channels at 48 kHz), the
  DMA blitter, the PS/2 keyboard and the uPD765 floppy controller.

The core takes `output/LX.ROM` from this repository. What each part does:

| Part | Where | What it does |
|---|---|---|
| Linker map and startup | `rom/sections.asm`, `rom/crt0.asm` | Places every section at its fixed address (see *Building*); IM 1 at 0038h jumps to the interrupt driver; the stack is at the top of window 2 (BFF0h) |
| Interrupts | `drivers/int` | Dispatches the native PIC lines (0 floppy, 1 DMA, 2 VBlank, 3 Magic Sound 2, 4 Gate Array 300 Hz, 6 timer) to one handler each |
| Timer | `drivers/timer` | Milliseconds and uptime |
| DMA | `drivers/dma` | Copies and fills rectangles in physical memory; all drawing goes through it, so no window is needed for VRAM |
| Video | `drivers/display`, `drivers/gpu`, `drivers/screen` | Video modes (640x200x2 text, 320x200x256), glyph drawing, the 12-bit palette |
| Keyboard, sound, floppy | `drivers/kbd`, `drivers/snd`, `drivers/fdc` | PS/2 keyboard; Magic Sound 2; uPD765 sectors (720 KB) |
| Console, files, music | `src/console.c`, `src/fat.c`, `src/mod.c`, `src/tune.c` | Text console with a status line; FAT12 read/write; MOD player; the boot tune |
| ROM monitor | `rom/main.c` | HELP, CLS, TIME, BEEP, KEYB, PLAY, DIR, LOAD, MOD, STOP, DUMP, KEYS, DEMO, BOOT (LX-DOS), 520EX (the compatible mode) |
| Booting a system | `rom/boot.asm` | Maps LXDOS.SYS (banks 20h-22h of slot 3) into windows 0-2 and jumps to it; window 3 keeps the drivers |
| ABI | `output/bios_abi.asm` | The fixed addresses of the resident drivers; programs such as LX-DOS are linked against it, and its fingerprint is checked at boot |
| LX-DOS | `dos/` | CP/M 2.2 and MSX-DOS 1 compatible DOS, with LX extensions for music and graphics; `rom/dosgate.asm` holds the gates between .COM programs and LX-DOS. Its command line (`dos/edit.c`) edits the line (arrows, Home, End, Delete, Esc), keeps the last 8 commands (Up/Down) and completes commands and file names with Tab |
| Tests | `dos/test/` | Programs with their prebuilt .COM files: files, MSX-DOS calls, graphics, the syscall protocol (`sys/SYSTEST`: `OUT (F2h),A`, exit on RET, interrupt hold; `sys/ENVSYS`: the environment manager's syscalls from user mode) and ZEXALL/ZEXDOC |

The supervisor/user mode and the syscall protocol (`OUT (F2h),A`, the exit on
RET and the interrupt hold on control bit 3) are described in
[`doc/aleste-lx.md`](https://github.com/shaeon/AlesteLX_MiSTer/blob/main/doc/aleste-lx.md)
of the core and in the documentation repository.

---

## The Driver Model

Drivers are exposed through a **call table**, rather than through a collection of fixed entry-point addresses.

Each driver has a struct-like method layout defined in `inc/drivers/*.inc` and `include/drivers/*.h`. The BIOS dispatches calls through this interface, allowing applications to use driver functionality without accessing hardware ports directly.

Driver methods return error codes defined in `inc/bios/errors.inc`, such as `ERR_SUCCESS`. Unknown methods are routed to `rom/undefined_method.asm`, allowing unsupported calls to fail predictably instead of producing undefined behavior.

This approach provides three important benefits for an 8-bit development platform:

- **Stable ABI** — applications compile against public headers rather than hard-coded addresses.
- **Testability** — drivers can be replaced with alternative implementations or stubs in the emulator.
- **Portability** — application code can potentially run on both the emulator and the eventual FPGA hardware, provided that the driver table and underlying interfaces remain compatible.

---

## The Emulator as a Design Tool

The emulator in `emulator/` is not intended to be a generic Z80 machine. It is a **virtual implementation of Aleste LX**.

It provides:

- The video modes exposed by the CRTC driver.
- The 12-bit palette.
- The video buffer layout planned for the future FPGA implementation.
- The LX-GPU, from the same repository as its RTL, so the GPU programs behave the same in the emulator and on the FPGA.
- A **debugger** in the terminal (breakpoints by logical or physical address, instruction history, memory as the CPU sees it or physical) and a **GDB remote protocol server**, so gdb-multiarch or DeZog (VS Code) can debug the machine.

The emulator therefore serves as a reference implementation for the planned hardware.

One of the project's goals is to make it possible to boot the same BIOS image on the eventual FPGA implementation without modification. Achieving that will depend on the hardware matching the interfaces and behavior defined by the emulator.

---

## Project Status

**Aleste LX is unfinished and no longer actively developed.**

The following components are available:

- The emulator (`alestelx`) runs the BIOS and LX-DOS, with the LX-GPU, for Linux and Windows; GitHub Actions builds both and publishes releases.
- The bundled Z80 CPU emulation dependency builds.
- The BIOS and driver source trees, along with their C and assembly interfaces, are in place.
- The BIOS and LX-DOS build into `output/LX.ROM` and `output/LXDOS.SYS` (see *The LX BIOS, LX-DOS and the MiSTer Core*).

The following areas remain incomplete:

- Some drivers, including `video` and `storage`, are stubs; the `storage` driver is a stub.

The main reason to explore or fork this repository is its **architecture and development workflow**, not its completeness as a finished product.

---

## Forking Aleste LX for Your Own Platform

If you want to use Aleste LX as a starting point for your own machine, the recommended approach is:

1. **Define the memory map and hardware ports** in `inc/hardware/` and `include/hardware/`.
2. **Specify the driver interfaces** in `inc/drivers/` and `include/drivers/`, including method layouts and error codes.
3. **Implement the drivers** in `drivers/` using assembly and the conventions established in `inc/bios/drivers.inc`.
4. **Implement the virtual hardware** in `emulator/lx/` (`machine.cpp`), including ports, MMU, video, and audio, so the emulator behaves like the intended hardware.
5. **Write applications** against the public interfaces in `include/`. Once the emulator supports the required functionality and the hardware implements compatible interfaces, the same application code can be used on the physical platform.

You do not need an FPGA to get started. You need a contract — the driver interface — and a reference implementation — the emulator.

That is the foundation Aleste LX provides.

---

## License

See [`LICENSE`](LICENSE) for licensing information.
