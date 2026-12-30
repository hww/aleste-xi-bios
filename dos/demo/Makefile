Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)
export ZCCCFG ?= $(Z88DK_PATH)/lib/config

CC       = zcc
OUT_DIR ?= ../../build/dos/demo
INC_GEN  = $(OUT_DIR)/inc
GPU_ASM  = ../../deps/lx-gpu-rtl/build/asm
ABI      = ../../build/bios_abi.asm

GPU1_SRC = $(wildcard gpu/*.asm)
GPU1_INC = $(wildcard gpu/*.inc)
GPU2_SRC = $(wildcard gpu2/*.asm)
GPU2_INC = $(wildcard gpu2/*.inc)

PK1_H    = $(patsubst gpu/%.asm,$(INC_GEN)/pk_%.h,$(GPU1_SRC))
PK2_H    = $(patsubst gpu2/%.asm,$(INC_GEN)/pk2_%.h,$(GPU2_SRC))
ALL_PK_H = $(PK1_H) $(PK2_H)

C_SRCS   = gpudemo.c scenes.c hw.c
C_HDRS   = demo.h hw.h
TARGETS  = $(OUT_DIR)/GPUDEMO.COM $(OUT_DIR)/GPUDEMO2.COM
CFLAGS   = +cpm -compiler=sdcc -m -SO3 --list --c-code-in-asm -I../../include -I../../build/include -I$(INC_GEN)

.PHONY: all clean
all: $(TARGETS)

$(INC_GEN)/pk_%.h: gpu/%.asm $(GPU1_INC)
	@mkdir -p $(INC_GEN)
	$(GPU_ASM) $< -c pk_$* > $@

$(INC_GEN)/pk2_%.h: gpu2/%.asm $(GPU1_INC) $(GPU2_INC)
	@mkdir -p $(INC_GEN)
	$(GPU_ASM) $< -c pk_$* > $@

$(OUT_DIR)/GPUDEMO.COM: $(C_SRCS) $(C_HDRS) $(ALL_PK_H) $(ABI)
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) $(C_SRCS) $(ABI) -o $@ -create-app
	@mv -f *.c.lis $(OUT_DIR)/ 2>/dev/null || true
	@../../tools/mkdbg -o $(basename $@).dbg.json $(basename $@).map $(OUT_DIR)	
	@rm -f $(OUT_DIR)/*_CODE.bin $(OUT_DIR)/*.def *.def

$(OUT_DIR)/GPUDEMO2.COM: $(C_SRCS) $(C_HDRS) $(ALL_PK_H) $(ABI)
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) -DGPUDEMO2 $(C_SRCS) $(ABI) -o $@ -create-app
	@mv -f *.c.lis $(OUT_DIR)/ 2>/dev/null || true
	@../../tools/mkdbg -o $(basename $@).dbg.json $(basename $@).map $(OUT_DIR)
	@rm -f $(OUT_DIR)/*_CODE.bin $(OUT_DIR)/*.def *.def

clean:
	rm -rf $(OUT_DIR)
