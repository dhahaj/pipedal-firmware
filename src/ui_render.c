// Screen layouts for the 160x80 panel. Pure drawing: no hardware access.
//
//  +------------------------------------------------+
//  | o PIPEDAL                              o MIDI  |  status bar
//  | SNAPSHOT 3                                     |  caption
//  |              C R U N C H                       |  big label
//  | EXP [=============--------------]          97  |  knob position (one knob)
//  | 1 [=======----]  97   2 [==---------]  24     |  ...or two, side by side
//  | [1] [2] [3] [4] [5] [6] [>] [<]                |  one tile per button, in board order
//  +------------------------------------------------+

#include <stdio.h>
#include "ui.h"
#include "gfx.h"
#include "config.h"

#define NSW  ((int)(sizeof(SWITCHES) / sizeof(SWITCHES[0])))
#define NEXP ((int)(sizeof(EXPRESSION) / sizeof(EXPRESSION[0])))

// Palette: one hue per kind of action, so the pedal reads at a glance.
#define C_BG        rgb(0, 0, 0)
#define C_BAR       rgb(26, 26, 32)
#define C_TEXT      rgb(255, 255, 255)
#define C_DIM       rgb(120, 120, 132)
#define C_FAINT     rgb(44, 44, 54)
#define C_SNAP      rgb(0, 200, 255)
#define C_PRESET    rgb(60, 225, 110)
#define C_BANK      rgb(255, 170, 0)
#define C_PLAIN     rgb(190, 120, 255)
#define C_EXP       rgb(255, 90, 170)
#define C_RED       rgb(255, 64, 56)
#define C_BLACK     rgb(0, 0, 0)

static int cap_height(const font_t *f) {
    return f->glyphs['H' - f->first].h;
}

// Small play-style arrow: dir -1 = left, +1 = right. Returns width drawn.
static int draw_arrow(int x, int cy, int h, int dir, uint16_t c) {
    int w = (h * 2) / 3;
    if (dir < 0) gfx_fill_tri(x + w, cy - h / 2, x + w, cy + h / 2, x, cy, c);
    else         gfx_fill_tri(x, cy - h / 2, x, cy + h / 2, x + w, cy, c);
    return w;
}

static int arrows_width(int h, int count) {
    int w = (h * 2) / 3;
    return count * w + (count - 1) * (w / 3);
}

static void draw_arrows(int x, int cy, int h, int dir, int count, uint16_t c) {
    int w = (h * 2) / 3;
    for (int i = 0; i < count; i++) x += draw_arrow(x, cy, h, dir, c) + w / 3;
}

// Big label with optional arrow icon(s), auto-shrinking to fit the width.
// Smaller fallbacks are centred on the big font's cap band, not dropped to
// its baseline, so a long name still sits in the middle of the screen.
static void draw_label(const char *text, int dir, int count, int baseline, uint16_t c) {
    const font_t *fonts[] = { &font_big, &font_med, &font_text, &font_label };
    const int nfonts = sizeof(fonts) / sizeof(fonts[0]);
    const int gap = 7;
    const int big_cap = cap_height(&font_big);
    for (int i = 0; i < nfonts; i++) {
        const font_t *f = fonts[i];
        int ch = cap_height(f);
        int aw = count ? arrows_width(ch, count) + gap : 0;
        int tw = gfx_text_width(f, text);
        if (aw + tw <= GFX_W - 6 || i == nfonts - 1) {
            int base = baseline - (big_cap - ch) / 2;
            int x = (GFX_W - aw - tw) / 2;
            int cy = base - ch / 2;
            if (count && dir < 0) { draw_arrows(x, cy, ch, -1, count, c); x += aw; }
            x = gfx_text(f, x, base, text, c);
            if (count && dir > 0) draw_arrows(x + gap, cy, ch, +1, count, c);
            return;
        }
    }
}

static int snapshot_ordinal(int sw) {
    int n = 0;
    for (int i = 0; i <= sw; i++)
        if (SWITCHES[i].role == ROLE_SNAPSHOT) n++;
    return n;
}

static uint16_t action_color(int sw, bool held) {
    switch (SWITCHES[sw].role) {
    case ROLE_SNAPSHOT: return C_SNAP;
    case ROLE_PREV:
    case ROLE_NEXT:     return held ? C_BANK : C_PRESET;
    default:            return C_PLAIN;
    }
}

static void draw_status_bar(const ui_state_t *s) {
    gfx_fill_rect(0, 0, GFX_W, 11, C_BAR);
    gfx_fill_circle(5, 5, 2, s->mounted ? C_PRESET : C_RED);
    gfx_text(&font_small, 11, 8, s->mounted ? "PIPEDAL" : "NO HOST", s->mounted ? C_TEXT : C_RED);
    gfx_text_right(&font_small, GFX_W - 3, 8, "MIDI", C_DIM);
    gfx_fill_circle(GFX_W - 29, 5, 2, s->activity ? C_TEXT : C_FAINT);
}

