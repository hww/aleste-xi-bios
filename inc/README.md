
# Assembly Language Include Folder

This directory contains header (.inc) files for the Aleste LX BIOS and drivers.

Directory Structure

• hardware/ — Hand-written hardware specifications, I/O port definitions, and memory map constants (ports_aleste.inc, memory_aleste.inc, ports_cpc.inc). Do not delete or overwrite.
• bios/ — Core BIOS contracts and error codes (drivers.inc, errors.inc), plus procedurally generated headers (e.g., undefined_method.inc).
• drivers/ — Procedurally generated driver interfaces (audio.inc, crtc.inc, dma_queue.inc, mmu.inc, palette.inc, vbuf.inc). Contains extern declarations automatically extracted from PUBLIC symbols in ../drivers/**/*.asm. Do not edit these files manually.

Building

To generate or update the procedural .inc files from the driver assembly sources, run:

```bash
make
```

To remove all generated headers:

```bash
make clean
```

