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
MKDISK = $(ROOT_DIR)/tools/msxdisk/make_msxdisk

ABI    = $(BUILD_DIR)/bios_abi.asm
ABI_ID = $(BUILD_DIR)/abi_id.inc
DOS    = $(DOS_DIR)/LXDOS.SYS

# Shared kernel C drivers from root src/
#SHARED_C = \
#	src/drivers/mmu.c \
#	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c src/drivers/dma_queue.c \
#	src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
#	src/drivers/font.c src/gfx2d.c src/console.c src/fat.c src/mod.c src/drivers/screen.c \
#	src/drivers/display.c

SHARED_C = \
	src/drivers/int.c src/drivers/timer.c src/drivers/dma.c \
	src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
	src/drivers/font.c src/gfx2d.c src/console.c src/fat.c src/mod.c \
	src/drivers/screen.c src/drivers/display.c


DOS_C    = gfx8.c bdos.c edit.c main.c
DOS_HDR  = bdos.h gfx8.h edit.h
DOS_ASM  = sections.asm crt0_dos.asm
DOS_DEPS = $(ABI) $(ABI_ID) $(DOS_ASM) $(DOS_C) $(DOS_HDR) $(addprefix $(ROOT_DIR)/,$(SHARED_C))

GPU_ASM  = $(ROOT_DIR)/deps/lx-gpu-rtl/build/asm
SYS_COMS = test/sys/ENVTEST.COM test/sys/MMUTEST.COM test/sys/MEMTEST.COM test/sys/SEGCOPY.COM test/sys/ENVSYS.COM test/sys/DMAQTEST.COM test/sys/MAPTEST.COM test/sys/MAPTEST2.COM

# Floppy Disk A (Bootable LX-DOS)
# Floppy Disk A (Bootable LX-DOS)
DISK_A_EXEC = \
	test/FILETEST.COM test/HELLO.COM test/MODPLAY.COM test/MSXTEST.COM \
	test/gfx/GFX8TEST.COM test/gfx/TUNNEL.COM test/gfx/VIEW.COM \
	test/gpu/GPUCHW.COM test/gpu/GPUIRQ.COM test/gpu/GPULOOP.COM \
	test/gpu/GPUSPR.COM test/gpu/GPUTEST.COM \
	test/mag/MAG.COM \
	demo/GPUDEMO.COM demo/GPUDEMO2.COM \
	p3de/P3TEST.COM p3de/P3GAME.COM p3de/P3LINES.COM p3de/P3TRIS.COM p3de/P3MATH.COM p3de/p3game.bnk p3de/P3FX.COM p3de/P3SCROLL.COM \
	$(SYS_COMS) \
	test/sys/FDCINT.COM test/sys/SYSTEST.COM test/sys/TIMTEST.COM test/sys/VBTEST.COM 

DISK_A_MUSIC  = test/LXDEMO.MOD 
DISK_A_IMAGES = test/gfx/img/EARTH.LXI test/gfx/img/MANDEL.LXI \
                test/gfx/img/NEBULA.LXI test/gfx/img/RISE.LXI
DISK_A_FILES  = disk/README.TXT $(DISK_A_EXEC) $(DISK_A_MUSIC) $(DISK_A_IMAGES)

# Floppy Disk B (Music Disk)
DISK_B_FILES = \
	test/mag/MAG.COM \
	test/mag/songs/AXELF.STM test/mag/songs/CHRUSH.STM \
	test/mag/songs/HEADACHE.STM test/mag/songs/SLL1.STM \
	test/mag/songs/TECHNO1.STM

# Floppy Disk B (Music Disk)
DISK_С_FILES = \
	test/zex/ZEXALL.COM test/zex/ZEXDOC.COM

.PHONY: all dos tests demo p3de disk songs clean

all: dos

dos: $(OUTPUT_DIR)/LXDOS.SYS
disk: tests demo p3de $(OUTPUT_DIR)/LXDOS.DSK
songs: $(OUTPUT_DIR)/MAGSONGS.DSK

