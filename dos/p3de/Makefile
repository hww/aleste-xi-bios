Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC        = zcc
GPU_ASM   := ../../deps/lx-gpu-rtl/build/asm
SRC_DIR   := gpu
BUILD_DIR := build

MAIN_ASM  := $(SRC_DIR)/main.asm
ALL_SRCS  := $(wildcard $(SRC_DIR)/*.asm) $(wildcard $(SRC_DIR)/*.inc)
OUT_HEX   := $(BUILD_DIR)/p3de.hex
OUT_PKTH  := $(BUILD_DIR)/pk_p3de.h
OUT_COM   := P3DTEST.COM

.PHONY: all clean

all: $(OUT_HEX) $(OUT_COM)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(OUT_HEX): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR)
	$(GPU_ASM) $(MAIN_ASM) > $(OUT_HEX)

$(OUT_PKTH): $(ALL_SRCS) $(GPU_ASM) | $(BUILD_DIR)
	$(GPU_ASM) $(MAIN_ASM) -c pk_p3de -e 0x0020 > $(OUT_PKTH)

$(OUT_COM): p3dtest.c $(OUT_PKTH) ../demo/hw.c ../demo/hw.h ../../build/bios_abi.asm
	$(CC) +cpm -compiler=sdcc -SO3 p3dtest.c ../demo/hw.c ../../build/bios_abi.asm -o $(OUT_COM) -create-app

clean:
	rm -rf $(BUILD_DIR) $(OUT_COM) *.def
