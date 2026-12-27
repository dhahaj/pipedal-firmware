// PiPedal Stomp - 8-button + 2-knob USB-MIDI controller
// Target: PiPedal Stomp Box PCB Rev 1.0 (Waveshare RP2350-LCD-0.96), bare
// pico-sdk + TinyUSB. No Arduino.
//
// Core 0: USB, footswitches, expression, MIDI (this file). Never waits on the display.
// Core 1: the 160x80 status screen (ui.c), fed through a lock-protected queue.
//
// Switches send Note On/Off (PiPedal prefers notes for switches/toggles),
// expression sends CC. Bind in PiPedal:
//   Settings > Select MIDI Input...      -> "PiPedal Stomp"
//   Settings > System MIDI bindings      -> snapshots, prev/next preset & bank
//   Preset MIDI Bindings (below board)   -> expression -> wah / volume / drive...
//
// All user-tunable settings live in config.h.

#include <stdio.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "tusb.h"
#include "config.h"
#include "settings.h"
#include "ui.h"
#include "lcd.h"

#if DEBUG_LOG
#define LOG(...) printf(__VA_ARGS__)
#else
#define LOG(...) ((void)0)
#endif

#if !DISPLAY_ENABLED   // headless build: UI calls compile away
#define ui_switch_fired(sw, held, sent) ((void)(sw), (void)(held), (void)(sent))
#define ui_set_pressed(m)               ((void)(m))
#define ui_set_expression(p, v)         ((void)(p), (void)(v))
#define ui_set_mounted(m)               ((void)(m))
#define ui_midi_activity()              ((void)0)
#endif

#define NSW (sizeof(SWITCHES) / sizeof(SWITCHES[0]))
_Static_assert(NSW >= 2 && NSW <= 32, "1 bit per switch in the UI masks");

static inline uint32_t now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}

//--------------------------------------------------------------------+
// User LED
//--------------------------------------------------------------------+
#if LED_GPIO >= 0
static uint32_t led_wink_at;

static void led_init(void) {
    gpio_init(LED_GPIO);
    gpio_put(LED_GPIO, 0);
    gpio_set_dir(LED_GPIO, GPIO_OUT);
}

// One message = one wink. While a knob streams CCs the winks are spaced out, so
// the LED flickers instead of just going dark.
static void led_activity(void) {
    uint32_t now = now_ms();
    if ((now - led_wink_at) >= 2 * LED_WINK_MS) led_wink_at = now;
}

static void led_service(uint32_t now, bool mounted) {
    gpio_put(LED_GPIO, mounted && (now - led_wink_at) >= LED_WINK_MS);
}
#else
static void led_init(void) {}
static void led_activity(void) {}
static void led_service(uint32_t now, bool mounted) { (void)now; (void)mounted; }
#endif

//--------------------------------------------------------------------+
// MIDI out
//--------------------------------------------------------------------+
#define CH ((MIDI_CHANNEL - 1) & 0x0F)

static bool midi_send(uint8_t status, uint8_t d1, uint8_t d2) {
    if (!tud_midi_mounted()) return false;       // nobody listening: drop
    const uint8_t msg[3] = { status, d1, d2 };
    tud_midi_stream_write(MIDI_CABLE, msg, sizeof(msg));
    ui_midi_activity();
    led_activity();
    return true;
}

static bool note_on(uint8_t n)  { LOG("note on  %u\n", n); return midi_send(0x90 | CH, n, 127); }
static bool note_off(uint8_t n) { LOG("note off %u\n", n); return midi_send(0x80 | CH, n, 0); }
static bool tap(uint8_t n)      { bool sent = note_on(n); note_off(n); return sent; }

static void __unused cc(uint8_t ctl, uint8_t val) {   // unused if EXP_ENABLED == 0
    midi_send(0xB0 | CH, ctl, val);
    LOG("cc %u = %u\n", ctl, val);
}

// Discard anything the host sends so the OUT endpoint never stalls.
static void midi_drain_rx(void) {
    uint8_t pkt[4];
    while (tud_midi_available()) tud_midi_packet_read(pkt);
}

