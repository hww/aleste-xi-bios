# ==============================================================================
# LX-DOS (LXDOS.SYS), System Tests, Demos & Floppy Disk Images (.DSK)
# ==============================================================================

Z88DK_PATH ?= /usr/local/share/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC     = zcc
Z80ASM = z80asm

ROOT_DIR   = ..
BUILD_DIR  = $(ROOT_DIR)/build
OUTPUT_DIR = $(ROOT_DIR)/output
DOS_DIR    = $(BUILD_DIR)/dos
SYS_DIR    = $(DOS_DIR)/test/sys
DEMO_DIR   = $(DOS_DIR)/demo
P3DE_DIR   = $(DOS_DIR)/p3de
GPU_DIR    = $(DOS_DIR)/test/gpu
MAG_DIR    = $(DOS_DIR)/test/mag

MKDOS  = $(ROOT_DIR)/tools/mkdos
MKDBG  = $(ROOT_DIR)/tools/mkdbg
MKDISK = $(ROOT_DIR)/tools/msxdisk/make_msxdisk

ABI    = $(BUILD_DIR)/bios_abi.asm
ABI_ID = $(BUILD_DIR)/abi_id.inc
DOS    = $(DOS_DIR)/LXDOS.SYS

SHARED_C = \
src/drivers/int.c src/drivers/timer.c src/drivers/dma.c \
src/drivers/kbd.c src/drivers/snd.c src/drivers/fdc.c \
src/drivers/font.c src/gfx2d.c src/console_rom.c src/fat.c src/mod.c \
src/drivers/screen.c src/drivers/display.c

DOS_C    = gfx8.c bdos.c edit.c main.c
DOS_HDR  = bdos.h gfx8.h edit.h
DOS_ASM  = sections.asm crt0_dos.asm
DOS_DEPS = $(ABI) $(ABI_ID) $(DOS_ASM) $(DOS_C) $(DOS_HDR) $(addprefix $(ROOT_DIR)/,$(SHARED_C))

GPU_ASM  = $(ROOT_DIR)/deps/lx-gpu-rtl/build/asm

SYS_COMS = \
$(SYS_DIR)/ENVTEST.COM $(SYS_DIR)/MMUTEST.COM $(SYS_DIR)/MEMTEST.COM \
$(SYS_DIR)/SEGCOPY.COM $(SYS_DIR)/ENVSYS.COM $(SYS_DIR)/DMAQTEST.COM \
$(SYS_DIR)/MAPTEST.COM $(SYS_DIR)/MAPTEST2.COM $(SYS_DIR)/SCRTEST.COM $(SYS_DIR)/SCHDTST.COM $(SYS_DIR)/MULTITSK.COM $(SYS_DIR)/NMITEST.COM $(SYS_DIR)/CONTEST.COM $(SYS_DIR)/P3TXTTST.COM

PREBUILT_COMS = \
test/FILETEST.COM test/HELLO.COM test/MODPLAY.COM test/MSXTEST.COM \
test/gfx/GFX8TEST.COM test/gfx/TUNNEL.COM test/gfx/VIEW.COM \
test/sys/FDCINT.COM test/sys/SYSTEST.COM test/sys/TIMTEST.COM test/sys/VBTEST.COM

GPU_COMS = \
$(GPU_DIR)/GPUCHW.COM $(GPU_DIR)/GPUIRQ.COM $(GPU_DIR)/GPULOOP.COM \
$(GPU_DIR)/GPUSPR.COM $(GPU_DIR)/GPUTEST.COM

DEMO_COMS = $(DEMO_DIR)/GPUDEMO.COM $(DEMO_DIR)/GPUDEMO2.COM

P3DE_FILES = \
$(P3DE_DIR)/P3TEST.COM $(P3DE_DIR)/P3GAME.COM $(P3DE_DIR)/P3LINES.COM \
$(P3DE_DIR)/P3TRIS.COM $(P3DE_DIR)/P3MATH.COM $(P3DE_DIR)/p3game.bnk \
$(P3DE_DIR)/P3FX.COM $(P3DE_DIR)/P3SCROLL.COM

DISK_A_EXEC   = $(PREBUILT_COMS) $(GPU_COMS) $(MAG_DIR)/MAG.COM $(DEMO_COMS) $(P3DE_FILES) $(SYS_COMS)
DISK_A_MUSIC  = test/LXDEMO.MOD
DISK_A_IMAGES = test/gfx/img/EARTH.LXI test/gfx/img/MANDEL.LXI \
		        test/gfx/img/NEBULA.LXI test/gfx/img/RISE.LXI
