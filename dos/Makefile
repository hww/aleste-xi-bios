# ==============================================================================
# LX-DOS (LXDOS.SYS), System Tests, Demos & Floppy Disk Images (.DSK)
# ==============================================================================

Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC     = zcc
Z80ASM = $(Z88DK_PATH)/bin/z80asm

ROOT_DIR   = ..
BUILD_DIR  = $(ROOT_DIR)/build
OUTPUT_DIR = $(ROOT_DIR)/output
DOS_DIR    = $(BUILD_DIR)/dos

MKDOS  = $(ROOT_DIR)/tools/mkdos
MKDISK = $(ROOT_DIR)/tools/make_msxdisk.py

ABI    = $(BUILD_DIR)/bios_abi.asm
ABI_ID = $(BUILD_DIR)/abi_id.inc
DOS    = $(DOS_DIR)/LXDOS.SYS

# Shared kernel C drivers from root src/
SHARED_C = \
	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c src/drivers/dma_queue.c \
	src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
	src/drivers/vbuf.c src/console.c src/fat.c src/mod.c

DOS_C    = gfx8.c bdos.c edit.c main.c
DOS_HDR  = bdos.h gfx8.h edit.h
DOS_ASM  = sections.asm crt0_dos.asm
DOS_DEPS = $(ABI) $(ABI_ID) $(DOS_ASM) $(DOS_C) $(DOS_HDR) $(addprefix $(ROOT_DIR)/,$(SHARED_C))

