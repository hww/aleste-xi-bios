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
CFLAGS = +z80 -vn -O3 --list --c-code-in-asm --no-crt -Iinclude -I$(BUILD_DIR)/include -I$(BUILD_DIR) -I$(BUILD_DIR)/inc -Ca-I$(BUILD_DIR)/inc -Ca-Iinc -I. -clib=sdcc_iy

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
SECTIONS = rom/sections.asm
CRT      = rom/crt0.asm
FONTS    = fonts/font_win1252.asm

DRIVERS = \
	rom/errors.asm rom/undefined_method.asm \
	drivers/mmu/mmu.asm drivers/mmu/mmu_mem.asm drivers/mmu/mmu_copy.asm drivers/mmu/env.asm drivers/sched/sched.asm \
	drivers/ovl/ovl.asm \
	drivers/crtc/crtc.asm \
	drivers/palette/palette.asm drivers/palette/palette_12b.asm \
	drivers/audio/aduio_ay8910.asm drivers/audio/audio.asm \
	drivers/int/int.asm drivers/int/int_lx.asm \
	drivers/timer/timer.asm drivers/timer/timer_lx.asm \
	drivers/dma/dma.asm drivers/dma/dma_lx.asm drivers/dma/dma_queue.asm \
	drivers/gpu/gpu.asm drivers/display/display.asm drivers/screen/screen.asm \
	drivers/kbd/kbd.asm drivers/kbd/kbd_lx.asm \
	drivers/snd/snd.asm drivers/snd/snd_ms2.asm \
	rom/irqsave.asm rom/boot.asm rom/dosgate.asm \
	drivers/fdc/fdc.asm drivers/fdc/fdc_765.asm \
	src/drivers/mmu.c src/drivers/mmu_mem.c src/drivers/env.c \
	src/drivers/crtc.c src/drivers/palette.c src/drivers/audio.c \
	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c \
	src/drivers/dma_queue.c src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
	src/drivers/gpu.c src/drivers/display.c src/drivers/screen.c src/drivers/font.c

