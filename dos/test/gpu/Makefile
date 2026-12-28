Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)

HOST_CC  = cc
Z80ASM   = $(Z88DK_PATH)/bin/z80asm
OUT_DIR ?= ../../../build/dos/test/gpu
GPU_ASM  = ../../../deps/lx-gpu-rtl/build/asm

GPU_SRCS = chwrite.asm fill.asm irq.asm loop.asm outer.asm sprite.asm
GPU_INCS = $(patsubst %.asm,$(OUT_DIR)/%.inc,$(GPU_SRCS)) $(OUT_DIR)/packet.inc
TESTS    = $(OUT_DIR)/GPUCHW.COM $(OUT_DIR)/GPUIRQ.COM $(OUT_DIR)/GPULOOP.COM $(OUT_DIR)/GPUSPR.COM $(OUT_DIR)/GPUTEST.COM

.PHONY: all clean
all: $(TESTS)

LABEL_chwrite = pk_chw
LABEL_fill    = pk_fill
LABEL_irq     = pk_irq
LABEL_loop    = pk_loop
LABEL_outer   = pk_outer
LABEL_sprite  = pk_spr

$(OUT_DIR)/%.inc: %.asm $(GPU_ASM)
	@mkdir -p $(OUT_DIR)
	$(GPU_ASM) $< -z $(or $(LABEL_$*),pk_$*) > $@

$(OUT_DIR)/packet.inc: fill.asm $(GPU_ASM)
	@mkdir -p $(OUT_DIR)
	$(GPU_ASM) $< -z packet_data > $@

MKSPR = $(OUT_DIR)/mkspr
$(MKSPR): tools/mkspr.c
	@mkdir -p $(OUT_DIR)
	$(HOST_CC) -O2 $< -o $@

$(OUT_DIR)/sprite_data.inc: $(MKSPR)
	$(MKSPR) $@ && touch $@ && touch $@

$(OUT_DIR)/GPUCHW.COM: gpuchw.asm $(OUT_DIR)/chwrite.inc gpulib.inc
	$(Z80ASM) -b -I. -I$(OUT_DIR) -o$@ $< && rm -f $(OUT_DIR)/*.o

$(OUT_DIR)/GPUIRQ.COM: gpuirq.asm $(OUT_DIR)/irq.inc gpulib.inc
	$(Z80ASM) -b -I. -I$(OUT_DIR) -o$@ $< && rm -f $(OUT_DIR)/*.o

$(OUT_DIR)/GPULOOP.COM: gpuloop.asm $(OUT_DIR)/loop.inc $(OUT_DIR)/outer.inc gpulib.inc
	$(Z80ASM) -b -I. -I$(OUT_DIR) -o$@ $< && rm -f $(OUT_DIR)/*.o

$(OUT_DIR)/GPUSPR.COM: gpuspr.asm $(OUT_DIR)/sprite.inc $(OUT_DIR)/sprite_data.inc gpulib.inc
	$(Z80ASM) -b -I. -I$(OUT_DIR) -o$@ $< && rm -f $(OUT_DIR)/*.o

$(OUT_DIR)/GPUTEST.COM: gputest.asm $(OUT_DIR)/fill.inc chwexp.inc $(OUT_DIR)/packet.inc gpulib.inc
	$(Z80ASM) -b -I. -I$(OUT_DIR) -o$@ $< && rm -f $(OUT_DIR)/*.o

clean:
	rm -rf $(OUT_DIR)
