// On-screen UI. Rendering is pure (ui_draw_*) so it also runs in the host
// preview tool; the runtime (ui_start + setters) moves it onto core 1 so the
// display never adds latency to switches or MIDI on core 0.
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define UI_MAX_EXP 2        // expression bars the main screen has room for

// ---- Pure rendering into gfx_fb ----
typedef struct {
    bool     mounted;       // Pi has the USB-MIDI port open
    bool     activity;      // MIDI message just went out
    uint32_t pressed;       // bitmask: switches physically held
    uint32_t flash;         // bitmask: tiles briefly lit after firing
    int      exp[UI_MAX_EXP];   // per pedal: 0..127, -1 = no readout yet
    int      snap;          // switch index of last snapshot sent, -1 = unknown
    int      last_sw;       // switch index of last action, -1 = none yet
    bool     last_held;     // last action was a hold
    bool     last_sent;     // last action actually reached the host
} ui_state_t;

typedef enum { CAL_HEEL, CAL_TOE, CAL_SAVED, CAL_BAD_RANGE, CAL_SKIPPED, CAL_SAVE_FAILED } cal_step_t;

void ui_draw_main(const ui_state_t *s);
void ui_draw_calib(int pedal, cal_step_t step, int raw, int heel, int toe);   // pedal: 0-based
void ui_draw_bootsel(void);

// ---- Runtime (core 0 -> core 1). All setters are non-blocking. ----
void ui_start(void);                                // launch core 1 (call after lcd_init)
void ui_switch_fired(uint8_t sw, bool held, bool sent);
void ui_set_pressed(uint32_t mask);
void ui_set_expression(int pedal, int value);
void ui_set_mounted(bool mounted);
void ui_midi_activity(void);
