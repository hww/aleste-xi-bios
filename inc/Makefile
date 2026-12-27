GENINC_SRC = ../tools/geninc.c
GENINC     = ../tools/geninc
INC2H_SRC  = ../tools/inc2h.c
INC2H      = ../tools/inc2h
DRV_DIR    = ../drivers
BIOS_DIR   = ../rom
OUT_DIR   ?= ../build/inc
H_OUT_DIR ?= ../build/include

INC_FILES = \
	$(OUT_DIR)/drivers/audio.inc \
	$(OUT_DIR)/drivers/crtc.inc \
	$(OUT_DIR)/drivers/display.inc \
	$(OUT_DIR)/drivers/dma_queue.inc \
	$(OUT_DIR)/drivers/mmu.inc \
	$(OUT_DIR)/drivers/palette.inc \
	$(OUT_DIR)/drivers/screen.inc \
	$(OUT_DIR)/rom/undefined_method.inc

H_FILES = \
	$(H_OUT_DIR)/hardware/memmap.h \
	$(H_OUT_DIR)/hardware/ports_aleste.h \
	$(H_OUT_DIR)/bios/errors.h \
	$(H_OUT_DIR)/bios/drivers_defs.h \
	$(H_OUT_DIR)/hardware/memory_aleste_defs.h \
	$(H_OUT_DIR)/hardware/ports_cpc_defs.h \
	$(H_OUT_DIR)/drivers/display_defs.h \
	$(H_OUT_DIR)/drivers/screen_defs.h \
	$(H_OUT_DIR)/drivers/kbd_defs.h

.PHONY: all clean

all: $(INC_FILES) $(H_FILES)

$(GENINC): $(GENINC_SRC)
	cc -O2 -Wall -Wextra $< -o $@

$(INC2H): $(INC2H_SRC)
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

$(OUT_DIR)/rom/undefined_method.inc: $(BIOS_DIR)/undefined_method.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/display.inc: $(DRV_DIR)/display/display.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(OUT_DIR)/drivers/screen.inc: $(DRV_DIR)/screen/screen.asm $(GENINC)
	@mkdir -p $(dir $@)
	$(GENINC) -o $@ $(filter %.asm,$^)

$(H_OUT_DIR)/hardware/memmap.h: hardware/memmap.inc $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/hardware/ports_aleste.h: hardware/ports_aleste.inc $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/bios/errors.h: bios/errors.inc $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/bios/drivers_defs.h: bios/drivers.inc $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/hardware/memory_aleste_defs.h: hardware/memory_aleste.inc $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/hardware/ports_cpc_defs.h \
	$(H_OUT_DIR)/drivers/display_defs.h \
	$(H_OUT_DIR)/drivers/screen_defs.h \
	$(H_OUT_DIR)/drivers/kbd_defs.h: hardware/ports_cpc.inc $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<


$(H_OUT_DIR)/drivers/display_defs.h: $(DRV_DIR)/display/display.asm $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/drivers/screen_defs.h: $(DRV_DIR)/screen/screen.asm $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

$(H_OUT_DIR)/drivers/kbd_defs.h: $(DRV_DIR)/kbd/kbd_lx.asm $(INC2H)
	@mkdir -p $(dir $@)
	$(INC2H) -o $@ $<

clean:
	rm -f $(INC_FILES) $(H_FILES)
