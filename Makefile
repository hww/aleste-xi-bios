# ==============================================================================
# Aleste LX BIOS (LX.ROM) — Root Build System
# ==============================================================================
# Targets:
#   make          Build ROM + ABI + LX-DOS -> output/LX.ROM, output/LXDOS.SYS
#   make rom      Build only BIOS ROM and its ABI (output/bios_abi.asm)
#   make dos      Build LX-DOS (requires ROM ABI)
#   make disk     Build LX-DOS boot floppy image (output/LXDOS.DSK)
#   make songs    Build music floppy image (output/MAGSONGS.DSK)
#   make demo     Build LX-GPU demos (GPUDEMO.COM, GPUDEMO2.COM)
#   make p3de     Build P3D Engine test (P3DTEST.COM)
#   make tests    Build system test utilities (*.COM)
#   make emu      Build native C++/SDL2 emulator
#   make run      Build everything and launch emulator
#   make clean    Remove all build artifacts, generated headers, and host tools
# ==============================================================================

# Default goal: `make` builds everything even though some file rules (e.g. the
# GPU firmware below) come before `all:`.
.DEFAULT_GOAL := all
# A recipe that fails never leaves a half-written target behind.
.DELETE_ON_ERROR:

Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC     = zcc
CFLAGS = +z80 -vn -O3 --no-crt -m -Iinclude -I. -s -clib=sdcc_iy

BUILD_DIR  = build
OUTPUT_DIR = output
BUILD      = $(BUILD_DIR)/aleste

ROM    = $(BUILD_DIR)/LX.ROM
ABI    = $(BUILD_DIR)/bios_abi.asm
ABI_ID = $(BUILD_DIR)/abi_id.inc

EMU_DIR = emulator
EMU_BIN = $(EMU_DIR)/build/alestelx

GPU_DEPS_DIR = deps/lx-gpu-rtl
GPU_BOOT_HEX = $(GPU_DEPS_DIR)/boot/bootloader.hex
GPU_ASM_BIN  = $(GPU_DEPS_DIR)/build/asm

# ------------------------------------------------------------------------------
# BIOS ROM Sources (Order matters: sections first, then crt0)
# ------------------------------------------------------------------------------
SECTIONS = asm/sections.asm
CRT      = asm/crt0_aleste.asm
FONTS    = fonts/font_win1252.asm

DRIVERS = \
	bios/errors.asm bios/undefined_method.asm \
	drivers/mmu/mmu.asm drivers/mmu/mmu_mem.asm drivers/mmu/mmu_copy.asm drivers/mmu/env.asm \
	drivers/ovl/ovl.asm \
	drivers/crtc/crtc.asm \
	drivers/palette/palette.asm drivers/palette/palette_12b.asm \
	drivers/vbuf/vbuf_16k1b.asm drivers/vbuf/vbuf_64k8b.asm drivers/vbuf/vbuf.asm \
	drivers/audio/aduio_ay8910.asm drivers/audio/audio.asm \
	drivers/int/int.asm drivers/int/int_lx.asm \
	drivers/timer/timer.asm drivers/timer/timer_lx.asm \
	drivers/dma/dma.asm drivers/dma/dma_lx.asm drivers/dma/dma_queue.asm \
	drivers/gpu/gpu.asm drivers/display/display.asm drivers/screen/screen.asm \
	drivers/kbd/kbd.asm drivers/kbd/kbd_lx.asm \
	drivers/snd/snd.asm drivers/snd/snd_ms2.asm \
	bios/irqsave.asm bios/boot.asm bios/dosgate.asm \
	drivers/fdc/fdc.asm drivers/fdc/fdc_765.asm \
	src/drivers/mmu.c src/drivers/mmu_mem.c src/drivers/env.c \
	src/drivers/crtc.c src/drivers/palette.c src/drivers/vbuf8.c \
	src/drivers/vbuf.c src/drivers/audio.c \
	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c \
	src/drivers/dma_queue.c src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
	src/drivers/gpu.c src/drivers/display.c src/drivers/screen.c

