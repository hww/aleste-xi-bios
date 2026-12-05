# Aleste LX BIOS (LX.ROM) and LX-DOS (LXDOS.SYS)
#
#   make            ROM + ABI + LX-DOS  ->  output/LX.ROM, output/LXDOS.SYS
#   make rom        only the ROM and its ABI (output/bios_abi.asm)
#   make dos        LX-DOS (needs the ROM's ABI)
#   make disk       the LX-DOS boot floppy (output/LXDOS.DSK, needs python3)
#   make demo       GPUDEMO.COM and GPUDEMO2.COM (dos/demo: the LX-GPU demo and benchmark; needs
#                   the LX-GPU assembler, deps/lx-gpu-rtl/build/asm)
#   make emu        compile emulator
#   make run        compile and run emulator
#   make clean
#
# z88dk: set Z88DK_PATH here or on the command line (make Z88DK_PATH=...), or
# leave zcc in the PATH.
Z88DK_PATH ?= /home/valery/z88dk
export PATH := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

BUILD_DIR  = build
OUTPUT_DIR = output
BUILD      = $(BUILD_DIR)/aleste
ROM        = $(BUILD_DIR)/LX.ROM
ABI        = $(BUILD_DIR)/bios_abi.asm
ABI_ID     = $(BUILD_DIR)/abi_id.inc
DOS_DIR    = $(BUILD_DIR)/dos
DOS        = $(DOS_DIR)/LXDOS.SYS

CC = zcc
# --no-crt: our own crt0 (asm/crt0_aleste.asm); -m: map file (the ABI is
# taken from it)
CFLAGS = +z80 -vn -O3 --no-crt -m -Iinclude -I. -s -clib=sdcc_iy

# ---- ROM: the order matters (sections first, then crt0)
SECTIONS = asm/sections.asm
CRT      = asm/crt0_aleste.asm
FONTS    = fonts/font_win1252.asm
DRIVERS  = \
	bios/errors.asm bios/undefined_method.asm \
	drivers/mmu/mmu.asm drivers/mmu/mmu_mem.asm drivers/mmu/env.asm drivers/crtc/crtc.asm \
	drivers/palette/palette.asm drivers/palette/palette_12b.asm \
	drivers/vbuf/vbuf_16k1b.asm drivers/vbuf/vbuf_64k8b.asm drivers/vbuf/vbuf.asm \
	drivers/audio/aduio_ay8910.asm drivers/audio/audio.asm \
	drivers/int/int.asm drivers/int/int_lx.asm \
	drivers/timer/timer.asm drivers/timer/timer_lx.asm \
	drivers/dma/dma.asm drivers/dma/dma_lx.asm drivers/dma/dma_queue.asm \
	drivers/kbd/kbd.asm drivers/kbd/kbd_lx.asm \
	drivers/snd/snd.asm drivers/snd/snd_ms2.asm bios/irqsave.asm bios/boot.asm bios/dosgate.asm \
	drivers/fdc/fdc.asm drivers/fdc/fdc_765.asm \
	src/drivers/mmu.c src/drivers/mmu_mem.c src/drivers/env.c src/drivers/crtc.c src/drivers/palette.c src/drivers/vbuf8.c \
	src/drivers/vbuf.c src/drivers/audio.c \
	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c src/drivers/dma_queue.c src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c
SOURCES  = src/console.c src/tune.c src/mod.c src/fat.c main.c

# ---- LX-DOS: linked against the ROM's ABI, with its own copy of some C code
DOS_SOURCES = dos/sections.asm dos/crt0_dos.asm $(ABI) \
	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c \
	src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
	src/drivers/vbuf.c src/console.c src/fat.c src/mod.c dos/gfx8.c dos/bdos.c dos/edit.c dos/main.c

