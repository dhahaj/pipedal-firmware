// UI runtime on core 1. Core 0 (USB, switches, MIDI) never waits on the
// display: it drops events into a lock-protected queue and updates a few
// volatile words. Core 1 redraws only when what's on screen would change.

#include <string.h>
#include "ui.h"
#include "lcd.h"
#include "gfx.h"
#include "config.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/util/queue.h"

#define NSW            ((int)(sizeof(SWITCHES) / sizeof(SWITCHES[0])))
#define ACTIVITY_MS    80          // MIDI dot stays lit this long per message
#define FLASH_MS       220         // prev/next/plain tiles light up this long
#define FRAME_POLL_MS  4

typedef struct { uint8_t sw, held, sent; } ui_event_t;

static queue_t           ev_q;
static volatile uint32_t v_pressed;
static volatile int32_t  v_exp[UI_MAX_EXP];   // set to -1 (no readout) by ui_start
static volatile bool     v_mounted;
static volatile uint32_t v_activity;

void ui_switch_fired(uint8_t sw, bool held, bool sent) {
    ui_event_t e = { sw, held, sent };
    queue_try_add(&ev_q, &e);                 // full queue = drop: UI only, never block MIDI
}
void ui_set_pressed(uint32_t mask) { v_pressed = mask; }
void ui_set_expression(int pedal, int value) {
    if ((unsigned)pedal < UI_MAX_EXP) v_exp[pedal] = value;
}
void ui_set_mounted(bool mounted)  { v_mounted = mounted; }
void ui_midi_activity(void)        { v_activity++; }

static inline uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static void core1_main(void) {
    ui_state_t s, drawn;
    memset(&s, 0, sizeof(s));
    memset(&drawn, 0xFF, sizeof(drawn));      // force the first frame
    s.snap = -1; s.last_sw = -1;

    uint32_t flash_until[32] = { 0 };
    uint32_t seen_activity = v_activity, activity_until = 0;
    uint32_t last_input = now_ms();
    int32_t  last_exp[UI_MAX_EXP];
    bool     dimmed = false;
    for (int i = 0; i < UI_MAX_EXP; i++) s.exp[i] = last_exp[i] = -1;

    while (true) {
        uint32_t now = now_ms();
        ui_event_t e;

        while (queue_try_remove(&ev_q, &e)) {
            if (e.sw >= NSW) continue;
            s.last_sw = e.sw; s.last_held = e.held; s.last_sent = e.sent;
            switch (SWITCHES[e.sw].role) {
            case ROLE_SNAPSHOT:
                if (e.sent) s.snap = e.sw;
                break;
            case ROLE_PREV:
            case ROLE_NEXT:
                // A new preset/bank is loading: whichever snapshot is now live
                // isn't something the pedal can know, so stop claiming one.
                if (e.sent) s.snap = -1;
                flash_until[e.sw] = now + FLASH_MS;
                break;
            default:
                flash_until[e.sw] = now + FLASH_MS;
                break;
            }
            last_input = now;
        }

        s.pressed = v_pressed;
        s.mounted = v_mounted;
        if (s.pressed) last_input = now;
        for (int i = 0; i < UI_MAX_EXP; i++) {      // either pedal moving wakes the screen
            s.exp[i] = v_exp[i];
            if (s.exp[i] != last_exp[i]) { last_exp[i] = s.exp[i]; last_input = now; }
        }

        uint32_t act = v_activity;
        if (act != seen_activity) { seen_activity = act; activity_until = now + ACTIVITY_MS; }
        s.activity = (int32_t)(activity_until - now) > 0;

        s.flash = 0;
        for (int i = 0; i < NSW; i++)
            if ((int32_t)(flash_until[i] - now) > 0) s.flash |= 1u << i;

#if DISPLAY_DIM_AFTER_S > 0
        bool idle = (now - last_input) > DISPLAY_DIM_AFTER_S * 1000u;
        if (idle != dimmed) {
            dimmed = idle;
            lcd_backlight(dimmed ? DISPLAY_DIM_LEVEL : DISPLAY_BRIGHTNESS);
        }
#else
        (void)dimmed; (void)last_input;
#endif

        if (memcmp(&s, &drawn, sizeof(s)) != 0) {
            ui_draw_main(&s);
            lcd_push();
            memcpy(&drawn, &s, sizeof(s));
        }
        sleep_ms(FRAME_POLL_MS);
    }
}

void ui_start(void) {
    // Own stack rather than the 2 KB default: printf-style formatting and the
    // renderer's call depth leave little margin there.
    static uint32_t core1_stack[4096 / sizeof(uint32_t)];
    for (int i = 0; i < UI_MAX_EXP; i++) v_exp[i] = -1;
    queue_init(&ev_q, sizeof(ui_event_t), 16);
    multicore_launch_core1_with_stack(core1_main, core1_stack, sizeof(core1_stack));
}
