# Aleste LX — A Virtual 8-Bit Platform and BIOS Development Kit

**Aleste LX** is a design-first 8-bit computer platform. It does not yet exist as physical hardware — and that is intentional. The project is built around a simple observation:

> You cannot boot a machine without firmware, and you cannot develop firmware for a machine that does not yet exist.

Aleste LX breaks this deadlock by providing a **virtual hardware platform, BIOS, driver model, and debugger**, all integrated into a self-contained emulator (`alestelx`, with a GDB remote debugging server). You can design the hardware, declare drivers in assembly, build a ROM image, and run it — before flashing a single FPGA.

Aleste LX is a successor to the original *Aleste EX* architecture. It retains what worked while addressing several of the original design's shortcomings: a cleaner memory map, a proper driver dispatch mechanism, well-defined error handling, and a stable ABI for applications.

![alestelx running LX-DOS and the LX-GPU tests](./doc/alestelx.png)

---

## Why This Project Might Be Useful to You

This repository provides an end-to-end reference implementation of an 8-bit system's **architecture, firmware, and development workflow**, developed in parallel with the FPGA core.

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
- Display controller with LX extended modes (640x200x2 text, 320x200x256) and 12-bit palette
- DMA blitter and asynchronous DMA command queue
- LX-GPU, from the C++ model in [lx-gpu-rtl](https://github.com/hww/lx-gpu-rtl) (`deps/lx-gpu-rtl`), the same repository the FPGA takes the RTL from
- Magic Sound 2, PS/2 keyboard and the uPD765 floppy controller
- The Aleste 520EX compatible mode (legacy MMU, CPC CRTC and Gate Array, AY, tape)
- A debugger in the terminal and a GDB remote protocol server (gdb-multiarch, DeZog)

### 2. BIOS and Drivers

The ROM kernel (`rom/`) and hardware/service drivers (`drivers/`, `fonts/`) are written in Z80 assembly with thin C wrappers in `src/drivers/`.

Drivers are registered in a resident **driver table** (`DRV_VTABLE`) with a defined method layout, while larger driver routines live in 16 KB ROM overlays (`OVL_*_P1`) paged into Window 1 on demand. Applications invoke driver functionality through a stable ABI rather than relying on hard-coded hardware addresses.

### 3. Applications

Applications can be written in C or assembly. See `rom/main.c` and `dos/` for examples.

They access the BIOS interface through the headers and definitions provided in `inc/` and `include/`.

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

### 1. Install Prerequisites

```bash
sudo apt update
sudo apt install -y bison flex subversion cmake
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

### 3. Configure the Environment

Set the environment variables for the current shell session (and optionally add them to `~/.bashrc`):

```bash
export Z88DK_PATH="$HOME/z88dk"
export PATH="$Z88DK_PATH/bin:$PATH"
export ZCCCFG="$Z88DK_PATH/lib/config/"
```

---

## Building

### 1. Build the Emulator

`alestelx` is built with CMake and SDL2 (see [`emulator/lx/README.md`](emulator/lx/README.md)). CMake also builds `z80ex` and the LX-GPU model from `deps/lx-gpu-rtl`, so clone with `--recursive` (or run `git submodule update --init --recursive`).

```bash
cd /path/to/aleste-xi-bios
make emu
```

### 2. Build the BIOS (LX.ROM), LX-DOS (LXDOS.SYS), and Boot Disk (LXDOS.DSK)

From the project root (`Z88DK_PATH` defaults to the path in `Makefile`):

```bash
make clean
make Z88DK_PATH=$HOME/z88dk     # builds output/LX.ROM, output/bios_abi.asm, output/LXDOS.SYS
make disk                       # builds output/LXDOS.DSK with demos and system tests
```

The results are written to `output/`:

- `LX.ROM` — 128 KB: the BIOS image (64 KB, loaded at `C00000h`) and the overlay area (64 KB, loaded at `EC0000h`: the `OVL_<NAME>_P<n>` sections managed by `drivers/ovl/ovl.asm`). It is the MiSTer core's `boot.rom`, optionally followed by the 520EX ROM, `AL512.BIN`;
- `bios_abi.asm` — the addresses of the resident drivers for programs linked against the ROM; its fingerprint is stored in the ROM and verified by LX-DOS at boot;
- `LXDOS.SYS` — LX-DOS;
- `LXDOS.DSK` — the LX-DOS boot floppy containing LXDOS.SYS, system tests, 3D/GPU demos, images, and sample music.

---

## Running

```bash
make run
```

or directly:

```bash
./emulator/build/alestelx -a output/LXDOS.DSK --keyboard us output/LX.ROM
```

`emulator/lx/README.md` lists all CLI options, and the user guide is in `emulator/lx/USAGE.md`. To debug with GDB or DeZog (VS Code), pass `--gdb 2159` (guide: `emulator/lx/GDB.md`); `--headless` runs without a window for automated tests.

---

## The LX BIOS, LX-DOS and the MiSTer Core

The BIOS in this repository is the one the **Aleste LX MiSTer core** boots:

- **Core:** [shaeon/AlesteLX_MiSTer](https://github.com/shaeon/AlesteLX_MiSTer) (Shaeon, Carlos Palmero) — the FPGA implementation of this design.

| Part | Where | What it does |
|---|---|---|
| Linker map and startup | `rom/sections.asm`, `rom/crt0.asm` | Places every section at its fixed address (`inc/hardware/memmap.inc`); IM 1 at `0038h` jumps to the interrupt driver; initial stack at `BFF0h` |
| Interrupts | `drivers/int` | Dispatches the native PIC lines (0 floppy, 1 DMA, 2 VBlank, 3 Magic Sound 2, 4 Gate Array 300 Hz, 6 timer) |
| Timer | `drivers/timer` | Milliseconds and uptime |
| DMA | `drivers/dma` | Copies and fills rectangles in physical memory and manages asynchronous DMA command queues |
| Display, GPU, Screen | `drivers/display`, `drivers/gpu`, `drivers/screen` | Video modes (640x200x2, 320x200x256), 12-bit palette, LX-GPU command submission, and multi-screen focus/input management |
| Keyboard, sound, floppy | `drivers/kbd`, `drivers/snd`, `drivers/audio`, `drivers/fdc` | PS/2 keyboard; Magic Sound 2; AY-8910; uPD765 floppy sectors (720 KB) |
| MMU & Overlays | `drivers/mmu`, `drivers/ovl` | Segment allocator, memory contexts, environments, and 16 KB ROM overlay paging |
| Console, 2D, files, music | `src/console.c`, `src/gfx2d.c`, `src/fat.c`, `src/mod.c`, `src/tune.c` | Text console with status line; 2D primitives; FAT12 read/write; MOD/STM player; boot tune |
| ROM monitor | `rom/main.c` | HELP, CLS, TIME, BEEP, KEYB, PLAY, DIR, LOAD, MOD, STOP, DUMP, KEYS, DEMO, BOOT (LX-DOS), 520EX (compatible mode) |
| Booting & Gates | `rom/boot.asm`, `rom/dosgate.asm` | Maps LXDOS.SYS (banks `C0h`–`C2h` of slot 3) into windows 0–2 and provides BDOS/BIOS/ISR gates for .COM programs |
| ABI | `output/bios_abi.asm` | Fixed addresses of the resident drivers; checked via ABI fingerprint when booting LXDOS.SYS |
| LX-DOS | `dos/` | CP/M 2.2 and MSX-DOS 1 compatible OS with LX extensions, line editor (`dos/edit.c`), and P3D 3D demos (`dos/p3de/`) |
| Tests | `dos/test/` | System and hardware test utilities (ENVSYS, SYSTEST, MMUTEST, MAPTEST, TIMTEST, GPU tests, ZEXALL/ZEXDOC) |

---

## The Driver Model

Drivers are exposed through a resident call table (`DRV_VTABLE`), rather than hard-coded entry addresses.

Each driver defines its method layout in `drivers/*/*.asm` (exported to `build/inc/drivers/*.inc` by `tools/geninc`) with C wrappers in `include/drivers/*.h` and `src/drivers/*.c`. Unimplemented methods route to `rom/undefined_method.asm`, failing predictably with `ERR_NOT_SUPPORTED`.

---

## Forking Aleste LX for Your Own Platform

1. Define the memory map and hardware ports in `inc/hardware/memmap.inc` and `inc/hardware/ports_aleste.inc` (`tools/inc2h` automatically generates the matching C headers in `build/include/`).
2. Specify the driver interfaces in `drivers/` and `include/drivers/`.
3. Implement the drivers in Z80 assembly following `inc/bios/drivers.inc`.
4. Implement virtual hardware in `emulator/lx/` (`machine.cpp`) so the emulator matches the target FPGA registers.
5. Write applications against `include/` and `output/bios_abi.asm`.

---

## License

See [`LICENSE`](LICENSE) for licensing information.