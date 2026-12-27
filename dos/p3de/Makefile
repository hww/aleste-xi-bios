Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC        = zcc
HOST_CC   ?= cc

TEST_COM    := P3TEST.COM
GAME_COM   := P3GAME.COM
LINES_COM  := P3LINES.COM
TRIS_COM   := P3TRIS.COM
MATH_COM  := P3MATH.COM
FX_COM := P3FX.COM
SCROLL_COM := P3SCROLL.COM

P3PACK_DIR := ../../tools/p3pack
P3PACK     := ../../build/p3pack
GENASS     := build/gen_assets
COMMON_DEPS := p3d_sys.h Makefile ../../build/bios_abi.asm ../../include/drivers/p3d_abi.h 

ASSETS_DIR := assets
ASSETS_OUT := $(ASSETS_DIR)/build
GAME_BNK   := $(ASSETS_OUT)/p3game.bnk

SCENE_PNGS := $(ASSETS_DIR)/bg/bg_art.png \
              $(ASSETS_DIR)/fg/fg_art.png \
              $(ASSETS_DIR)/ship/ship_sheet.png \
              $(ASSETS_DIR)/enemy/enemy_sheet.png \
              $(ASSETS_DIR)/bullet/bullet_sheet.png \
              $(ASSETS_DIR)/explosion/explosion_sheet.png \
              $(ASSETS_DIR)/hud/font8x8.png

BIOS_ABI   := ../../build/bios_abi.asm
DRV_SRCS   := ../../src/drivers/gpu.c \
              ../../src/drivers/display.c \
              ../../src/drivers/screen.c \
              ../../src/drivers/dma.c \
              ../../src/drivers/mmu.c \
              ../../src/drivers/mmu_mem.c \
              ../../src/drivers/kbd.c

INC_FLAGS  := -I../../include -I../../build/include -I../../build -I../../build/inc -I.
CFLAGS     := +cpm -compiler=sdcc --list --c-code-in-asm -m -O3 $(INC_FLAGS)


.PHONY: all clean assets dump FORCE

all: $(TEST_COM) $(GAME_COM) $(LINES_COM) $(TRIS_COM) $(MATH_COM) $(FX_COM) $(SCROLL_COM)

build: ; mkdir -p build

$(TEST_COM): p3test.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(CC) $(CFLAGS) p3test.c $(DRV_SRCS) $(BIOS_ABI) -o $(TEST_COM) -create-app

$(LINES_COM): p3lines.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(CC) $(CFLAGS) p3lines.c $(DRV_SRCS) $(BIOS_ABI) -o $(LINES_COM) -create-app

$(GAME_COM): p3game.c $(GAME_BNK) $(DRV_SRCS) $(BIOS_ABI)
	$(CC) $(CFLAGS) -I$(ASSETS_OUT) p3game.c $(DRV_SRCS) $(BIOS_ABI) -o $(GAME_COM) -create-app

$(TRIS_COM): p3tris.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(CC) $(CFLAGS) p3tris.c $(DRV_SRCS) $(BIOS_ABI) -o $(TRIS_COM) -create-app

$(MATH_COM): p3math.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(CC) $(CFLAGS) p3math.c $(DRV_SRCS) $(BIOS_ABI) -o $(MATH_COM) -create-app

$(FX_COM): p3fx.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(CC) $(CFLAGS) p3fx.c $(DRV_SRCS) $(BIOS_ABI) -o $(FX_COM) -create-app

$(SCROLL_COM): p3scroll.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(CC) $(CFLAGS) p3scroll.c $(DRV_SRCS) $(BIOS_ABI) -o $(SCROLL_COM) -create-app

$(GENASS): $(ASSETS_DIR)/gen_assets.c $(P3PACK_DIR)/depts/lodepng.c | build
	$(HOST_CC) -O2 -I$(P3PACK_DIR)/depts $^ -o $@

assets: $(GAME_BNK)

$(GAME_BNK): $(P3PACK) $(SCENE_PNGS) $(ASSETS_DIR)/p3game.json
	$(P3PACK) $(ASSETS_DIR)/p3game.json

dump: $(GAME_BNK) ; $(P3PACK) --dump $(GAME_BNK)

$(P3PACK): $(wildcard $(P3PACK_DIR)/*.c $(P3PACK_DIR)/*.h $(P3PACK_DIR)/Makefile)
	$(MAKE) -C $(P3PACK_DIR)

clean: ; rm -rf build $(ASSETS_OUT) *.COM *.def