//--------------------------------------------------------------------+
// Footswitches
//--------------------------------------------------------------------+
typedef struct {
    bool     pressed;
    bool     hold_fired;
    uint32_t changed_at;
    uint32_t pressed_at;
} switch_state_t;

static switch_state_t sw_state[NSW];

static inline bool sw_down(size_t i) {
    return !gpio_get(SWITCHES[i].gpio);          // pull-up, switch to GND
}

static void switches_init(void) {
    for (size_t i = 0; i < NSW; i++) {
        gpio_init(SWITCHES[i].gpio);
        gpio_set_dir(SWITCHES[i].gpio, GPIO_IN);
        gpio_pull_up(SWITCHES[i].gpio);
    }
    sleep_ms(5);                                  // let pull-ups + cable capacitance settle

    // Seed state from the real pin levels so a switch held at power-up
    // doesn't fire a phantom press.
    uint32_t t = now_ms();
    for (size_t i = 0; i < NSW; i++) {
        sw_state[i] = (switch_state_t){ .pressed = sw_down(i), .hold_fired = true,
                                        .changed_at = t, .pressed_at = t };
    }
}

// Leading-edge debounce: act on the first edge, then ignore chatter for
// DEBOUNCE_MS. Zero added latency when switching snapshots live.
static void switches_service(uint32_t now) {
    uint32_t mask = 0;
    for (size_t i = 0; i < NSW; i++) {
        const switch_cfg_t *c = &SWITCHES[i];
        switch_state_t *s = &sw_state[i];
        bool down = sw_down(i);

        if (down != s->pressed && (now - s->changed_at) >= DEBOUNCE_MS) {
            s->pressed = down;
            s->changed_at = now;

            if (down) {
                s->pressed_at = now;
                s->hold_fired = false;
                if (c->hold_note == 0) ui_switch_fired(i, false, note_on(c->note));
            } else {
                if (c->hold_note == 0)   note_off(c->note);
                else if (!s->hold_fired) ui_switch_fired(i, false, tap(c->note));   // short press
            }
        }

        if (c->hold_note && s->pressed && !s->hold_fired &&
            (now - s->pressed_at) >= HOLD_MS) {
            ui_switch_fired(i, true, tap(c->hold_note));                           // long press
            s->hold_fired = true;
        }
        if (s->pressed) mask |= 1u << i;
    }
    ui_set_pressed(mask);
}

//--------------------------------------------------------------------+
// Knobs (one row of EXPRESSION[] each). "Heel" is the end that sends 0 (knob
// fully left) and "toe" the end that sends 127 (fully right).
//--------------------------------------------------------------------+
#if EXP_ENABLED
#define NEXP (sizeof(EXPRESSION) / sizeof(EXPRESSION[0]))
_Static_assert(NEXP <= UI_MAX_EXP && NEXP <= SETTINGS_EXP_SLOTS, "room for 2 knobs");

#define CAL_MIN_SPAN 400                         // counts; less than this isn't a real sweep

typedef struct {
    float    filt;
    int      last;                               // last value sent; -1 = force a send next tick
    int      cand;                               // value currently being "watched" for settle
    uint32_t cand_since;
    int      lo, hi;                             // raw counts that map to 0 and 127
    bool     inv;
} exp_state_t;

static exp_state_t exp_st[NEXP];
static uint32_t    exp_last_at;

static uint16_t exp_read_raw(size_t p) {
    adc_select_input(EXPRESSION[p].gpio - ADC_BASE_PIN);
    uint32_t acc = 0;
    for (int i = 0; i < EXP_OVERSAMPLE; i++) acc += adc_read();
    return (uint16_t)(acc / EXP_OVERSAMPLE);
}

// Use lo..hi as 0..127, whichever of the two ends is the heel.
static void exp_set_range(size_t p, int heel, int toe, int margin) {
    exp_state_t *e = &exp_st[p];
    e->lo = (heel < toe ? heel : toe) + margin;
    e->hi = (heel < toe ? toe : heel) - margin;
    e->inv = (heel > toe) ^ EXPRESSION[p].invert;   // heel always reads 0 unless `invert`
}

// Map a measured heel/toe pair onto 0..127, either direction, pulling the
// ends in by 2% so both extremes are always reachable.
static void exp_apply_cal(size_t p, int heel, int toe) {
    int margin = abs(toe - heel) / 50;
    if (margin < 8) margin = 8;
    exp_set_range(p, heel, toe, margin);
}

