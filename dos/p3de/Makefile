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
SCENE_COM := P3DSCENE.COM

P3PACK_DIR := ../../tools/p3pack
P3PACK     := ../../build/p3pack
GENASS     := $(BUILD_DIR)/gen_assets

ASSETS_DIR := assets
ASSETS_OUT := $(ASSETS_DIR)/build
SCENE_BNK  := $(ASSETS_OUT)/p3dscene.bnk
SCENE_PNGS := $(ASSETS_DIR)/bg/bg_art.png $(ASSETS_DIR)/fg/fg_art.png $(ASSETS_DIR)/ship/ship_sheet.png $(ASSETS_DIR)/enemy/enemy_sheet.png $(ASSETS_DIR)/hud/font8x8.png
.PHONY: all clean assets dump FORCE

all: $(OUT_HEX) $(OUT_INC) $(OUT_VECH) $(OUT_COM) $(SCENE_COM)

$(BUILD_DIR): ; mkdir -p $(BUILD_DIR)

$(OUT_HEX): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) > $(OUT_HEX)

$(OUT_PKTH): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) -c pk_p3de -e 0x0020 > $(OUT_PKTH)

$(OUT_INC): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) -sz $(OUT_INC)

$(OUT_VECH): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR) ; $(GPU_ASM) $(MAIN_ASM) -sc $(OUT_VECH) -n p3de_vec

$(OUT_COM): p3dtest.c $(OUT_PKTH) $(OUT_VECH) ../demo/hw.c ../demo/hw.h ../../build/bios_abi.asm ; $(CC) +cpm -compiler=sdcc -SO3 -I$(BUILD_DIR) p3dtest.c ../demo/hw.c ../../build/bios_abi.asm -o $(OUT_COM) -create-app

$(P3PACK): $(OUT_VECH) FORCE ; $(MAKE) -C $(P3PACK_DIR)

$(GENASS): $(ASSETS_DIR)/gen_assets.c $(P3PACK_DIR)/depts/lodepng.c | $(BUILD_DIR) ; $(HOST_CC) -O2 -I$(P3PACK_DIR)/depts $^ -o $@

$(SCENE_PNGS): $(GENASS) ; mkdir -p $(ASSETS_DIR)/fg $(ASSETS_DIR)/enemy && cd $(ASSETS_DIR) && ../$(GENASS)

assets: $(SCENE_BNK)

$(SCENE_BNK): $(P3PACK) $(SCENE_PNGS) $(ASSETS_DIR)/scene.json ; $(P3PACK) $(ASSETS_DIR)/scene.json

dump: $(SCENE_BNK) ; $(P3PACK) --dump $(SCENE_BNK)

-include $(SCENE_BNK).d

$(SCENE_COM): p3dscene.c $(OUT_PKTH) $(OUT_VECH) $(SCENE_BNK) ; $(CC) +cpm -compiler=sdcc -SO3 -I$(BUILD_DIR) -I$(ASSETS_OUT) p3dscene.c -o $(SCENE_COM) -create-app

FORCE:

clean: ; rm -rf $(BUILD_DIR) $(ASSETS_OUT) $(OUT_COM) $(SCENE_COM) *.def
