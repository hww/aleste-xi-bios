Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC        = zcc
GPU_ASM   := ../../deps/lx-gpu-rtl/build/asm
MKPKTH    := ../demo/mkpkth.py
SRC_DIR   := gpu
BUILD_DIR := build

MAIN_ASM  := $(SRC_DIR)/main.asm
ALL_SRCS  := $(wildcard $(SRC_DIR)/*.asm)
OUT_HEX   := $(BUILD_DIR)/p3de.hex
OUT_PKTH  := $(BUILD_DIR)/pk_p3de.h
OUT_COM   := P3DTEST.COM

.PHONY: all clean

all: $(OUT_HEX) $(OUT_COM)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(OUT_HEX): $(ALL_SRCS) | $(BUILD_DIR)
	$(GPU_ASM) $(MAIN_ASM) > $(OUT_HEX)

$(OUT_PKTH): $(ALL_SRCS) | $(BUILD_DIR)
	python3 $(MKPKTH) $(MAIN_ASM) $(OUT_PKTH) pk_p3de $(GPU_ASM)

$(OUT_COM): p3dtest.c $(OUT_PKTH) ../demo/hw.c ../demo/hw.h ../../build/bios_abi.asm
	$(CC) +cpm -compiler=sdcc -SO3 p3dtest.c ../demo/hw.c ../../build/bios_abi.asm -o $(OUT_COM) -create-app

clean:
	rm -rf $(BUILD_DIR) $(OUT_COM) *.def
