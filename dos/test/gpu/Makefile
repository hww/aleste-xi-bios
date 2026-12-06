Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)

HOST_CC  = cc
Z80ASM   = $(Z88DK_PATH)/bin/z80asm
GPU_ASM  = ../../../deps/lx-gpu-rtl/build/asm

# Микропрограммы GPU -> .inc пакеты для Z80
GPU_SRCS = chwrite.asm fill.asm irq.asm loop.asm outer.asm sprite.asm
GPU_INCS = $(GPU_SRCS:.asm=.inc) packet.inc

# Тестовые бинарники CP/M
TESTS    = GPUCHW.COM GPUIRQ.COM GPULOOP.COM GPUSPR.COM GPUTEST.COM

.PHONY: all clean

all: $(TESTS)

# Точные имена меток в каждом тесте
LABEL_chwrite = pk_chw
LABEL_fill    = pk_fill
LABEL_irq     = pk_irq
LABEL_loop    = pk_loop
LABEL_outer   = pk_outer
LABEL_sprite  = pk_spr

%.inc: %.asm $(GPU_ASM)
	$(GPU_ASM) $< -z $(or $(LABEL_$*),pk_$*) > $@

packet.inc: fill.asm $(GPU_ASM)
	$(GPU_ASM) $< -z packet_data > $@


TOOLS_DIR = tools
MKSPR     = $(TOOLS_DIR)/mkspr

$(MKSPR): $(TOOLS_DIR)/mkspr.c
	$(HOST_CC) -O2 $< -o $@

sprite_data.inc: $(MKSPR)
	$(MKSPR) $@

# Сборка .COM тестов
GPUCHW.COM: gpuchw.asm chwrite.inc gpulib.inc
	$(Z80ASM) -b -o$@ $<

GPUIRQ.COM: gpuirq.asm irq.inc gpulib.inc
	$(Z80ASM) -b -o$@ $<

GPULOOP.COM: gpuloop.asm loop.inc outer.inc gpulib.inc
	$(Z80ASM) -b -o$@ $<

GPUSPR.COM: gpuspr.asm sprite.inc sprite_data.inc gpulib.inc
	$(Z80ASM) -b -o$@ $<

GPUTEST.COM: gputest.asm fill.inc chwexp.inc packet.inc gpulib.inc
	$(Z80ASM) -b -o$@ $<

clean:
	rm -f $(TESTS) $(GPU_INCS) sprite_data.inc $(MKSPR) *.o *.def *.com