# GPU Demo & P3D Engine sources
GPU_ASM  = $(ROOT_DIR)/deps/lx-gpu-rtl/build/asm
DEMO_SRC = $(wildcard demo/*.c demo/*.h demo/gpu/*.asm demo/gpu/*.inc demo/gpu2/*.asm demo/gpu2/*.inc)
P3DE_SRC = $(wildcard p3de/*.c p3de/*.h p3de/gpu/*.asm p3de/Makefile)

# Floppy Disk A (Bootable LX-DOS)
DISK_A_EXEC = \
	test/FILETEST.COM test/HELLO.COM test/MODPLAY.COM test/MSXTEST.COM \
	test/gfx/GFX8TEST.COM test/gfx/TUNNEL.COM test/gfx/VIEW.COM \
	test/gpu/GPUCHW.COM test/gpu/GPUIRQ.COM test/gpu/GPULOOP.COM \
	test/gpu/GPUSPR.COM test/gpu/GPUTEST.COM \
	test/mag/MAG.COM \
	demo/GPUDEMO.COM demo/GPUDEMO2.COM \
	p3de/P3DTEST.COM \
	test/sys/DMAQTEST.COM test/sys/ENVTEST.COM test/sys/FDCINT.COM \
	test/sys/MAPTEST.COM test/sys/MAPTEST2.COM test/sys/SYSTEST.COM \
	test/sys/TIMTEST.COM test/sys/VBTEST.COM \
	test/zex/ZEXALL.COM test/zex/ZEXDOC.COM

DISK_A_MUSIC  = test/LXDEMO.MOD test/mag/songs/AXELF.STM
DISK_A_IMAGES = test/gfx/img/EARTH.LXI test/gfx/img/MANDEL.LXI \
                test/gfx/img/NEBULA.LXI test/gfx/img/RISE.LXI
DISK_A_FILES  = disk/README.TXT $(DISK_A_EXEC) $(DISK_A_MUSIC) $(DISK_A_IMAGES)

# Floppy Disk B (Music Disk)
DISK_B_FILES = \
	test/mag/MAG.COM \
	test/mag/songs/AXELF.STM test/mag/songs/CHRUSH.STM \
	test/mag/songs/HEADACHE.STM test/mag/songs/SLL1.STM \
	test/mag/songs/TECHNO1.STM

.PHONY: all dos tests demo p3de disk songs clean

all: dos

dos: $(OUTPUT_DIR)/LXDOS.SYS
disk: tests $(OUTPUT_DIR)/LXDOS.DSK
songs: $(OUTPUT_DIR)/MAGSONGS.DSK
demo: demo/GPUDEMO.COM demo/GPUDEMO2.COM
p3de: p3de/P3DTEST.COM

# ------------------------------------------------------------------------------
# LXDOS.SYS Binary (built via tools/mkdos)
# ------------------------------------------------------------------------------
$(DOS): $(DOS_DEPS)
	$(MAKE) -C $(ROOT_DIR)/tools mkdos
	rm -rf $(DOS_DIR)
	mkdir -p $(DOS_DIR)
	cp $(DOS_C) $(DOS_HDR) $(DOS_ASM) $(ABI_ID) $(DOS_DIR)/
	cd $(DOS_DIR) && $(CC) +z80 -vn -O3 --no-crt -m -I../../include -I../.. -s -clib=sdcc_iy -DFAT_WRITE -o lxdos \
		$(DOS_ASM) ../bios_abi.asm $(addprefix ../../,$(SHARED_C)) $(DOS_C)
	$(MKDOS) $(DOS_DIR)/lxdos $@

$(OUTPUT_DIR)/LXDOS.SYS: $(DOS)
	mkdir -p $(OUTPUT_DIR)
	cp $(DOS) $(OUTPUT_DIR)/

# ------------------------------------------------------------------------------
# System & Sound Tests (*.COM)
# ------------------------------------------------------------------------------
tests: $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 envtest.c ../../../build/bios_abi.asm -o ENVTEST.COM -create-app
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 dmaqtest.c ../../../build/bios_abi.asm -o DMAQTEST.COM -create-app
	$(Z80ASM) -b -otest/sys/MAPTEST.COM test/sys/maptest.asm
	$(Z80ASM) -b -otest/sys/MAPTEST2.COM test/sys/maptest2.asm
	cd test/mag && $(Z80ASM) -b -oMAG.COM mag.asm

# ------------------------------------------------------------------------------
# LX-GPU Demos & P3D Engine (GPUDEMO.COM, GPUDEMO2.COM, P3DTEST.COM)
# ------------------------------------------------------------------------------
$(GPU_ASM): $(wildcard $(ROOT_DIR)/deps/lx-gpu-rtl/tools/*)
	$(MAKE) -C $(ROOT_DIR)/deps/lx-gpu-rtl asm

demo/GPUDEMO.COM demo/GPUDEMO2.COM: $(GPU_ASM) $(DEMO_SRC) $(ABI)
	sh demo/build.sh
	cd demo && $(CC) +cpm -compiler=sdcc -SO3 gpudemo.c scenes.c hw.c ../../build/bios_abi.asm -o GPUDEMO.COM -create-app
	cd demo && $(CC) +cpm -compiler=sdcc -SO3 -DGPUDEMO2 gpudemo.c scenes.c hw.c ../../build/bios_abi.asm -o GPUDEMO2.COM -create-app
	rm -f demo/*.def

p3de/P3DTEST.COM: $(GPU_ASM) $(P3DE_SRC) $(ABI)
	$(MAKE) -C p3de

# ------------------------------------------------------------------------------
# Floppy Disk Images (.DSK)
# ------------------------------------------------------------------------------
$(OUTPUT_DIR)/LXDOS.DSK: $(OUTPUT_DIR)/LXDOS.SYS $(DISK_A_FILES) $(MKDISK)
	rm -rf $(BUILD_DIR)/disk
	mkdir -p $(BUILD_DIR)/disk $(OUTPUT_DIR)
	cp $(OUTPUT_DIR)/LXDOS.SYS $(DISK_A_FILES) $(BUILD_DIR)/disk/
	python3 $(MKDISK) $(BUILD_DIR)/disk -o $@

$(OUTPUT_DIR)/MAGSONGS.DSK: $(DISK_B_FILES) $(MKDISK)
	rm -rf $(BUILD_DIR)/songs
	mkdir -p $(BUILD_DIR)/songs $(OUTPUT_DIR)
	cp $(DISK_B_FILES) $(BUILD_DIR)/songs/
	python3 $(MKDISK) $(BUILD_DIR)/songs -o $@

clean:
	rm -rf $(DOS_DIR) $(BUILD_DIR)/disk $(BUILD_DIR)/songs
	rm -f $(OUTPUT_DIR)/LXDOS.SYS $(OUTPUT_DIR)/LXDOS.DSK $(OUTPUT_DIR)/MAGSONGS.DSK
	rm -f test/sys/ENVTEST.COM test/sys/DMAQTEST.COM test/sys/MAPTEST.COM test/sys/MAPTEST2.COM
	rm -f test/mag/MAG.COM demo/GPUDEMO.COM demo/GPUDEMO2.COM
	$(MAKE) -C p3de clean
