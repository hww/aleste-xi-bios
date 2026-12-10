Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC        = zcc
HOST_CC   ?= cc
GPU_ASM   := ../../deps/lx-gpu-rtl/build/asm
SRC_DIR   := gpu
BUILD_DIR := build

MAIN_ASM  := $(SRC_DIR)/main.asm
ALL_SRCS  := $(wildcard $(SRC_DIR)/*.asm) $(wildcard $(SRC_DIR)/*.inc)
OUT_HEX   := $(BUILD_DIR)/p3de.hex
OUT_PKTH  := $(BUILD_DIR)/pk_p3de.h
OUT_INC   := $(BUILD_DIR)/p3de_vec.inc
OUT_VECH  := $(BUILD_DIR)/p3de_vec.h
OUT_COM   := P3DTEST.COM

DUAL_COM   := P3DUAL.COM
LINES_COM  := P3LINES.COM
TRIS_COM   := P3TRIS.COM
MTEST_COM  := P3MTEST.COM
FXTEST_COM := P3FXTEST.COM
TMTEST_COM := P3TMTEST.COM

P3PACK_DIR := ../../tools/p3pack
P3PACK     := ../../build/p3pack
GENASS     := $(BUILD_DIR)/gen_assets

ASSETS_DIR := assets
ASSETS_OUT := $(ASSETS_DIR)/build

DUAL_BNK   := $(ASSETS_OUT)/p3dual.bnk

SCENE_PNGS := $(ASSETS_DIR)/bg/bg_art.png \
              $(ASSETS_DIR)/fg/fg_art.png \
              $(ASSETS_DIR)/ship/ship_sheet.png \
              $(ASSETS_DIR)/enemy/enemy_sheet.png \
              $(ASSETS_DIR)/bullet/bullet_sheet.png $(ASSETS_DIR)/explosion/explosion_sheet.png \
              $(ASSETS_DIR)/hud/font8x8.png

.PHONY: all clean assets dump dump-dual FORCE

all: $(OUT_HEX) $(OUT_INC) $(OUT_VECH) $(OUT_COM) $(DUAL_COM) $(LINES_COM) $(TRIS_COM) $(MTEST_COM) $(FXTEST_COM) $(TMTEST_COM)

$(BUILD_DIR): ; mkdir -p $(BUILD_DIR)

$(OUT_HEX): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) > $(OUT_HEX)

$(OUT_PKTH): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) -c pk_p3de -e 0x0020 > $(OUT_PKTH)

$(OUT_INC): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) -sz $(OUT_INC)

$(OUT_VECH): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) -sc $(OUT_VECH) -n p3de_vec

$(OUT_COM): p3dtest.c $(OUT_PKTH) $(OUT_VECH) ../demo/hw.c ../demo/hw.h ../../build/bios_abi.asm
	$(CC) +cpm -compiler=sdcc -SO3 -I$(BUILD_DIR) p3dtest.c ../demo/hw.c ../../build/bios_abi.asm -o $(OUT_COM) -create-app

$(P3PACK): $(OUT_VECH) FORCE ; $(MAKE) -C $(P3PACK_DIR)

$(GENASS): $(ASSETS_DIR)/gen_assets.c $(P3PACK_DIR)/depts/lodepng.c | $(BUILD_DIR)
	$(HOST_CC) -O2 -I$(P3PACK_DIR)/depts $^ -o $@

$(SCENE_PNGS): $(GENASS)
	mkdir -p $(ASSETS_DIR)/fg $(ASSETS_DIR)/enemy $(ASSETS_DIR)/bullet $(ASSETS_DIR)/explosion && cd $(ASSETS_DIR) && ../$(GENASS)

assets: $(DUAL_BNK)

$(DUAL_BNK): $(P3PACK) $(SCENE_PNGS) $(ASSETS_DIR)/p3dual.json
	$(P3PACK) $(ASSETS_DIR)/p3dual.json

dump: $(DUAL_BNK) ; $(P3PACK) --dump $(DUAL_BNK)

-include $(DUAL_BNK).d

INC_HDRS := $(wildcard ../../include/*.h ../../include/drivers/*.h) p3d_shaders.h p3d_math.h

$(LINES_COM): p3lines.c $(OUT_PKTH) $(OUT_VECH) $(INC_HDRS) ../../build/bios_abi.asm ../../src/drivers/kbd.c
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I../../include p3lines.c ../../src/drivers/kbd.c ../../build/bios_abi.asm -o $(LINES_COM) -create-app

$(DUAL_COM): p3dual.c $(OUT_PKTH) $(OUT_VECH) $(DUAL_BNK) $(INC_HDRS) ../../build/bios_abi.asm ../../src/drivers/kbd.c
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I$(ASSETS_OUT) -I../../include p3dual.c ../../src/drivers/kbd.c ../../build/bios_abi.asm -o $(DUAL_COM) -create-app

$(TRIS_COM): p3tris.c $(OUT_PKTH) $(OUT_VECH) $(INC_HDRS) ../../build/bios_abi.asm ../../src/drivers/kbd.c
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I../../include p3tris.c ../../src/drivers/kbd.c ../../build/bios_abi.asm -o $(TRIS_COM) -create-app

$(MTEST_COM): p3mtest.c $(OUT_PKTH) $(OUT_VECH) $(INC_HDRS) ../../build/bios_abi.asm
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I../../include p3mtest.c ../../build/bios_abi.asm -o $(MTEST_COM) -create-app

$(FXTEST_COM): p3fxtest.c $(OUT_PKTH) $(OUT_VECH) $(INC_HDRS) ../../build/bios_abi.asm ../../src/drivers/kbd.c
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I../../include p3fxtest.c ../../src/drivers/kbd.c ../../build/bios_abi.asm -o $(FXTEST_COM) -create-app

$(TMTEST_COM): p3tmtest.c $(OUT_PKTH) $(OUT_VECH) $(INC_HDRS) ../../build/bios_abi.asm ../../src/drivers/kbd.c
	rm -f pk_p3de.h p3de_vec.h
	$(CC) +cpm -compiler=sdcc -m -SO3 -I$(BUILD_DIR) -I../../include p3tmtest.c ../../src/drivers/kbd.c ../../build/bios_abi.asm -o $(TMTEST_COM) -create-app


FORCE:

clean: ; rm -rf $(BUILD_DIR) $(ASSETS_OUT) $(OUT_COM) $(DUAL_COM) $(LINES_COM) $(TRIS_COM) $(MTEST_COM) $(FXTEST_COM) *.def
