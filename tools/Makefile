CC     ?= cc
CFLAGS ?= -O2 -Wall -Wextra

TOOLS      = mkrom mkdos geninc
SUBDIRS    = msxdisk
SUBDIR_BINS = msxdisk/make_msxdisk

.PHONY: all clean $(SUBDIRS)

all: $(TOOLS) $(SUBDIRS)

# --- обычные инструменты (один .c → один бинарник) ---
%: %.c
	$(CC) $(CFLAGS) $< -o $@

# --- подкаталоги со своим Makefile ---
$(SUBDIRS):
	$(MAKE) -C $@

# --- очистка ---
clean:
	rm -f $(TOOLS)
	for d in $(SUBDIRS); do $(MAKE) -C $$d clean; done