SOURCES = src/console.c src/tune.c src/mod.c src/fat.c main.c
HEADERS = $(wildcard include/*.h include/drivers/*.h include/bios/*.h)

# ------------------------------------------------------------------------------
# GPU
# ------------------------------------------------------------------------------

GPU_FW_SRC = $(wildcard drivers/gpu/fw/*.asm drivers/gpu/fw/*.inc)
GPU_FW_INC = $(BUILD_DIR)/p3de_fw.inc

# The asm tool prints the firmware as a C array; turn it into "db" lines.
# python3 if there is one, otherwise awk (the z88dk/z88dk docker image used by
# CI has no python3). Both give byte-identical output.
PK2DB_PY  = python3 -c 'import sys, re; nums=[int(x,0) for x in re.findall(r"0x[0-9a-fA-F]+|\b\d+\b", sys.stdin.read().split("{",1)[1])]; print("\n".join(f"    db 0x{w&0xFF:02X}, 0x{(w>>8)&0xFF:02X}" for w in nums))'
PK2DB_AWK = awk -f tools/pk2db.awk
GPU_FW_ASM = ./$(GPU_ASM_BIN) drivers/gpu/fw/main.asm -c pk_p3de -e 0x0020

$(GPU_FW_INC): $(GPU_FW_SRC) $(GPU_ASM_BIN) tools/pk2db.awk
	mkdir -p $(BUILD_DIR)
	@if command -v python3 >/dev/null 2>&1; then \
		echo "p3de_fw.inc: python3"; $(GPU_FW_ASM) | $(PK2DB_PY) > $@; \
	elif command -v awk >/dev/null 2>&1; then \
		echo "p3de_fw.inc: awk"; $(GPU_FW_ASM) | $(PK2DB_AWK) > $@; \
	else \
		echo "error: $@ needs python3 or awk" >&2; exit 1; \
	fi
	@test -s $@ || { echo "error: $@ came out empty" >&2; exit 1; }

# ------------------------------------------------------------------------------
# Emulator
# ------------------------------------------------------------------------------

EMU_SRC = $(wildcard $(EMU_DIR)/lx/*.cpp $(EMU_DIR)/lx/*.h $(EMU_DIR)/CMakeLists.txt \
                     $(GPU_DEPS_DIR)/emul/*.cpp $(GPU_DEPS_DIR)/emul/*.h) $(GPU_BOOT_HEX)

# ------------------------------------------------------------------------------
# Primary Phony Targets
# ------------------------------------------------------------------------------
.PHONY: all rom dos disk songs tests demo p3de emu run clean tools inc preprocess debug_vbuf p3pack

all: rom dos

rom: $(OUTPUT_DIR)/LX.ROM

dos: $(ABI) $(ABI_ID)
	$(MAKE) -C dos dos

disk: $(ABI) $(ABI_ID) $(GPU_ASM_BIN) $(GPU_BOOT_HEX)
	$(MAKE) -C dos disk

songs:
	$(MAKE) -C dos songs

tests: $(ABI) $(GPU_ASM_BIN)
	$(MAKE) -C dos tests

demo: $(ABI) $(GPU_ASM_BIN)
	$(MAKE) -C dos demo

p3de: $(ABI) $(GPU_ASM_BIN)
	$(MAKE) -C dos p3de

emu: $(GPU_BOOT_HEX) $(EMU_BIN)

run: rom disk emu
	./$(EMU_BIN) -a $(OUTPUT_DIR)/LXDOS.DSK --keyboard us $(OUTPUT_DIR)/LX.ROM

# ------------------------------------------------------------------------------
# Sub-projects & BIOS ROM Build
# ------------------------------------------------------------------------------
tools:
	$(MAKE) -C tools

inc: tools
	$(MAKE) -C inc

p3pack:
	$(MAKE) -C tools/p3pack

$(GPU_ASM_BIN): $(wildcard $(GPU_DEPS_DIR)/tools/*.cpp $(GPU_DEPS_DIR)/tools/*.h)
	$(MAKE) -C $(GPU_DEPS_DIR) asm

$(GPU_BOOT_HEX): $(wildcard $(GPU_DEPS_DIR)/boot/*.asm) $(GPU_ASM_BIN)
	mkdir -p $(dir $@)
	./$(GPU_ASM_BIN) $(GPU_DEPS_DIR)/boot/bootloader.asm > $@

$(ROM): $(SECTIONS) $(CRT) $(FONTS) $(DRIVERS) $(SOURCES) $(HEADERS) $(GPU_FW_INC)
	$(MAKE) -C tools
	$(MAKE) -C inc
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $(BUILD) $(SECTIONS) $(CRT) $(FONTS) $(DRIVERS) $(SOURCES)
	./tools/mkrom $(BUILD) $(ROM) $(ABI) $(ABI_ID)

$(ABI) $(ABI_ID): $(ROM)

$(OUTPUT_DIR)/LX.ROM: $(ROM)
	mkdir -p $(OUTPUT_DIR)
	cp $(ROM) $(ABI) $(OUTPUT_DIR)/

# ------------------------------------------------------------------------------
# Native Emulator & Debug Helpers
# ------------------------------------------------------------------------------
$(EMU_BIN): $(EMU_SRC) $(GPU_BOOT_HEX)
	cmake -S $(EMU_DIR) -B $(EMU_DIR)/build
	cmake --build $(EMU_DIR)/build -j

preprocess:
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -E -o $(BUILD_DIR)/main.i main.c --list

debug_vbuf:
	mkdir -p $(BUILD_DIR)
	$(CC) +z80 -vn -Iinclude -I. -clib=sdcc_iy -E src/drivers/vbuf.c -o $(BUILD_DIR)/vbuf.i
	@echo "Preprocessed file: $(BUILD_DIR)/vbuf.i"

clean:
	rm -rf $(BUILD_DIR) $(OUTPUT_DIR) $(EMU_DIR)/build $(GPU_BOOT_HEX)
	$(MAKE) -C $(GPU_DEPS_DIR) clean
	$(MAKE) -C dos clean
	$(MAKE) -C inc clean
	$(MAKE) -C tools clean
	$(MAKE) -C p3pack clean