static void expression_init(void) {
    adc_init();
    for (size_t p = 0; p < NEXP; p++) {
        exp_state_t *e = &exp_st[p];
        adc_gpio_init(EXPRESSION[p].gpio);       // disables digital input + pulls (E9-safe)
        *e = (exp_state_t){ .last = -1, .cand = -1 };
        exp_set_range(p, EXP_RAW_LEFT, EXP_RAW_RIGHT, 0);
        uint16_t heel, toe;
        if (settings_load_exp((int)p, &heel, &toe)) exp_apply_cal(p, heel, toe);
        e->filt = (float)exp_read_raw(p);
    }
}

static void expression_resync(void) {
    for (size_t p = 0; p < NEXP; p++) exp_st[p].last = -1;
}

static void expression_update(size_t p, uint32_t now) {
    exp_state_t *e = &exp_st[p];
    e->filt += EXP_SMOOTHING * ((float)exp_read_raw(p) - e->filt);   // IIR

    int raw = (int)(e->filt + 0.5f);
    if (raw < e->lo) raw = e->lo;
    if (raw > e->hi) raw = e->hi;
    int span = e->hi - e->lo;
    int v = ((raw - e->lo) * 127 + span / 2) / span;   // rounded
    if (e->inv) v = 127 - v;

    ui_set_expression((int)p, v);                // screen tracks the knob even with no host
    if (v != e->cand) { e->cand = v; e->cand_since = now; }

    // Send when: first/resync, a real move (>= 2 steps), an endpoint, or a
    // 1-step change that has held steady for EXP_SETTLE_MS. Noise flickers
    // between two values and never settles, so it stays filtered, but a
    // knob at rest always reports its true position.
    bool endpoint = (v == 0 || v == 127) && v != e->last;
    bool settled  = v != e->last && (now - e->cand_since) >= EXP_SETTLE_MS;
    if (e->last < 0 || abs(v - e->last) >= 2 || endpoint || settled) {
        if (tud_midi_mounted()) {                // only commit what actually went out
            cc(EXPRESSION[p].cc, (uint8_t)v);
            e->last = v;
        }
    }
}

static void expression_service(uint32_t now) {
    if ((now - exp_last_at) < EXP_PERIOD_MS) return;
    exp_last_at = now;
    for (size_t p = 0; p < NEXP; p++) expression_update(p, now);
}
#else
static void expression_init(void) {}
static void expression_resync(void) {}
static void expression_service(uint32_t now) { (void)now; }
#endif

//--------------------------------------------------------------------+
// Power-up combos
//--------------------------------------------------------------------+
static bool combo_held(size_t a, size_t b) {
    if (!(sw_down(a) && sw_down(b))) return false;
    sleep_ms(50);                                        // confirm, not a glitch
    return sw_down(a) && sw_down(b);
}

static void check_bootsel_combo(void) {
#if BOOTSEL_COMBO
    if (!combo_held(0, NSW - 1)) return;
#if DISPLAY_ENABLED
    ui_draw_bootsel();
    lcd_push();
    sleep_ms(600);
    // Hand the backlight to the bootloader as its (active-low) activity light.
    rom_reset_usb_boot_extra(WAVESHARE_LCD_BL_PIN, 0, true);
#else
    reset_usb_boot(0, 0);
#endif
#endif
}

#if EXP_ENABLED && CALIB_COMBO
static void cal_show(size_t p, cal_step_t step, int raw, int heel, int toe) {
#if DISPLAY_ENABLED
    ui_draw_calib((int)p, step, raw, heel, toe);
    lcd_push();
#else
    (void)p; (void)step; (void)raw; (void)heel; (void)toe;   // headless: works blind, NEXT/NEXT per pedal
#endif
}

static int cal_read(size_t p) {                      // heavier averaging than the live path
    adc_select_input(EXPRESSION[p].gpio - ADC_BASE_PIN);
    uint32_t acc = 0;
    for (int i = 0; i < 64; i++) acc += adc_read();
    return (int)(acc / 64);
}

