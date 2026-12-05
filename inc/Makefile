# ==============================================================================
# Генерация процедурных .inc файлов для драйверов (inc/drivers/*.inc)
# Ручные спецификации лежат в inc/hardware/ и inc/bios/
# ==============================================================================

GENINC_SRC = ../tools/geninc.c
GENINC     = ../tools/geninc
DRV_DIR    = ../drivers
BIOS_DIR   = ../bios

OUT_FILES = \
	drivers/audio.inc \
	drivers/crtc.inc \
	drivers/dma_queue.inc \
	drivers/mmu.inc \
	drivers/palette.inc \
	drivers/vbuf.inc \
	bios/undefined_method.inc

.PHONY: all clean

all: $(OUT_FILES)

$(GENINC): $(GENINC_SRC)
	cc -O2 -Wall -Wextra $< -o $@

# --- Правила генерации для каждого драйвера ---

drivers/audio.inc: $(DRV_DIR)/audio/audio.asm $(DRV_DIR)/audio/aduio_ay8910.asm $(GENINC)
	@mkdir -p drivers
	$(GENINC) -o $@ $(filter %.asm,$^)

drivers/crtc.inc: $(DRV_DIR)/crtc/crtc.asm $(DRV_DIR)/crtc/crtc_modes.asm $(GENINC)
	@mkdir -p drivers
	$(GENINC) -o $@ $(filter %.asm,$^)

drivers/dma_queue.inc: $(DRV_DIR)/dma/dma.asm $(DRV_DIR)/dma/dma_lx.asm $(DRV_DIR)/dma/dma_queue.asm $(GENINC)
	@mkdir -p drivers
	$(GENINC) -o $@ $(filter %.asm,$^)

drivers/mmu.inc: $(DRV_DIR)/mmu/mmu.asm $(DRV_DIR)/mmu/mmu_mem.asm $(DRV_DIR)/mmu/env.asm $(GENINC)
	@mkdir -p drivers
	$(GENINC) -o $@ $(filter %.asm,$^)

drivers/palette.inc: $(DRV_DIR)/palette/palette.asm $(DRV_DIR)/palette/palette_12b.asm $(GENINC)
	@mkdir -p drivers
	$(GENINC) -o $@ $(filter %.asm,$^)

drivers/vbuf.inc: $(DRV_DIR)/vbuf/vbuf.asm $(DRV_DIR)/vbuf/vbuf_16k1b.asm $(DRV_DIR)/vbuf/vbuf_64k8b.asm $(GENINC)
	@mkdir -p drivers
	$(GENINC) -o $@ $(filter %.asm,$^)

bios/undefined_method.inc: $(BIOS_DIR)/undefined_method.asm $(GENINC)
	@mkdir -p bios
	$(GENINC) -o $@ $(filter %.asm,$^)

clean:
	rm -f $(OUT_FILES)