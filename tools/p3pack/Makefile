CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -std=c99 -Idepts

BUILD_DIR := ../../build
P3PACK    := $(BUILD_DIR)/p3pack
GENASS    := $(BUILD_DIR)/gen_assets

# Исходники упаковщика p3pack
PACK_SRCS := main.c \
             mod_viewport.c \
             mod_layers.c \
             mod_text.c \
             mod_sprite.c \
             mod_tilemap.c \
             mod_dump.c \
             depts/lodepng.c \
             depts/cJSON.c

PACK_OBJS := $(PACK_SRCS:.c=.o)

# Демо-сцена (demo/)
DEMO_DIR  := demo
DEMO_BNK  := $(DEMO_DIR)/build/demo_scene.bnk
DEMO_PNGS := $(DEMO_DIR)/bg/bg_art.png $(DEMO_DIR)/ship/ship_sheet.png $(DEMO_DIR)/hud/font8x8.png
GEN_SRCS  := $(DEMO_DIR)/gen_assets.c depts/lodepng.c
GEN_OBJS  := $(GEN_SRCS:.c=.o)

.PHONY: all p3pack demo dump clean

# По умолчанию собираем только сам упаковщик
all: p3pack

p3pack: $(P3PACK)

$(P3PACK): $(PACK_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $(PACK_OBJS)

$(GENASS): $(GEN_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $(GEN_OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Генерация PNG-ассетов для демо (если файлов ещё нет)
$(DEMO_PNGS): $(GENASS)
	@mkdir -p $(DEMO_DIR)/bg $(DEMO_DIR)/ship $(DEMO_DIR)/hud
	cd $(DEMO_DIR) && ../$(GENASS)

# Сборка демо-банка (зависит от бинарника p3pack, scene.json и .d-файла)
demo: $(DEMO_BNK)

$(DEMO_BNK): $(P3PACK) $(DEMO_PNGS) $(DEMO_DIR)/scene.json
	$(P3PACK) $(DEMO_DIR)/scene.json

# Инспектор собранного демо-банка
dump: $(DEMO_BNK)
	$(P3PACK) --dump $(DEMO_BNK)

# Подключаем автосгенерированные зависимости инкрементальной сборки
-include $(DEMO_BNK).d

clean:
	rm -f $(PACK_OBJS) $(GEN_OBJS) $(P3PACK) $(GENASS)
	rm -rf $(DEMO_DIR)/build $(DEMO_PNGS)