// Keep the screen live until switch i is let go, then let it settle.
static void cal_wait_release(size_t i, size_t p, cal_step_t step, int heel, int toe) {
    while (sw_down(i)) { cal_show(p, step, cal_read(p), heel, toe); sleep_ms(20); }
    sleep_ms(60);
}

static void cal_hold_screen(size_t p, cal_step_t step, int heel, int toe, uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 20) { cal_show(p, step, cal_read(p), heel, toe); sleep_ms(20); }
}

// Guided two-point calibration of knob p. PREV skips it, keeping whatever
// setup it already had.
static void calibrate_knob(size_t p) {
    // The last two buttons run the setup. Go by role, not position, so the ones
    // labelled NEXT and PREV do what the screen says in either order.
    const bool next_first = SWITCHES[NSW - 2].role == ROLE_NEXT || SWITCHES[NSW - 1].role == ROLE_PREV;
    const size_t NEXT = next_first ? NSW - 2 : NSW - 1, PREV = next_first ? NSW - 1 : NSW - 2;
    int heel = -1, toe = -1;
    cal_step_t step = CAL_HEEL;

    cal_wait_release(PREV, p, step, heel, toe);
    cal_wait_release(NEXT, p, step, heel, toe);

    while (true) {
        int raw = cal_read(p);
        cal_show(p, step, raw, heel, toe);
        sleep_ms(20);

        if (sw_down(PREV)) {
            cal_wait_release(PREV, p, step, heel, toe);
            cal_hold_screen(p, CAL_SKIPPED, heel, toe, 1200);
            return;
        }
        if (!sw_down(NEXT)) continue;
        cal_wait_release(NEXT, p, step, heel, toe);

        if (step == CAL_HEEL) {
            heel = raw;
            step = CAL_TOE;
        } else if (abs(raw - heel) < CAL_MIN_SPAN) {
            cal_hold_screen(p, CAL_BAD_RANGE, heel, raw, 2000);
            heel = -1;
            step = CAL_HEEL;
        } else {
            toe = raw;
            bool ok = settings_save_exp((int)p, (uint16_t)heel, (uint16_t)toe);
            exp_apply_cal(p, heel, toe);                 // use it now either way
            cal_hold_screen(p, ok ? CAL_SAVED : CAL_SAVE_FAILED, heel, toe, 1500);
            return;
        }
    }
}

// Every knob in turn, in one pass. Runs before USB and before core 1 starts,
// so the flash writes can't collide with anything executing from flash.
static void run_calibration(void) {
    for (size_t p = 0; p < NEXP; p++) calibrate_knob(p);
}
#endif

static void check_calib_combo(void) {
#if EXP_ENABLED && CALIB_COMBO
    if (combo_held(NSW - 2, NSW - 1)) run_calibration();
#endif
}

//--------------------------------------------------------------------+
// Main
//--------------------------------------------------------------------+
int main(void) {
    stdio_init_all();                            // UART0 only (USB stdio is disabled in CMake)
    led_init();
    switches_init();
#if DISPLAY_ENABLED
    lcd_init();                                  // ~270 ms, blank until the first frame
#endif
    expression_init();                           // loads saved calibration
    check_bootsel_combo();                       // first + last button: UF2 bootloader
    check_calib_combo();                         // last two buttons: knob setup
    expression_resync();
#if DISPLAY_ENABLED
    ui_start();                                  // core 1 owns the display from here on
#endif

    tusb_rhport_init_t dev_init = {
        .role  = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_AUTO,
    };
    tusb_init(BOARD_TUD_RHPORT, &dev_init);

    LOG("PiPedal Stomp up, %u switches\n", (unsigned)NSW);

    bool was_mounted = false;
    while (true) {
        tud_task();

        uint32_t now = now_ms();
        bool mounted = tud_midi_mounted();
        if (mounted != was_mounted) {
            // Pi just (re)enumerated us: push the knob positions so PiPedal
            // isn't left guessing until the next time one moves.
            if (mounted) expression_resync();
            ui_set_mounted(mounted);
            LOG("host %s\n", mounted ? "mounted" : "gone");
        }
        was_mounted = mounted;

        switches_service(now);
        expression_service(now);
        midi_drain_rx();
        led_service(now, mounted);
    }
}