SOURCES = src/gfx2d.c src/console.c src/tune.c src/mod.c src/fat.c rom/main.c
HEADERS = $(wildcard include/*.h include/drivers/*.h include/bios/*.h)

# ------------------------------------------------------------------------------
# GPU
# ------------------------------------------------------------------------------

GPU_FW_SRC  = $(wildcard drivers/gpu/fw/*.asm drivers/gpu/fw/*.inc)
GPU_FW_INC  = $(BUILD_DIR)/p3de_fw.inc
GPU_VEC_H   = $(BUILD_DIR)/gpu_vec.h
GPU_VEC_INC = $(BUILD_DIR)/p3de_vec.inc

$(GPU_FW_INC) $(GPU_VEC_H) $(GPU_VEC_INC): $(GPU_FW_SRC) $(GPU_ASM_BIN)
	mkdir -p $(BUILD_DIR)
	./$(GPU_ASM_BIN) drivers/gpu/fw/main.asm -z __gpu_default_fw_blob -e 0x0020 \
		-sz $(GPU_VEC_INC) -sc $(GPU_VEC_H) -n gpu_vec > $(GPU_FW_INC)

# ------------------------------------------------------------------------------
# Emulator
# ------------------------------------------------------------------------------

EMU_SRC = $(wildcard $(EMU_DIR)/lx/*.cpp $(EMU_DIR)/lx/*.h $(EMU_DIR)/CMakeLists.txt \
                     $(GPU_DEPS_DIR)/emul/*.cpp $(GPU_DEPS_DIR)/emul/*.h) $(GPU_BOOT_HEX)

# ------------------------------------------------------------------------------
# Primary Phony Targets
# ------------------------------------------------------------------------------
.PHONY: all rom dos disk songs tests demo p3de emu run clean tools inc preprocess p3pack

all: rom dos

rom: $(OUTPUT_DIR)/LX.ROM

dos: $(ABI) $(ABI_ID)
	$(MAKE) -C dos dos

DBG_MAPS = $(BUILD_DIR)/aleste.map $(BUILD_DIR)/dos/lxdos.map \
           $(BUILD_DIR)/dos/test/sys/SCRTEST.map \
           $(BUILD_DIR)/dos/p3de/P3LINES.map \
           $(BUILD_DIR)/dos/p3de/P3GAME.map

$(BUILD_DIR)/dbg.json: $(DBG_MAPS)
	$(MAKE) -C tools mkdbg
	./tools/mkdbg -o $@ \
		--mod $(BUILD_DIR)/aleste.map $(BUILD_DIR) 0x000000 \
		--mod $(BUILD_DIR)/dos/lxdos.map $(BUILD_DIR)/dos 0xF00000 \
		--mod $(BUILD_DIR)/dos/test/sys/SCRTEST.map $(BUILD_DIR)/dos/test/sys/scrtest.c.lis 0xF40000 \
		--mod $(BUILD_DIR)/dos/p3de/P3LINES.map $(BUILD_DIR)/dos/p3de/p3lines.c.lis 0xF40000 \
		--mod $(BUILD_DIR)/dos/p3de/P3GAME.map $(BUILD_DIR)/dos/p3de/p3game.c.lis 0xF40000

disk: rom $(ABI) $(ABI_ID) $(GPU_ASM_BIN) $(GPU_BOOT_HEX) $(GPU_VEC_H)
	$(MAKE) -C dos disk
	$(MAKE) $(BUILD_DIR)/dbg.json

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
	$(MAKE) -C inc OUT_DIR=../$(BUILD_DIR)/inc

p3pack: $(GPU_VEC_H)
	$(MAKE) -C tools/p3pack

$(GPU_ASM_BIN): $(wildcard $(GPU_DEPS_DIR)/tools/*.cpp $(GPU_DEPS_DIR)/tools/*.h)
	$(MAKE) -C $(GPU_DEPS_DIR) asm

$(GPU_BOOT_HEX): $(wildcard $(GPU_DEPS_DIR)/boot/*.asm) $(GPU_ASM_BIN)
	mkdir -p $(dir $@)
	./$(GPU_ASM_BIN) $(GPU_DEPS_DIR)/boot/bootloader.asm > $@

# ------------------------------------------------------------------------------

ALL_SRC = $(SECTIONS) $(CRT) $(FONTS) $(DRIVERS) $(SOURCES)
OBJS    = $(patsubst %.c,$(BUILD_DIR)/%.o,$(patsubst %.asm,$(BUILD_DIR)/%.o,$(ALL_SRC)))

$(BUILD_DIR)/%.o: %.asm | inc
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
	@mv -f $(<).lis $(@:.o=.asm.lis)

$(BUILD_DIR)/%.o: %.c $(HEADERS) | inc
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
	sed -i '1,3d' $(<).lis
	mv -f $(<).lis $(@:.o=.c.lis)

GPU_USERS = \
	$(BUILD_DIR)/drivers/gpu/gpu.o \
	$(BUILD_DIR)/src/drivers/gpu.o \
	$(BUILD_DIR)/src/drivers/display.o \
	$(BUILD_DIR)/src/drivers/screen.o

$(GPU_USERS): $(GPU_FW_INC) $(GPU_VEC_H) $(GPU_VEC_INC)

$(ROM): $(OBJS)
	$(MAKE) -C tools
	$(MAKE) -C inc OUT_DIR=../$(BUILD_DIR)/inc
	$(CC) +z80 -vn --no-crt -m -clib=sdcc_iy -o $(BUILD) $(OBJS)
	./tools/mkrom $(BUILD) $(ROM) $(ABI) $(ABI_ID)

# ------------------------------------------------------------------------------

$(ABI) $(ABI_ID): $(ROM)

$(OUTPUT_DIR)/LX.ROM: $(ROM)
	mkdir -p $(OUTPUT_DIR)
	cp $(ROM) $(ABI) $(OUTPUT_DIR)/

# ------------------------------------------------------------------------------
# Native Emulator & Debug Helpers
# ------------------------------------------------------------------------------
$(EMU_BIN): $(EMU_SRC) $(GPU_BOOT_HEX)
	cmake -S $(EMU_DIR) -B $(EMU_DIR)/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	cmake --build $(EMU_DIR)/build -j


preprocess:
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -E -o $(BUILD_DIR)/main.i rom/main.c --list


clean:
	rm -rf $(BUILD_DIR) $(OUTPUT_DIR) $(EMU_DIR)/build $(GPU_BOOT_HEX)
	$(MAKE) -C $(GPU_DEPS_DIR) clean
	$(MAKE) -C dos clean
	$(MAKE) -C inc clean
	$(MAKE) -C tools clean
	$(MAKE) -C tools/p3pack clean
