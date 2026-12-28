Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC         = zcc
HOST_CC   ?= cc
OUT_DIR   ?= ../../build/dos/p3de

TEST_COM   := $(OUT_DIR)/P3TEST.COM
GAME_COM   := $(OUT_DIR)/P3GAME.COM
LINES_COM  := $(OUT_DIR)/P3LINES.COM
TRIS_COM   := $(OUT_DIR)/P3TRIS.COM
MATH_COM   := $(OUT_DIR)/P3MATH.COM
FX_COM     := $(OUT_DIR)/P3FX.COM
SCROLL_COM := $(OUT_DIR)/P3SCROLL.COM
GAME_BNK   := $(OUT_DIR)/p3game.bnk

P3PACK_DIR := ../../tools/p3pack
P3PACK     := ../../build/p3pack
COMMON_DEPS := p3d_sys.h Makefile ../../build/bios_abi.asm ../../include/drivers/p3d_abi.h

ASSETS_DIR := assets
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

.PHONY: all clean assets dump

all: $(TEST_COM) $(GAME_COM) $(LINES_COM) $(TRIS_COM) $(MATH_COM) $(FX_COM) $(SCROLL_COM) $(GAME_BNK)

define BUILD_P3_COM
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) $(1) $(DRV_SRCS) $(BIOS_ABI) -o $(2) -create-app
	@mv -f *.c.lis $(OUT_DIR)/ 2>/dev/null || true
	@rm -f $(OUT_DIR)/*_CODE.bin $(OUT_DIR)/*.def *.def
endef

$(TEST_COM): p3test.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,p3test.c,$@)

$(LINES_COM): p3lines.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,p3lines.c,$@)

$(GAME_COM): p3game.c $(GAME_BNK) $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,-I$(ASSETS_DIR)/build p3game.c,$@)

$(TRIS_COM): p3tris.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,p3tris.c,$@)

$(MATH_COM): p3math.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,p3math.c,$@)

$(FX_COM): p3fx.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,p3fx.c,$@)

$(SCROLL_COM): p3scroll.c $(DRV_SRCS) $(BIOS_ABI) $(COMMON_DEPS)
	$(call BUILD_P3_COM,p3scroll.c,$@)

assets: $(GAME_BNK)

$(GAME_BNK): $(P3PACK) $(SCENE_PNGS) $(ASSETS_DIR)/p3game.json
	@mkdir -p $(OUT_DIR)
	$(P3PACK) $(ASSETS_DIR)/p3game.json
	@cp -f $(ASSETS_DIR)/build/p3game.bnk $@

dump: $(GAME_BNK) ; $(P3PACK) --dump $(GAME_BNK)

$(P3PACK): $(wildcard $(P3PACK_DIR)/*.c $(P3PACK_DIR)/*.h $(P3PACK_DIR)/Makefile)
	$(MAKE) -C $(P3PACK_DIR)

clean:
	rm -rf $(OUT_DIR) $(ASSETS_DIR)/build
