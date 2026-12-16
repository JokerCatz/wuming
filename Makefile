CC ?= cc
CFLAGS ?= -O2 -g -std=c11 -Wall -Wextra -D_DEFAULT_SOURCE
CORE := $(wildcard core/*.c)
HDR := $(wildcard core/*.h)

all: build/wuming build/render
build:
	@mkdir -p build
build/golden.f64: tests/golden.py | build
	.venv/bin/python tests/golden.py $@
build/test_core: tests/test_core.c $(CORE) $(HDR) | build
	$(CC) $(CFLAGS) -o $@ tests/test_core.c $(CORE) -lm
build/render: tools/render.c $(CORE) $(HDR) | build
	$(CC) $(CFLAGS) -o $@ tools/render.c $(CORE) -lm
build/wuming: app/main.c $(CORE) $(HDR) | build
	$(CC) $(CFLAGS) $$(pkg-config --cflags sdl2 SDL2_ttf) -o $@ app/main.c $(CORE) $$(pkg-config --libs sdl2 SDL2_ttf) -lm
test: build/test_core build/golden.f64
	./build/test_core
	node tests/test_web.js
run: build/wuming
	./build/wuming
clean:
	rm -rf build
.PHONY: all test run clean