DISK_A_FILES  = disk/README.TXT $(DISK_A_EXEC) $(DISK_A_MUSIC) $(DISK_A_IMAGES)

DISK_B_FILES = \
$(MAG_DIR)/MAG.COM \
test/mag/songs/AXELF.STM test/mag/songs/CHRUSH.STM \
test/mag/songs/HEADACHE.STM test/mag/songs/SLL1.STM \
test/mag/songs/TECHNO1.STM

.PHONY: all dos tests demo p3de disk songs clean

all: dos

dos: $(OUTPUT_DIR)/LXDOS.SYS $(DOS_DIR)/lxdos.dbg.json
disk: tests demo p3de $(OUTPUT_DIR)/LXDOS.DSK $(DOS_DIR)/lxdos.dbg.json
songs: $(MAG_DIR)/MAG.COM $(OUTPUT_DIR)/MAGSONGS.DSK

$(MKDBG):
	$(MAKE) -C $(ROOT_DIR)/tools mkdbg

$(MKDISK): $(ROOT_DIR)/tools/msxdisk/msxdisk.c \
		   $(ROOT_DIR)/tools/msxdisk/manifest.c \
		   $(ROOT_DIR)/tools/msxdisk/main.c
	$(MAKE) -C $(ROOT_DIR)/tools/msxdisk

DOS_OBJS = $(addprefix $(DOS_DIR)/,$(notdir $(DOS_C:.c=.o)) $(notdir $(SHARED_C:.c=.o)))

