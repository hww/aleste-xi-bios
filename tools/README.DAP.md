# Aleste DAP

Debug Adapter for the **Aleste LX**. It lets you debug firmware, the OS kernel and user programs from Visual Studio Code through GDB, with several modules loaded at the same time.

## Contents

- [Aleste DAP](#aleste-dap)
  - [Contents](#contents)
  - [Overview](#overview)
  - [Module types and the `base` rule](#module-types-and-the-base-rule)
  - [Configuration reference](#configuration-reference)
  - [Example configuration](#example-configuration)
  - [Launch task](#launch-task)
  - [Common pitfalls](#common-pitfalls)

## Overview

`aleste-dap` works in the single 24-bit physical address space of the Aleste LX (`0x000000`..`0xFFFFFF`). It can debug several modules at once. Each module is described by one entry in the `modules` array of `.vscode/launch.json`.

For every module the adapter reads a linker `.map` file (symbols and addresses) and, optionally, `.lis` listing files (source line information). Everything is then translated into physical addresses, so breakpoints from all modules work in the same session.

## Module types and the `base` rule

The adapter distinguishes two kinds of modules by the **high byte (bits [23:16])** of the addresses in the `.map` file.

| Module type | How to recognise it | `base` value | Typical examples |
| --- | --- | --- | --- |
| **24-bit module** | The binary is already linked with explicit 24-bit sections. | `"0x0"` | ROM (`$C0xxxx`), overlays (`$B0xxxx`..`$B3xxxx`), OS kernel (`$F0xxxx`) |
| **Flat 16-bit module** | The program is built for the Z80 16-bit window (`$0000`..`$FFFF`), so the high byte is `0x00`. | The 24-bit physical load address | `.COM` programs for CP/M or LX-DOS, loaded into the TPA (for example `"0xF40000"`) |

How the physical address is calculated:

```text
24-bit module:        physical = address from .map
Flat 16-bit module:   physical = base + address from .map
```

> **Important:** for 24-bit modules `base` must be `"0x0"`. The addresses in the `.map` file are already physical, and adding a base would count the offset twice.

## Configuration reference

Each entry in the `modules` array supports these fields:

| Field | Description |
| --- | --- |
| `map` | Path to the linker `.map` file of the module. |
| `dir` | Path to the build folder with `.lis` files, **or** to one specific `.lis` file. Use a specific file when several `.COM` programs live in the same folder and have overlapping addresses in the TPA. |
| `base` | 24-bit base address, see [the rule above](#module-types-and-the-base-rule). |

Top-level option:

| Field | Description |
| --- | --- |
| `dataSections` | List of data sections (`bss_compiler`, `data_compiler`, `DRV_DATA`, ...). They are excluded from the code line table when breakpoints are placed, so a breakpoint is never matched to a data address. |

## Example configuration

`.vscode/launch.json`:

```json
{
    "name": "Debug Aleste LX (24-bit + LX-DOS)",
    "type": "aleste",
    "request": "launch",
    "preLaunchTask": "start-alestelx-gdb-dos",
    "workspaceRoot": "${workspaceFolder}",
    "host": "127.0.0.1",
    "port": 2345,
    "modules": [
        { "map": "build/aleste.map", "dir": "build", "base": "0x0" },
        { "map": "dos/p3de/P3TEST.map", "dir": "dos/p3de/p3test.c.lis", "base": "0xF40000" }
    ],
    "dataSections": [
        "bss_compiler", "data_compiler", "rodata_compiler",
        "bss_crt", "data_crt", "rodata_crt",
        "DRV_DATA", "DRV_KSTACK", "IGNORE"
    ]
}
```

This configuration loads two modules:

1. **The system image** (`build/aleste.map`): ROM, overlays and kernel are linked with 24-bit addresses, so `base` is `"0x0"`.
2. **A LX-DOS program** (`P3TEST`): a flat 16-bit `.COM` program loaded at the start of the TPA (`0xF40000`). `dir` points to one `.lis` file, which avoids confusion with other programs in the same folder.

## Launch task

`preLaunchTask` runs before the debug session starts. It builds the project, starts the emulator with a GDB server and waits until the port is open.

`.vscode/tasks.json`:

```json
{
    "label": "start-alestelx-gdb-dos",
    "type": "shell",
    "dependsOn": ["build", "build-disk", "build alestelx"],
    "dependsOrder": "sequence",
    "command": "pkill -9 -x alestelx 2>/dev/null || true; sleep 0.2; nohup ./emulator/build/alestelx --sym build/aleste.map --gdb 2345 -a output/LXDOS.DSK --keyboard us output/LX.ROM >/tmp/alestelx.log 2>&1 </dev/null & for i in $(seq 1 100); do ss -ltn | grep -q ':2345 ' && exit 0; sleep 0.1; done; exit 1",
    "problemMatcher": []
}
```

What the task does:

1. Runs the `build`, `build-disk` and `build alestelx` tasks in sequence.
2. Stops any previously running `alestelx` emulator instance.
3. Starts the emulator in the background with these options:
   - `--sym build/aleste.map`: loads the symbol map.
   - `--gdb 2345`: opens a GDB server on port 2345 (must match `port` in `launch.json`).
   - `-a output/LXDOS.DSK`: attaches the LX-DOS disk image as drive A.
   - `--keyboard us`: selects the US keyboard layout.
   - `output/LX.ROM`: the ROM image to run.
4. Waits up to 10 seconds for port 2345 to start listening. If it does not, the task fails with exit code 1.

Emulator output goes to `/tmp/alestelx.log`, which is the first place to look if the debugger cannot connect.

> The task uses `pkill` and `ss`, so it is meant for Linux.

## Common pitfalls

- **Breakpoints land in the wrong place for a 24-bit module.** Check that `base` is `"0x0"`. A non-zero value shifts addresses twice.
- **Breakpoints of a `.COM` program do not hit.** Check that `base` matches the real load address of the program in the TPA.
- **Several programs in one folder interfere with each other.** Set `dir` to the specific `.lis` file instead of the folder.
- **The debugger cannot connect.** Check `/tmp/alestelx.log` and make sure `port` in `launch.json` matches the `--gdb` port in the task.