static void draw_action(const ui_state_t *s) {
    const int cap_base = 21, big_base = 48;
    char cap[24];

    if (s->last_sw < 0 || s->last_sw >= NSW) {
        gfx_text(&font_small, 4, cap_base, "PIPEDAL STOMP", C_DIM);
        draw_label(s->mounted ? "READY" : "WAITING", 0, 0, big_base, s->mounted ? C_TEXT : C_DIM);
        return;
    }

    const switch_cfg_t *c = &SWITCHES[s->last_sw];
    uint16_t col = s->last_sent ? action_color(s->last_sw, s->last_held) : C_DIM;

    switch (c->role) {
    case ROLE_SNAPSHOT:
        snprintf(cap, sizeof(cap), "SNAPSHOT %d", snapshot_ordinal(s->last_sw));
        draw_label(c->name, 0, 0, big_base, col);
        break;
    case ROLE_PREV:
    case ROLE_NEXT: {
        int dir = c->role == ROLE_PREV ? -1 : +1;
        snprintf(cap, sizeof(cap), "%s", dir < 0 ? "PREVIOUS" : "NEXT");
        draw_label(s->last_held ? "BANK" : c->name, dir, s->last_held ? 2 : 1, big_base, col);
        break;
    }
    default:
        snprintf(cap, sizeof(cap), "NOTE %d", s->last_held ? c->hold_note : c->note);
        draw_label(c->name, 0, 0, big_base, col);
        break;
    }

    if (!s->last_sent) {
        gfx_text(&font_small, 4, cap_base, "NOT SENT - NO HOST", C_RED);
    } else {
        gfx_text(&font_small, 4, cap_base, cap, col);
    }
}

#if EXP_ENABLED
// One knob's meter between x0 and x1: label, bar, then the value right-aligned
// with `gap` px clear of the bar.
static void draw_exp_meter(int x0, int x1, const char *label, int exp, int gap) {
    const int y = 53, bh = 6, base = 59;
    int bx = gfx_text(&font_small, x0 + 2, base, label, C_DIM) + 2;
    int bw = x1 - 3 - gfx_text_width(&font_small, "127") - gap - bx;
    gfx_fill_rect(bx, y, bw, bh, C_FAINT);
    char val[12] = "--";                               // room for any int
    if (exp >= 0) {
        gfx_fill_rect(bx, y, (exp * bw + 63) / 127, bh, C_EXP);
        snprintf(val, sizeof(val), "%d", exp);
    }
    gfx_text_right(&font_small, x1 - 3, base, val, exp >= 0 ? C_TEXT : C_DIM);
}
#endif

static void draw_expression(const ui_state_t *s) {
#if EXP_ENABLED
    if (NEXP == 1) {                                   // one knob: full width
        draw_exp_meter(0, GFX_W, "EXP", s->exp[0], 9);
        return;
    }
    // Two: side by side, numbered, with a gutter so the first value doesn't
    // run into the second label.
    const int gutter = 8, w = (GFX_W - (NEXP - 1) * gutter) / NEXP;
    for (int i = 0; i < NEXP && i < UI_MAX_EXP; i++) {
        char label[4];
        snprintf(label, sizeof(label), "%d", i + 1);
        int x0 = i * (w + gutter);
        draw_exp_meter(x0, x0 + w, label, s->exp[i], 3);
    }
#else
    (void)s;
#endif
}

static void draw_tiles(const ui_state_t *s) {
    const int y = 63, h = 16, pitch = GFX_W / NSW, w = pitch - 2;
    for (int i = 0; i < NSW; i++) {
        int x = i * pitch + (GFX_W - pitch * NSW) / 2 + 1;
        const switch_cfg_t *c = &SWITCHES[i];
        uint16_t fill = C_FAINT, ink = C_DIM;

        if (s->pressed & (1u << i)) {
            fill = C_TEXT; ink = C_BLACK;
        } else if (s->flash & (1u << i)) {
            fill = action_color(i, s->last_sw == i && s->last_held); ink = C_BLACK;
        } else if (s->snap == i) {
            fill = C_SNAP; ink = C_BLACK;
        }
        gfx_fill_rrect(x, y, w, h, fill);

        int cx = x + w / 2, cy = y + h / 2;
        if (c->role == ROLE_PREV || c->role == ROLE_NEXT) {
            int dir = c->role == ROLE_PREV ? -1 : 1, ah = 8, aw = (ah * 2) / 3;
            draw_arrow(cx - aw / 2, cy, ah, dir, ink);
        } else {
            char num[4];
            snprintf(num, sizeof(num), "%d", i + 1);
            gfx_text_center(&font_small, cx + 1, cy + 4, num, ink);
        }
    }
}