$(DOS): $(DOS_DEPS) $(MKDBG)
	$(MAKE) -C $(ROOT_DIR)/tools mkdos
	mkdir -p $(DOS_DIR)
	rm -f $(DOS_DIR)/*.o $(DOS_DIR)/*.c.lis $(DOS_DIR)/lxdos* $(DOS_DIR)/LXDOS.SYS
	cp $(DOS_ASM) $(ABI_ID) $(DOS_DIR)/
	for f in $(DOS_C); do \
		$(CC) +z80 -vn -SO3 -DLXDOS_MINIMAL --list --c-code-in-asm -Cs--fverbose-asm -c -I$(ROOT_DIR)/include -I$(BUILD_DIR)/include -I$(BUILD_DIR) -I$(ROOT_DIR) -clib=sdcc_iy -DFAT_WRITE -o $(DOS_DIR)/$${f%.c}.o $$f || exit 1; \
	done
	for f in $(addprefix $(ROOT_DIR)/,$(SHARED_C)); do \
		b=$$(basename $$f .c); \
		$(CC) +z80 -vn -SO3 -DLXDOS_MINIMAL --list --c-code-in-asm -Cs--fverbose-asm -c -I$(ROOT_DIR)/include -I$(BUILD_DIR)/include -I$(BUILD_DIR) -I$(ROOT_DIR) -clib=sdcc_iy -DFAT_WRITE -o $(DOS_DIR)/$$b.o $$f || exit 1; \
	done
	mv -f *.c.lis $(DOS_DIR)/ 2>/dev/null || true
	mv -f $(ROOT_DIR)/src/*.c.lis $(ROOT_DIR)/src/drivers/*.c.lis $(DOS_DIR)/ 2>/dev/null || true
	cd $(DOS_DIR) && $(CC) +z80 -vn --no-crt --list -m -s -clib=sdcc_iy -o lxdos \
		$(DOS_ASM) ../bios_abi.asm $(notdir $(DOS_OBJS))
	$(MKDOS) $(DOS_DIR)/lxdos $@
	$(MKDBG) -o $(DOS_DIR)/lxdos.dbg.json $(DOS_DIR)/lxdos.map $(DOS_DIR)

$(OUTPUT_DIR)/LXDOS.SYS: $(DOS)
	mkdir -p $(OUTPUT_DIR)
	cp $(DOS) $(OUTPUT_DIR)/

tests: $(SYS_COMS)
	$(MAKE) -C test/gpu OUT_DIR=../../../build/dos/test/gpu
	$(MAKE) -C test/mag OUT_DIR=../../../build/dos/test/mag

$(MAG_DIR)/MAG.COM:
	$(MAKE) -C test/mag OUT_DIR=../../../build/dos/test/mag

COM_CFLAGS = +cpm -compiler=sdcc -m -SO3 --list --c-code-in-asm -Cs--fverbose-asm -I../../../include -I../../../build/include -I../../../build

define BUILD_SYS_COM
	@mkdir -p $(SYS_DIR)
	cd test/sys && $(CC) $(COM_CFLAGS) $(1) ../../../build/bios_abi.asm -o ../../$(SYS_DIR)/$(2) -create-app
	@mv -f test/sys/*.c.lis $(SYS_DIR)/ 2>/dev/null || true
	@$(MKDBG) -o $(SYS_DIR)/$(basename $(2)).dbg.json $(SYS_DIR)/$(basename $(2)).map $(SYS_DIR)
	@rm -f $(SYS_DIR)/*_CODE.bin $(SYS_DIR)/*.def test/sys/*.def
endef

$(SYS_DIR)/SEGCOPY.COM: test/sys/segcopy.c test/sys/tlib.h $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,segcopy.c,SEGCOPY.COM)

$(SYS_DIR)/envsys_u.bin: test/sys/envsys_u.asm $(ABI)
	@mkdir -p $(SYS_DIR)
	cd test/sys && $(Z80ASM) -b -o../../$(SYS_DIR)/envsys_u.bin envsys_u.asm ../../../build/bios_abi.asm
	@rm -f test/sys/*.o ../build/bios_abi.o

$(SYS_DIR)/ENVSYS.COM: test/sys/envsys.c test/sys/envsys_b.asm $(SYS_DIR)/envsys_u.bin test/sys/tlib.h $(ABI) $(MKDBG)
	@mkdir -p $(SYS_DIR)
	cp $(SYS_DIR)/envsys_u.bin test/sys/ && cd test/sys && $(CC) $(COM_CFLAGS) envsys.c envsys_b.asm ../../../build/bios_abi.asm -o ../../$(SYS_DIR)/ENVSYS.COM -create-app && rm -f envsys_u.bin
	@mv -f test/sys/*.c.lis $(SYS_DIR)/ 2>/dev/null || true
	@$(MKDBG) -o $(SYS_DIR)/ENVSYS.dbg.json $(SYS_DIR)/ENVSYS.map $(SYS_DIR)/envsys.c.lis
	@rm -f $(SYS_DIR)/*_CODE.bin $(SYS_DIR)/*.def test/sys/*.def

$(SYS_DIR)/SCRTEST.COM: test/sys/scrtest.c $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,scrtest.c ../../../src/drivers/screen.c ../../../src/drivers/kbd.c ../../../src/drivers/dma.c ../../../src/drivers/display.c ../../../src/drivers/gpu.c ../../../src/drivers/font.c ../../../src/drivers/mmu.c,SCRTEST.COM)

$(SYS_DIR)/ENVTEST.COM: test/sys/envtest.c test/sys/tlib.h $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,envtest.c,ENVTEST.COM)

$(SYS_DIR)/MMUTEST.COM: test/sys/mmutest.c test/sys/tlib.h $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,mmutest.c,MMUTEST.COM)

$(SYS_DIR)/MEMTEST.COM: test/sys/memtest.c test/sys/tlib.h $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,memtest.c,MEMTEST.COM)

$(SYS_DIR)/DMAQTEST.COM: test/sys/dmaqtest.c $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,dmaqtest.c,DMAQTEST.COM)

$(SYS_DIR)/multitsk_u.bin: test/sys/multitsk_u.asm $(ABI)
	@mkdir -p $(SYS_DIR)
	cd test/sys && $(Z80ASM) -b -o../../$(SYS_DIR)/multitsk_u.bin multitsk_u.asm ../../../build/bios_abi.asm
	@rm -f test/sys/*.o ../build/bios_abi.o

$(SYS_DIR)/MULTITSK.COM: test/sys/multitsk.c test/sys/multitsk_b.asm $(SYS_DIR)/multitsk_u.bin $(ABI) $(MKDBG)
	@mkdir -p $(SYS_DIR)
	cp $(SYS_DIR)/multitsk_u.bin test/sys/ && cd test/sys && $(CC) $(COM_CFLAGS) multitsk.c multitsk_b.asm ../../../src/drivers/screen.c ../../../src/drivers/kbd.c ../../../src/drivers/dma.c ../../../src/drivers/display.c ../../../src/drivers/gpu.c ../../../src/drivers/mmu.c ../../../build/bios_abi.asm -o ../../$(SYS_DIR)/MULTITSK.COM -create-app && rm -f multitsk_u.bin
	@mv -f test/sys/*.c.lis $(SYS_DIR)/ 2>/dev/null || true
	@$(MKDBG) -o $(SYS_DIR)/MULTITSK.dbg.json $(SYS_DIR)/MULTITSK.map $(SYS_DIR)/multitsk.c.lis
	@rm -f $(SYS_DIR)/*_CODE.bin $(SYS_DIR)/*.def test/sys/*.def

$(SYS_DIR)/SCHDTST.COM: test/sys/schedtest.c $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,schedtest.c,SCHDTST.COM)

$(SYS_DIR)/MAPTEST.COM: test/sys/maptest.asm
	@mkdir -p $(SYS_DIR)
	$(Z80ASM) -b -o$@ $<
	@rm -f test/sys/maptest.o

$(SYS_DIR)/MAPTEST2.COM: test/sys/maptest2.asm
	@mkdir -p $(SYS_DIR)
	$(Z80ASM) -b -o$@ $<
	@rm -f test/sys/maptest2.o

$(GPU_ASM): $(wildcard $(ROOT_DIR)/deps/lx-gpu-rtl/tools/*)
	$(MAKE) -C $(ROOT_DIR)/deps/lx-gpu-rtl asm

demo: $(ABI) $(GPU_ASM)
	$(MAKE) -C demo OUT_DIR=../../build/dos/demo

p3de: $(ABI) $(GPU_ASM)
	$(MAKE) -C p3de OUT_DIR=../../build/dos/p3de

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

$(DOS_DIR)/lxdos.dbg.json: $(DOS) $(MKDBG)
	$(MKDBG) -o $@ $(DOS_DIR)/lxdos.map $(DOS_DIR)

$(SYS_DIR)/%.dbg.json: $(SYS_DIR)/%.COM $(MKDBG)
	@if [ -f $(@:.dbg.json=.map) ]; then $(MKDBG) -o $@ $(@:.dbg.json=.map) $(SYS_DIR); fi

clean:
	rm -rf $(DOS_DIR) $(BUILD_DIR)/disk $(BUILD_DIR)/songs
	rm -f $(OUTPUT_DIR)/LXDOS.SYS $(OUTPUT_DIR)/LXDOS.DSK $(OUTPUT_DIR)/MAGSONGS.DSK
	$(MAKE) -C demo clean OUT_DIR=../../build/dos/demo
	$(MAKE) -C test/gpu clean OUT_DIR=../../../build/dos/test/gpu
	$(MAKE) -C test/mag clean OUT_DIR=../../../build/dos/test/mag
	$(MAKE) -C p3de clean OUT_DIR=../../build/dos/p3de

$(SYS_DIR)/NMITEST.COM: test/sys/nmitest.c $(ROOT_DIR)/src/drivers/log.c $(ROOT_DIR)/src/drivers/display.c $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,nmitest.c ../../../src/drivers/log.c ../../../src/drivers/display.c ../../../src/drivers/gpu.c ../../../src/drivers/dma.c,NMITEST.COM)

$(SYS_DIR)/CONTEST.COM: test/sys/contest.c $(ROOT_DIR)/src/drivers/console.c $(ROOT_DIR)/src/drivers/display.c $(ROOT_DIR)/src/drivers/gpu.c $(ROOT_DIR)/src/drivers/dma.c $(ROOT_DIR)/src/drivers/font.c $(ROOT_DIR)/src/drivers/log.c $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,contest.c ../../../src/drivers/console.c ../../../src/drivers/display.c ../../../src/drivers/gpu.c ../../../src/drivers/dma.c ../../../src/drivers/font.c ../../../src/drivers/log.c,CONTEST.COM)

$(SYS_DIR)/P3TXTTST.COM: test/sys/p3txttst.c $(ROOT_DIR)/src/drivers/log.c $(ROOT_DIR)/src/drivers/screen.c $(ROOT_DIR)/src/drivers/kbd.c $(ROOT_DIR)/src/drivers/display.c $(ROOT_DIR)/src/drivers/dma.c $(ROOT_DIR)/src/drivers/gpu.c $(ROOT_DIR)/src/drivers/mmu.c $(ROOT_DIR)/src/drivers/mmu_mem.c $(ABI) $(MKDBG)
	$(call BUILD_SYS_COM,p3txttst.c ../../../src/drivers/font.c ../../../src/drivers/log.c ../../../src/drivers/screen.c ../../../src/drivers/kbd.c ../../../src/drivers/display.c ../../../src/drivers/dma.c ../../../src/drivers/gpu.c ../../../src/drivers/mmu.c ../../../src/drivers/mmu_mem.c,P3TXTTST.COM)
