// Tiny framebuffer graphics for a 160x80 RGB565 panel. Pure C, no hardware:
// the same code renders on the pedal and in the host-side preview tool.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "fonts.h"

#define GFX_W 160
#define GFX_H 80

extern uint16_t gfx_fb[GFX_H][GFX_W];

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void gfx_clear(uint16_t c);
void gfx_fill_rect(int x, int y, int w, int h, uint16_t c);
void gfx_fill_rrect(int x, int y, int w, int h, uint16_t c);   // 1 px corner cut
void gfx_rect(int x, int y, int w, int h, uint16_t c);         // 1 px outline
void gfx_fill_circle(int cx, int cy, int r, uint16_t c);
void gfx_fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);

int  gfx_text_width(const font_t *f, const char *s);
int  gfx_text(const font_t *f, int x, int baseline, const char *s, uint16_t c);   // returns pen x
void gfx_text_center(const font_t *f, int cx, int baseline, const char *s, uint16_t c);
void gfx_text_right(const font_t *f, int right, int baseline, const char *s, uint16_t c);
