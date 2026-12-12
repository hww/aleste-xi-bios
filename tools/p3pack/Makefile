CC      ?= cc
BUILD   := ../../build
CFLAGS  ?= -O2 -Wall -Wextra -std=c99 -Idepts -I$(BUILD)  -I../../include
TARGET  := $(BUILD)/p3pack

SRCS := main.c \
        mod_viewport.c \
        mod_layers.c \
        mod_text.c \
        mod_sprite.c \
        mod_tilemap.c \
        mod_dump.c \
        depts/lodepng.c \
        depts/cJSON.c

OBJS := $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)