# ------------------------------------------------------------------------------
# C-инструмент make_msxdisk (tools/msxdisk/)
# ------------------------------------------------------------------------------
$(MKDISK): $(ROOT_DIR)/tools/msxdisk/msxdisk.c \
           $(ROOT_DIR)/tools/msxdisk/manifest.c \
           $(ROOT_DIR)/tools/msxdisk/main.c
	$(MAKE) -C $(ROOT_DIR)/tools/msxdisk

# ------------------------------------------------------------------------------
# LXDOS.SYS Binary (built via tools/mkdos)
# ------------------------------------------------------------------------------
DOS_OBJS = $(addprefix $(DOS_DIR)/,$(notdir $(DOS_C:.c=.o)) $(notdir $(SHARED_C:.c=.o)))

$(DOS): $(DOS_DEPS)
	$(MAKE) -C $(ROOT_DIR)/tools mkdos
	rm -rf $(DOS_DIR)
	mkdir -p $(DOS_DIR)
	cp $(DOS_ASM) $(ABI_ID) $(DOS_DIR)/
	for f in $(DOS_C); do \
		$(CC) +z80 -vn -SO3 -DLXDOS_MINIMAL --list --c-code-in-asm -c -I$(ROOT_DIR)/include -I$(BUILD_DIR)/include -I$(ROOT_DIR) -clib=sdcc_iy -DFAT_WRITE -o $(DOS_DIR)/$${f%.c}.o $$f || exit 1; \
	done
	for f in $(addprefix $(ROOT_DIR)/,$(SHARED_C)); do \
		b=$$(basename $$f .c); \
		$(CC) +z80 -vn -SO3 -DLXDOS_MINIMAL --list --c-code-in-asm -c -I$(ROOT_DIR)/include -I$(BUILD_DIR)/include -I$(ROOT_DIR) -clib=sdcc_iy -DFAT_WRITE -o $(DOS_DIR)/$$b.o $$f || exit 1; \
	done
	mv -f *.c.lis $(DOS_DIR)/ 2>/dev/null || true
	mv -f $(ROOT_DIR)/src/*.c.lis $(ROOT_DIR)/src/drivers/*.c.lis $(DOS_DIR)/ 2>/dev/null || true
	cd $(DOS_DIR) && $(CC) +z80 -vn --no-crt -m -s -clib=sdcc_iy -o lxdos \
		$(DOS_ASM) ../bios_abi.asm $(notdir $(DOS_OBJS))
	$(MKDOS) $(DOS_DIR)/lxdos $@

$(OUTPUT_DIR)/LXDOS.SYS: $(DOS)
	mkdir -p $(OUTPUT_DIR)
	cp $(DOS) $(OUTPUT_DIR)/


# ------------------------------------------------------------------------------
# System, GPU & Sound Tests (*.COM)
# ------------------------------------------------------------------------------
tests: $(SYS_COMS)
	$(MAKE) -C test/gpu
	$(MAKE) -C test/mag

test/sys/SEGCOPY.COM: test/sys/segcopy.c test/sys/tlib.h $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 segcopy.c ../../../build/bios_abi.asm -o SEGCOPY.COM -create-app
	rm -f test/sys/*.def

# ENVSYS: the user-mode half (envsys_u.asm, org 0100h) is a binary that the
# C half carries (envsys_b.asm, BINARY) and copies into the environment
test/sys/envsys_u.bin: test/sys/envsys_u.asm $(ABI)
	cd test/sys && $(Z80ASM) -b -oenvsys_u.bin envsys_u.asm ../../../build/bios_abi.asm
	rm -f test/sys/envsys_u.o test/sys/bios_abi.o ../build/bios_abi.o

test/sys/ENVSYS.COM: test/sys/envsys.c test/sys/envsys_b.asm test/sys/envsys_u.bin test/sys/tlib.h $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 envsys.c envsys_b.asm ../../../build/bios_abi.asm -o ENVSYS.COM -create-app
	rm -f test/sys/*.def

test/sys/ENVTEST.COM: test/sys/envtest.c test/sys/tlib.h $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 envtest.c ../../../build/bios_abi.asm -o ENVTEST.COM -create-app
	rm -f test/sys/*.def

test/sys/MMUTEST.COM: test/sys/mmutest.c test/sys/tlib.h $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 mmutest.c ../../../build/bios_abi.asm -o MMUTEST.COM -create-app
	rm -f test/sys/*.def

test/sys/MEMTEST.COM: test/sys/memtest.c test/sys/tlib.h $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 memtest.c ../../../build/bios_abi.asm -o MEMTEST.COM -create-app
	rm -f test/sys/*.def

test/sys/DMAQTEST.COM: test/sys/dmaqtest.c $(ABI)
	cd test/sys && $(CC) +cpm -compiler=sdcc -SO3 dmaqtest.c ../../../build/bios_abi.asm -o DMAQTEST.COM -create-app
	rm -f test/sys/*.def

test/sys/MAPTEST.COM: test/sys/maptest.asm
	$(Z80ASM) -b -o$@ $<

test/sys/MAPTEST2.COM: test/sys/maptest2.asm
	$(Z80ASM) -b -o$@ $<
	
TMTEST_COM := P3SCROLL.COM

$(TMTEST_COM): p3tmtest.c $(OUT_PKTH) $(OUT_VECH) $(INC_HDRS) ../../build/bios_abi.asm ../../src/drivers/kbd.c
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I../../include -I$(BUILD_DIR)/include p3tmtest.c ../../src/drivers/kbd.c ../../build/bios_abi.asm -o $(TMTEST_COM) -create-app

# ------------------------------------------------------------------------------
# LX-GPU Demos & P3D Engine
# ------------------------------------------------------------------------------
$(GPU_ASM): $(wildcard $(ROOT_DIR)/deps/lx-gpu-rtl/tools/*)
	$(MAKE) -C $(ROOT_DIR)/deps/lx-gpu-rtl asm

.PHONY: demo p3de tests
demo: $(ABI) $(GPU_ASM)
	$(MAKE) -C demo

p3de: $(ABI) $(GPU_ASM)
	$(MAKE) -C p3de

p3de/p3game.bnk: p3de/assets/build/p3game.bnk
	cp p3de/assets/build/p3game.bnk p3de/p3game.bnk

# ------------------------------------------------------------------------------
# Floppy Disk Images (.DSK)
# ------------------------------------------------------------------------------
$(OUTPUT_DIR)/LXDOS.DSK: $(OUTPUT_DIR)/LXDOS.SYS $(DISK_A_FILES) $(MKDISK)
	rm -rf $(BUILD_DIR)/disk
	mkdir -p $(BUILD_DIR)/disk $(OUTPUT_DIR)
	cp $(OUTPUT_DIR)/LXDOS.SYS $(DISK_A_FILES) $(BUILD_DIR)/disk/
	$(MKDISK) $(BUILD_DIR)/disk -o $@

$(OUTPUT_DIR)/MAGSONGS.DSK: $(DISK_B_FILES) $(MKDISK)
	rm -rf $(BUILD_DIR)/songs
	mkdir -p $(BUILD_DIR)/songs $(OUTPUT_DIR)
	cp $(DISK_B_FILES) $(BUILD_DIR)/songs/
	$(MKDISK) $(BUILD_DIR)/songs -o $@

clean:
	rm -rf $(DOS_DIR) $(BUILD_DIR)/disk $(BUILD_DIR)/songs
	rm -f $(OUTPUT_DIR)/LXDOS.SYS $(OUTPUT_DIR)/LXDOS.DSK $(OUTPUT_DIR)/MAGSONGS.DSK
	rm -f $(SYS_COMS) test/sys/*.def
	$(MAKE) -C demo clean
	$(MAKE) -C test/gpu clean
	$(MAKE) -C test/mag clean
	$(MAKE) -C p3de clean



