GENINC_SRC = ../tools/geninc.c
GENINC     = ../tools/geninc
DRV_DIR    = ../drivers
BIOS_DIR   = ../bios
OUT_DIR   ?= ../build/inc

OUT_FILES = \
	$(OUT_DIR)/drivers/audio.inc \
	$(OUT_DIR)/drivers/crtc.inc \
	$(OUT_DIR)/drivers/display.inc \
	$(OUT_DIR)/drivers/dma_queue.inc \
	$(OUT_DIR)/drivers/mmu.inc \
	$(OUT_DIR)/drivers/palette.inc \
	$(OUT_DIR)/drivers/screen.inc \
	$(OUT_DIR)/drivers/vbuf.inc \
	$(OUT_DIR)/bios/undefined_method.inc


.PHONY: all clean

all: $(OUT_FILES)

$(GENINC): $(GENINC_SRC)
	cc -O2 -Wall -Wextra $< -o $@

$(OUT_DIR)/drivers/audio.inc: $(DRV_DIR)/audio/audio.asm $(DRV_DIR)/audio/aduio_ay8910.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/crtc.inc: $(DRV_DIR)/crtc/crtc.asm $(DRV_DIR)/crtc/crtc_modes.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/dma_queue.inc: $(DRV_DIR)/dma/dma.asm $(DRV_DIR)/dma/dma_lx.asm $(DRV_DIR)/dma/dma_queue.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/mmu.inc: $(DRV_DIR)/mmu/mmu.asm $(DRV_DIR)/mmu/mmu_mem.asm $(DRV_DIR)/mmu/env.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/palette.inc: $(DRV_DIR)/palette/palette.asm $(DRV_DIR)/palette/palette_12b.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/vbuf.inc: $(DRV_DIR)/vbuf/vbuf.asm $(DRV_DIR)/vbuf/vbuf_16k1b.asm $(DRV_DIR)/vbuf/vbuf_64k8b.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/bios/undefined_method.inc: $(BIOS_DIR)/undefined_method.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/display.inc: $(DRV_DIR)/display/display.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/screen.inc: $(DRV_DIR)/screen/screen.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

clean:
	rm -f $(OUT_FILES)
