#include "gfx.h"

uint16_t gfx_fb[GFX_H][GFX_W];

static inline void px_set(int x, int y, uint16_t c) {
    if ((unsigned)x < GFX_W && (unsigned)y < GFX_H) gfx_fb[y][x] = c;
}

// Blend colour c over the existing pixel with 4-bit coverage a (0..15).
static inline void px_blend(int x, int y, uint16_t c, unsigned a) {
    if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H || a == 0) return;
    if (a >= 15) { gfx_fb[y][x] = c; return; }
    uint16_t d = gfx_fb[y][x];
    unsigned ia = 15 - a;
    unsigned r = (((c >> 11) & 31) * a + ((d >> 11) & 31) * ia + 7) / 15;
    unsigned g = (((c >> 5) & 63) * a + ((d >> 5) & 63) * ia + 7) / 15;
    unsigned b = ((c & 31) * a + (d & 31) * ia + 7) / 15;
    gfx_fb[y][x] = (uint16_t)((r << 11) | (g << 5) | b);
}

void gfx_clear(uint16_t c) {
    for (int y = 0; y < GFX_H; y++)
        for (int x = 0; x < GFX_W; x++) gfx_fb[y][x] = c;
}

void gfx_fill_rect(int x, int y, int w, int h, uint16_t c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > GFX_W ? GFX_W : x + w, y1 = y + h > GFX_H ? GFX_H : y + h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) gfx_fb[yy][xx] = c;
}

void gfx_fill_rrect(int x, int y, int w, int h, uint16_t c) {
    gfx_fill_rect(x + 1, y, w - 2, h, c);
    gfx_fill_rect(x, y + 1, 1, h - 2, c);
    gfx_fill_rect(x + w - 1, y + 1, 1, h - 2, c);
}

void gfx_rect(int x, int y, int w, int h, uint16_t c) {
    gfx_fill_rect(x, y, w, 1, c);
    gfx_fill_rect(x, y + h - 1, w, 1, c);
    gfx_fill_rect(x, y, 1, h, c);
    gfx_fill_rect(x + w - 1, y, 1, h, c);
}

void gfx_fill_circle(int cx, int cy, int r, uint16_t c) {
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r) px_set(cx + dx, cy + dy, c);
}

static inline int edge(int ax, int ay, int bx, int by, int px, int py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

void gfx_fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    int minx = x0, maxx = x0, miny = y0, maxy = y0;
    if (x1 < minx) minx = x1;
    if (x2 < minx) minx = x2;
    if (x1 > maxx) maxx = x1;
    if (x2 > maxx) maxx = x2;
    if (y1 < miny) miny = y1;
    if (y2 < miny) miny = y2;
    if (y1 > maxy) maxy = y1;
    if (y2 > maxy) maxy = y2;
    int area = edge(x0, y0, x1, y1, x2, y2);
    if (area == 0) return;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            int w0 = edge(x1, y1, x2, y2, x, y);
            int w1 = edge(x2, y2, x0, y0, x, y);
            int w2 = edge(x0, y0, x1, y1, x, y);
            if (area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0))
                px_set(x, y, c);
        }
    }
}

static const glyph_t *glyph_for(const font_t *f, char ch) {
    unsigned char u = (unsigned char)ch;
    if (u < f->first || u > f->last) u = '?';
    return &f->glyphs[u - f->first];
}

int gfx_text_width(const font_t *f, const char *s) {
    int w = 0;
    for (; *s; s++) w += glyph_for(f, *s)->adv;
    return w;
}

int gfx_text(const font_t *f, int x, int baseline, const char *s, uint16_t c) {
    int top = baseline - f->ascent;               // top of the line box
    for (; *s; s++) {
        const glyph_t *g = glyph_for(f, *s);
        const uint8_t *bm = f->bitmap + g->offset;
        int stride = (g->w + 1) / 2;
        for (int gy = 0; gy < g->h; gy++) {
            for (int gx = 0; gx < g->w; gx++) {
                uint8_t b = bm[gy * stride + gx / 2];
                unsigned a = (gx & 1) ? (b & 0x0F) : (b >> 4);
                px_blend(x + g->x + gx, top + g->y + gy, c, a);
            }
        }
        x += g->adv;
    }
    return x;
}

void gfx_text_center(const font_t *f, int cx, int baseline, const char *s, uint16_t c) {
    gfx_text(f, cx - gfx_text_width(f, s) / 2, baseline, s, c);
}

void gfx_text_right(const font_t *f, int right, int baseline, const char *s, uint16_t c) {
    gfx_text(f, right - gfx_text_width(f, s), baseline, s, c);
}
