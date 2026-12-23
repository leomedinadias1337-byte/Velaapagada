APP := sete_fragmentos
CC ?= cc
BUILD_DIR := build
SRC := src/main.c src/engine/renderer.c src/engine/font.c src/engine/world.c src/engine/game.c src/platform/platform_x11.c
OBJ := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRC))
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Wpedantic
CFLAGS += -Isrc -D_POSIX_C_SOURCE=199309L
DEPFLAGS := -MMD -MP
LDLIBS += -lX11 -lm

.PHONY: all clean test snapshot sanitize help xenon
all: $(BUILD_DIR)/$(APP)

xenon:
	$(MAKE) -f Makefile.xenon

$(BUILD_DIR)/$(APP): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(LDLIBS)

$(BUILD_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

-include $(OBJ:.o=.d)

$(BUILD_DIR)/test_game: tests/test_game.c src/engine/game.c src/engine/world.c src/engine/renderer.c src/engine/font.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -DSETE_TEST -o $@ $^ -lm

test: $(BUILD_DIR)/test_game
	./$(BUILD_DIR)/test_game
	./$(BUILD_DIR)/$(APP) --self-test

snapshot: $(BUILD_DIR)/$(APP)
	./$(BUILD_DIR)/$(APP) --snapshot $(BUILD_DIR)/preview.ppm

sanitize:
	@mkdir -p $(BUILD_DIR)/sanitize
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Wpedantic -fsanitize=address,undefined -fno-omit-frame-pointer -Isrc -D_POSIX_C_SOURCE=199309L -o $(BUILD_DIR)/sanitize/game_test tests/test_game.c src/engine/game.c src/engine/world.c src/engine/renderer.c src/engine/font.c -lm
	ASAN_OPTIONS=detect_leaks=1 ./$(BUILD_DIR)/sanitize/game_test

help:
	@echo "make          - compila a versao desktop X11"
	@echo "make test     - executa testes de logica e progressao"
	@echo "make snapshot - cria build/preview.ppm"
	@echo "make clean    - remove build/"
	@echo "make xenon    - tenta compilar o port nativo (requer DEVKITXENON)"

clean:
	rm -rf $(BUILD_DIR)
