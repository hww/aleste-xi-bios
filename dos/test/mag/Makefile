Z88DK_PATH ?= /home/valery/z88dk
export PATH   := $(Z88DK_PATH)/bin:$(PATH)

HOST_CC   = cc
Z80ASM    = $(Z88DK_PATH)/bin/z80asm

TOOLS_DIR = tools
MKPAL     = $(TOOLS_DIR)/mkpal
INCS      = frame.inc title.inc pal.inc

.PHONY: all clean

all: MAG.COM

$(MKPAL): $(TOOLS_DIR)/mkpal.c
	$(HOST_CC) -O2 $< -lm -o $@

pal.inc: $(MKPAL)
	$(MKPAL)

MAG.COM: mag.asm frame.asm title.asm $(INCS)
	$(Z80ASM) -b -o$@ mag.asm

clean:
	rm -f MAG.COM pal.inc $(MKPAL) *.o *.def
