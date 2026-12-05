CC     ?= cc
CFLAGS ?= -O2 -Wall -Wextra

TOOLS = mkrom geninc

.PHONY: all clean

all: $(TOOLS)

%: %.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f $(TOOLS)