void ui_draw_main(const ui_state_t *s) {
    gfx_clear(C_BG);
    draw_status_bar(s);
    draw_action(s);
    draw_expression(s);
    draw_tiles(s);
}

void ui_draw_calib(int pedal, cal_step_t step, int raw, int heel, int toe) {
    char buf[32];
    gfx_clear(C_BG);
    gfx_fill_rect(0, 0, GFX_W, 11, C_BANK);
    if (NEXP > 1) snprintf(buf, sizeof(buf), "KNOB %d SETUP", pedal + 1);
    else          snprintf(buf, sizeof(buf), "KNOB SETUP");
    gfx_text(&font_small, 4, 8, buf, C_BLACK);

    // With two knobs PREV moves on to the next one, so it "skips" this one.
    const char *prev_hint = NEXP > 1 ? "PREV = skip" : "PREV = cancel";
    switch (step) {
    case CAL_HEEL:
        gfx_text(&font_label, 4, 25, "1/2 FULL LEFT", C_TEXT);
        gfx_text(&font_small, 4, 37, "then tap NEXT", C_DIM);
        gfx_text(&font_small, 4, 47, prev_hint, C_DIM);
        break;
    case CAL_TOE:
        gfx_text(&font_label, 4, 25, "2/2 FULL RIGHT", C_TEXT);
        gfx_text(&font_small, 4, 37, "then tap NEXT", C_DIM);
        gfx_text(&font_small, 4, 47, prev_hint, C_DIM);
        break;
    case CAL_SAVED:
        gfx_text(&font_label, 4, 25, "SAVED", C_PRESET);
        gfx_text(&font_small, 4, 37, "stored in flash", C_DIM);
        break;
    case CAL_BAD_RANGE:
        gfx_text(&font_label, 4, 25, "TOO LITTLE", C_RED);
        gfx_text(&font_label, 4, 37, "TRAVEL", C_RED);
        gfx_text(&font_small, 4, 47, "turn it end to end", C_DIM);
        break;
    case CAL_SAVE_FAILED:
        gfx_text(&font_label, 4, 25, "SAVE FAILED", C_RED);
        gfx_text(&font_small, 4, 37, "using it this boot", C_DIM);
        gfx_text(&font_small, 4, 47, "only - try again", C_DIM);
        break;
    case CAL_SKIPPED:
        gfx_text(&font_label, 4, 25, NEXP > 1 ? "SKIPPED" : "CANCELLED", C_DIM);
        gfx_text(&font_small, 4, 37, "previous setup kept", C_DIM);
        break;
    }

    // Live raw reading, big, top right.
    snprintf(buf, sizeof(buf), "%d", raw);
    gfx_text_right(&font_small, GFX_W - 4, 21, "RAW", C_DIM);
    gfx_text_right(&font_med, GFX_W - 4, 44, buf, C_TEXT);

    // Raw position bar (0..4095) with captured left/right end markers.
    const int bx = 4, by = 55, bw = GFX_W - 8, bh = 6;
    gfx_fill_rect(bx, by, bw, bh, C_FAINT);
    gfx_fill_rect(bx, by, (raw * bw + 2047) / 4095, bh, C_EXP);
    if (heel >= 0) gfx_fill_rect(bx + (heel * (bw - 2)) / 4095, by - 3, 2, bh + 6, C_PRESET);
    if (toe  >= 0) gfx_fill_rect(bx + (toe  * (bw - 2)) / 4095, by - 3, 2, bh + 6, C_BANK);

    char h[12] = "----", t[12] = "----";
    if (heel >= 0) snprintf(h, sizeof(h), "%d", heel);
    if (toe >= 0)  snprintf(t, sizeof(t), "%d", toe);
    int x = gfx_text(&font_small, 4, 76, "LEFT ", C_PRESET);
    x = gfx_text(&font_small, x, 76, h, C_TEXT);
    x = gfx_text(&font_small, x + 10, 76, "RIGHT ", C_BANK);
    gfx_text(&font_small, x, 76, t, C_TEXT);
}

void ui_draw_bootsel(void) {
    gfx_clear(C_BANK);
    gfx_text_center(&font_big, GFX_W / 2, 38, "UPDATE", C_BLACK);
    gfx_text_center(&font_label, GFX_W / 2, 56, "drop the .uf2 on", C_BLACK);
    gfx_text_center(&font_label, GFX_W / 2, 70, "the RP2350 drive", C_BLACK);
}
