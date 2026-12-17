# Render every screen to PNG on the host (needs gcc + python3 with Pillow).
#   make -C tools/preview
SRC = ../../src
CC ?= gcc
all: preview
	mkdir -p out
	./preview
	python3 ppm2png.py out
preview: preview.c $(SRC)/gfx.c $(SRC)/fonts.c $(SRC)/ui_render.c $(SRC)/config.h $(SRC)/ui.h
	$(CC) -std=c11 -Wall -Wextra -I$(SRC) preview.c $(SRC)/gfx.c $(SRC)/fonts.c $(SRC)/ui_render.c -o $@
clean:
	rm -rf preview out
.PHONY: all clean
