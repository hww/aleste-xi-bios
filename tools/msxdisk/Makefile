# ---------------------------------------------------------------------------
# Сборка инструмента make_msxdisk
#
#   make            собрать ./make_msxdisk
#   make clean      удалить .o/.d и бинарник
#   make rebuild    clean + all
# ---------------------------------------------------------------------------

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -Wshadow -Wpointer-arith -Wstrict-prototypes
CFLAGS  += -D_GNU_SOURCE
LDFLAGS ?=

TOOL := make_msxdisk
SRCS := msxdisk.c manifest.c main.c
OBJS := $(SRCS:.c=.o)
DEPS := $(OBJS:.o=.d)

.PHONY: all clean rebuild

all: $(TOOL)

$(TOOL): $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

-include $(DEPS)

clean:
	rm -f $(OBJS) $(DEPS) $(TOOL)

rebuild: clean all