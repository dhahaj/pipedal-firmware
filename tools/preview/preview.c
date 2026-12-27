// Host-side UI preview: renders the real ui_render.c screens into PPM files,
// so layout changes can be checked without flashing the board.
//   make -C tools/preview    ->  tools/preview/out/*.png
#include <stdio.h>
#include <string.h>
#include "gfx.h"
#include "ui.h"
#include "config.h"

#define NSW ((int)(sizeof(SWITCHES) / sizeof(SWITCHES[0])))

static void dump(const char *name) {
    char path[256];
    snprintf(path, sizeof(path), "out/%s.ppm", name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", GFX_W, GFX_H);
    for (int y = 0; y < GFX_H; y++)
        for (int x = 0; x < GFX_W; x++) {
            uint16_t c = gfx_fb[y][x];
            unsigned char px[3] = { (unsigned char)(((c >> 11) & 31) * 255 / 31),
                                    (unsigned char)(((c >> 5) & 63) * 255 / 63),
                                    (unsigned char)((c & 31) * 255 / 31) };
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}

// First switch with this role (config.h decides which footswitch is which).
static int switch_with(sw_role_t role) {
    for (int i = 0; i < NSW; i++)
        if (SWITCHES[i].role == role) return i;
    return NSW - 1;
}

int main(void) {
    const int next = switch_with(ROLE_NEXT), prev = switch_with(ROLE_PREV);
    ui_state_t s;
    memset(&s, 0, sizeof s);
    s.exp[0] = s.exp[1] = -1; s.snap = -1; s.last_sw = -1;

    ui_draw_main(&s);                                     dump("01_boot_no_host");
    s.mounted = true; s.exp[0] = s.exp[1] = 0;            ui_draw_main(&s); dump("02_ready");
    s.last_sw = 2; s.snap = 2; s.last_sent = true; s.exp[0] = 97; s.exp[1] = 24;
    s.activity = true; s.pressed = 1u << 2;               ui_draw_main(&s); dump("03_snapshot3_held");
    s.pressed = 0; s.activity = false;                    ui_draw_main(&s); dump("04_snapshot3");
    s.last_sw = next; s.last_held = false; s.snap = -1; s.flash = 1u << next; s.exp[0] = 64; s.exp[1] = 127;
                                                          ui_draw_main(&s); dump("05_next_preset");
    s.last_sw = prev; s.last_held = true; s.flash = 1u << prev; s.exp[0] = 127; s.exp[1] = 5;
                                                          ui_draw_main(&s); dump("06_prev_bank");
    s.mounted = false; s.last_sw = 0; s.last_held = false; s.last_sent = false; s.flash = 0; s.snap = -1;
                                                          ui_draw_main(&s); dump("07_not_sent");

    // Raw counts as on the Rev 1.0 PCB: high at full left, low at full right.
    ui_draw_calib(0, CAL_HEEL, 4034, -1, -1);             dump("10_cal_heel");
    ui_draw_calib(0, CAL_TOE, 219, 4034, -1);             dump("11_cal_toe");
    ui_draw_calib(0, CAL_SAVED, 84, 4034, 84);            dump("12_cal_saved");
    ui_draw_calib(0, CAL_BAD_RANGE, 4083, 4085, 4081);     dump("13_cal_bad");
    ui_draw_calib(1, CAL_HEEL, 107, -1, -1);              dump("14_cal2_heel");
    ui_draw_calib(1, CAL_SKIPPED, 7, -1, -1);             dump("15_cal2_skipped");
    ui_draw_bootsel();                                    dump("20_bootsel");
    puts("ok");
    return 0;
}