# ==============================================================================
# Tests folder
# ==============================================================================
tests: $(ABI)
	cd dos/test/sys && $(CC) +cpm -compiler=sdcc -SO3 envtest.c ../../../$(ABI) -o ENVTEST.COM -create-app
	cd dos/test/sys && $(CC) +cpm -compiler=sdcc -SO3 dmaqtest.c ../../../$(ABI) -o DMAQTEST.COM -create-app
	$(Z88DK_PATH)/bin/z80asm -b -odos/test/sys/MAPTEST.COM dos/test/sys/maptest.asm
	$(Z88DK_PATH)/bin/z80asm -b -odos/test/sys/MAPTEST2.COM dos/test/sys/maptest2.asm
	cd dos/test/mag && $(Z88DK_PATH)/bin/z80asm -b -oMAG.COM mag.asm


# ==============================================================================
# Globals
# ==============================================================================

all: rom dos

rom: $(OUTPUT_DIR)/LX.ROM
dos: $(OUTPUT_DIR)/LXDOS.SYS
disk: tests  $(OUTPUT_DIR)/LXDOS.DSK

# ==============================================================================
# GPUDEMO: the GPU microprograms become C headers (pk_*.h), then a CP/M program
# GPUDEMO2: the same program with the scenes rewritten for channels v2 (dos/demo/gpu2)
# ==============================================================================

