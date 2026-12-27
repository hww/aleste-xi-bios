Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)

HOST_CC   = cc
Z80ASM    = $(Z88DK_PATH)/bin/z80asm
OUT_DIR  ?= ../../../build/dos/test/mag
GPU_ASM   = ../../../deps/lx-gpu-rtl/build/asm

MKPAL     = $(OUT_DIR)/mkpal
INCS      = $(OUT_DIR)/frame.inc $(OUT_DIR)/title.inc $(OUT_DIR)/pal.inc

.PHONY: all clean
all: $(OUT_DIR)/MAG.COM

$(MKPAL): tools/mkpal.c
	@mkdir -p $(OUT_DIR)
	$(HOST_CC) -O2 $< -lm -o $@

$(OUT_DIR)/pal.inc: $(MKPAL)
	cd $(OUT_DIR) && ./mkpal

$(OUT_DIR)/frame.inc: frame.asm $(GPU_ASM)
	@mkdir -p $(OUT_DIR)
	$(GPU_ASM) $< -z pk_frame > $@

$(OUT_DIR)/title.inc: title.asm $(GPU_ASM)
	@mkdir -p $(OUT_DIR)
	$(GPU_ASM) $< -z pk_title > $@

$(OUT_DIR)/MAG.COM: mag.asm frame.asm title.asm $(INCS)
	$(Z80ASM) -b -I. -I$(OUT_DIR) -o$@ mag.asm && rm -f $(OUT_DIR)/*.o

clean:
	rm -rf $(OUT_DIR)