GPU_ASM  = deps/lx-gpu-rtl/build/asm
DEMO_SRC = $(wildcard dos/demo/*.c dos/demo/*.h dos/demo/gpu/*.asm dos/demo/gpu/*.inc \
	dos/demo/gpu2/*.asm dos/demo/gpu2/*.inc)

$(GPU_ASM): $(wildcard deps/lx-gpu-rtl/tools/*)
	$(MAKE) -C deps/lx-gpu-rtl asm

demo: dos/demo/GPUDEMO.COM dos/demo/GPUDEMO2.COM
dos/demo/GPUDEMO.COM dos/demo/GPUDEMO2.COM: $(GPU_ASM) $(DEMO_SRC) $(ABI)
	sh dos/demo/build.sh
	cd dos/demo && $(CC) +cpm -compiler=sdcc -SO3 gpudemo.c scenes.c hw.c ../../$(ABI) -o GPUDEMO.COM -create-app
	cd dos/demo && $(CC) +cpm -compiler=sdcc -SO3 -DGPUDEMO2 gpudemo.c scenes.c hw.c ../../$(ABI) -o GPUDEMO2.COM -create-app
	rm -f dos/demo/*.def

# ==============================================================================
# Диск A: загрузочная дискета LX-DOS (output/LXDOS.DSK)
# ==============================================================================
DISK_A_EXEC = \
	dos/test/FILETEST.COM \
	dos/test/HELLO.COM \
	dos/test/MODPLAY.COM \
	dos/test/MSXTEST.COM \
	dos/test/gfx/GFX8TEST.COM \
	dos/test/gfx/TUNNEL.COM \
	dos/test/gfx/VIEW.COM \
	dos/test/gpu/GPUCHW.COM \
	dos/test/gpu/GPUIRQ.COM \
	dos/test/gpu/GPULOOP.COM \
	dos/test/gpu/GPUSPR.COM \
	dos/test/gpu/GPUTEST.COM \
	dos/test/mag/MAG.COM \
	dos/demo/GPUDEMO.COM \
	dos/demo/GPUDEMO2.COM \
	dos/test/sys/DMAQTEST.COM \
	dos/test/sys/ENVTEST.COM \
	dos/test/sys/FDCINT.COM \
	dos/test/sys/MAPTEST.COM \
	dos/test/sys/MAPTEST2.COM \
	dos/test/sys/SYSTEST.COM \
	dos/test/sys/TIMTEST.COM \
	dos/test/sys/VBTEST.COM \
	dos/test/zex/ZEXALL.COM \
	dos/test/zex/ZEXDOC.COM

DISK_A_MUSIC = \
	dos/test/LXDEMO.MOD \
	dos/test/mag/songs/AXELF.STM 

DISK_A_IMAGES = \
	dos/test/gfx/img/EARTH.LXI \
	dos/test/gfx/img/MANDEL.LXI \
	dos/test/gfx/img/NEBULA.LXI \
	dos/test/gfx/img/RISE.LXI

DISK_A_FILES = dos/disk/README.TXT $(DISK_A_EXEC) $(DISK_A_MUSIC) $(DISK_A_IMAGES)

disk: tests $(OUTPUT_DIR)/LXDOS.DSK
$(OUTPUT_DIR)/LXDOS.DSK: $(DOS) $(DISK_A_FILES) tools/make_msxdisk.py
	rm -rf $(BUILD_DIR)/disk
	mkdir -p $(BUILD_DIR)/disk $(OUTPUT_DIR)
	cp $(DOS) $(DISK_A_FILES) $(BUILD_DIR)/disk/
	python3 tools/make_msxdisk.py $(BUILD_DIR)/disk -o $@

# ==============================================================================
# Диск B: музыкальный диск (output/MAGSONGS.DSK)
# ==============================================================================
DISK_B_EXEC = \
	dos/test/mag/MAG.COM

DISK_B_MUSIC = \
	dos/test/mag/songs/AXELF.STM \
	dos/test/mag/songs/CHRUSH.STM \
	dos/test/mag/songs/HEADACHE.STM \
	dos/test/mag/songs/SLL1.STM \
	dos/test/mag/songs/TECHNO1.STM

DISK_B_FILES = $(DISK_B_EXEC) $(DISK_B_MUSIC)

songs: $(OUTPUT_DIR)/MAGSONGS.DSK
$(OUTPUT_DIR)/MAGSONGS.DSK: $(DISK_B_FILES) tools/make_msxdisk.py
	rm -rf $(BUILD_DIR)/songs
	mkdir -p $(BUILD_DIR)/songs $(OUTPUT_DIR)
	cp $(DISK_B_FILES) $(BUILD_DIR)/songs/
	python3 tools/make_msxdisk.py $(BUILD_DIR)/songs -o $@


# ==============================================================================
# INC Folder is proceduraly generated
# ==============================================================================

# --- Generate the tool ---
GENINC = tools/geninc

$(GENINC): tools/geninc.c
	cc -O2 -Wall -Wextra $< -o $@

inc/bios/mmu.inc: drivers/mmu/mmu.asm drivers/mmu/mmu_mem.asm drivers/mmu/env.asm $(GENINC)
	./$(GENINC) -o $@ $(filter %.asm,$^)

inc/bios/palette.inc: drivers/palette/palette.asm drivers/palette/palette_12b.asm $(GENINC)
	./$(GENINC) -o $@ $(filter %.asm,$^)

GEN_INCS = inc/bios/mmu.inc inc/bios/palette.inc

# --- Generate INC Files ---
inc_gen:
	$(MAKE) -C inc

# ==============================================================================
# ROM image (64 KB): each section at its fixed address (see asm/sections.asm)
# ==============================================================================

# --- Generate the tool ---
MKROM = tools/mkrom

$(MKROM): tools/mkrom.c
	cc -O2 -Wall -Wextra $< -o $@

# --- Generate the ROM ---
# N.B. TO CHANGE THE MAP EDIT tools/mkrom.c FILE!
$(ROM) inc_gen $(ABI) $(ABI_ID): $(SECTIONS) $(CRT) $(FONTS) $(DRIVERS) $(SOURCES) $(MKROM)
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $(BUILD) $(SECTIONS) $(CRT) $(FONTS) $(DRIVERS) $(SOURCES)
	./$(MKROM) $(BUILD) $(ROM) $(ABI) $(ABI_ID)

$(ABI) $(ABI_ID): $(ROM)

# LX-DOS: built in its own folder (crt0_dos.asm includes abi_id.inc)
$(DOS): $(ROM) $(DOS_SOURCES) dos/bdos.h dos/gfx8.h dos/edit.h
	rm -rf $(DOS_DIR)
	mkdir -p $(DOS_DIR)
	cp dos/*.c dos/*.h dos/*.asm $(ABI_ID) $(DOS_DIR)/
	cd $(DOS_DIR) && $(CC) +z80 -vn -O3 --no-crt -m -I../../include -I../.. -s -clib=sdcc_iy -DFAT_WRITE -o lxdos \
	    sections.asm crt0_dos.asm ../bios_abi.asm \
	    ../../src/drivers/int.c ../../src/drivers/timer.c ../../src/drivers/dma.c ../../src/drivers/dma_queue.c \
	    ../../src/drivers/kbd.c ../../src/drivers/snd.c ../../src/drivers/fdc.c \
	    ../../src/drivers/vbuf.c ../../src/console.c ../../src/fat.c ../../src/mod.c gfx8.c bdos.c edit.c main.c
	cat $(DOS_DIR)/lxdos_code_crt_start.bin > $@
	head -c $$((0x100 - $$(wc -c < $(DOS_DIR)/lxdos_code_crt_start.bin))) /dev/zero >> $@
	@# the file ends where the BSS starts: crt0_dos.asm clears the BSS
	B=$$(sed -n 's/^__bss_compiler_head *= *\$$\([0-9A-Fa-f]*\).*/\1/p' $(DOS_DIR)/lxdos.map); \
	  head -c $$((0x$$B - 0x100)) $(DOS_DIR)/lxdos_code_compiler.bin >> $@
	@E=$$(sed -n 's/^__BSS_END_tail *= *\$$\([0-9A-Fa-f]*\).*/\1/p' $(DOS_DIR)/lxdos.map); \
	  [ $$((0x$$E)) -le $$((0xBC00)) ] || { echo "LX-DOS ends at $$E: over BC00h (1 KB of stack below C000h)"; exit 1; }; \
	  echo "LX-DOS: code and data to $$(printf %X $$(wc -c < $@))h, BSS to $$E""h"
	@[ "$$(wc -c < $@)" -le 45056 ] || { echo "LXDOS.SYS is over 44 KB (the ROM loads up to 44 KB)"; exit 1; }
	@echo "$@: $$(wc -c < $@) bytes"

$(OUTPUT_DIR)/LX.ROM: $(ROM)
	mkdir -p $(OUTPUT_DIR)
	cp $(ROM) $(ABI) $(OUTPUT_DIR)/

$(OUTPUT_DIR)/LXDOS.SYS: $(DOS)
	mkdir -p $(OUTPUT_DIR)
	cp $(DOS) $(OUTPUT_DIR)/

preprocess:
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -E -o $(BUILD_DIR)/main.i main.c --list

debug_vbuf:
	mkdir -p $(BUILD_DIR)
	$(CC) +z80 -vn -Iinclude -I. -clib=sdcc_iy -E src/drivers/vbuf.c -o $(BUILD_DIR)/vbuf.i
	@echo "Preprocessed file: $(BUILD_DIR)/vbuf.i"



# Emulator (native C++/SDL2)
EMU_DIR = emulator
EMU_BIN = $(EMU_DIR)/build/alestelx
EMU_SRC = $(wildcard $(EMU_DIR)/lx/*.cpp $(EMU_DIR)/lx/*.h $(EMU_DIR)/CMakeLists.txt \
                     deps/lx-gpu-rtl/emul/*.cpp deps/lx-gpu-rtl/emul/*.h)

emu: $(EMU_BIN)
$(EMU_BIN): $(EMU_SRC)
	cmake -S $(EMU_DIR) -B $(EMU_DIR)/build
	cmake --build $(EMU_DIR)/build -j

run: rom disk emu
	./$(EMU_BIN) -a $(OUTPUT_DIR)/LXDOS.DSK --keyboard us $(OUTPUT_DIR)/LX.ROM

clean:
	rm -rf $(BUILD_DIR) $(OUTPUT_DIR) $(EMU_DIR)/build

.PHONY: all rom dos disk songs demo emu clean preprocess debug_vbuf
