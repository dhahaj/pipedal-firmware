// Host-side logic tests for PiPedal Stomp. Build + run: make -C test
//
// Compiles the real src/main.c against mock SDK headers (test/stubs) and fake
// UI / flash / LCD functions defined below, then scripts footswitch presses,
// ADC readings and time to check behaviour without any hardware.

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define main fw_main
#include "main.c"
#undef main

// ---------------- mocks ----------------
uint32_t mock_ms = 1000; bool mock_pin_low[48]; bool mock_mounted = true;
uint16_t mock_adc[4] = { 40, 40, 40, 40 }; unsigned mock_adc_sel;
int mock_boot_called, mock_boot_pin, mock_boot_active_low;
void (*mock_hook)(void);

static char log_buf[8192];
void mock_record(const uint8_t *m, uint32_t n) {
    (void)n; char t[48];
    unsigned k = m[0] & 0xF0;
    if (k == 0xB0) snprintf(t, sizeof t, "CC%u=%u ", m[1], m[2]);
    else snprintf(t, sizeof t, "%s%u@%u ", k == 0x90 ? "ON" : "OFF", m[1], mock_ms);
    strcat(log_buf, t);
}

// UI (core 1) fakes: record what core 0 tells the screen.
static char ui_log[1024];
static int ui_exp[2] = { -99, -99 }, ui_mounted = -1; static uint32_t ui_pressed;
void ui_switch_fired(uint8_t sw, bool held, bool sent) {
    char t[32]; snprintf(t, sizeof t, "sw%u%s%s ", sw, held ? ":hold" : "", sent ? "" : ":unsent");
    strcat(ui_log, t);
}
void ui_set_pressed(uint32_t m) { ui_pressed = m; }
void ui_set_expression(int p, int v) { if (p >= 0 && p < 2) ui_exp[p] = v; }
void ui_set_mounted(bool m)     { ui_mounted = m; }
void ui_midi_activity(void)     {}
void ui_start(void)             {}
void ui_draw_main(const ui_state_t *s) { (void)s; }
void ui_draw_bootsel(void)      { strcat(ui_log, "[UPDATE] "); }
// Setup screens shown, one entry per change: "E1:HEEL E1:TOE E1:SAVED E2:HEEL ..."
static int last_cal_screen = -1;
static char cal_log[256];
void ui_draw_calib(int pedal, cal_step_t step, int raw, int heel, int toe) {
    (void)raw; (void)heel; (void)toe;
    static const char *names[] = { "HEEL", "TOE", "SAVED", "BAD", "SKIP", "SAVEFAIL" };
    int screen = pedal * 16 + (int)step;
    if (screen != last_cal_screen) {
        char t[24]; snprintf(t, sizeof t, "E%d:%s ", pedal + 1, names[step]);
        strcat(cal_log, t); last_cal_screen = screen;
    }
}
void lcd_init(void) {}
void lcd_push(void) {}
void lcd_backlight(uint8_t p) { (void)p; }

// Flash fakes: one heel/toe slot per pedal.
static bool flash_valid[4]; static uint16_t flash_heel[4], flash_toe[4]; static int flash_writes;
bool settings_load_exp(int p, uint16_t *h, uint16_t *t) {
    if (p < 0 || p >= 4 || !flash_valid[p]) return false;
    *h = flash_heel[p]; *t = flash_toe[p]; return true;
}
bool settings_save_exp(int p, uint16_t h, uint16_t t) {
    flash_valid[p] = true; flash_heel[p] = h; flash_toe[p] = t; flash_writes++; return true;
}

// ---------------- helpers ----------------
static int fails;
#define SW(i) SWITCHES[i].gpio
#define PREV (NSW - 2)
#define NEXT (NSW - 1)

static void step_to(uint32_t t) {
    while (mock_ms < t) { mock_ms++; switches_service(mock_ms); expression_service(mock_ms); }
}
static void check(const char *name, bool ok, const char *got, const char *want) {
    printf("%-46s %s\n", name, ok ? "PASS" : "FAIL");
    if (got)  printf("   got:  [%s]\n", got);
    if (!ok && want) printf("   want: [%s]\n", want);
    fails += !ok;
}
static void expect(const char *name, const char *want) {
    check(name, strcmp(log_buf, want) == 0, log_buf, want);
    log_buf[0] = 0;
}
static int expected_cc_for(int adc, int lo, int hi, bool inv) {
    if (adc < lo) adc = lo;
    if (adc > hi) adc = hi;
    int v = ((adc - lo) * 127 + (hi - lo) / 2) / (hi - lo);
    return inv ? 127 - v : v;
}
static int expected_cc_p(int pedal, int adc) {                // uncalibrated (fallback range)
    return expected_cc_for(adc, EXP_MIN, EXP_MAX, EXPRESSION[pedal].invert);
}
static int expected_cc(int adc) { return expected_cc_p(0, adc); }
// Value of the last CC `ctl` in the MIDI log, -1 if it was never sent.
static int last_cc_of(int ctl) {
    char key[12]; snprintf(key, sizeof key, "CC%d=", ctl);
    int v = -1;
    for (const char *p = log_buf; (p = strstr(p, key)) != NULL; p++)
        if (p == log_buf || p[-1] == ' ') v = atoi(p + strlen(key));
    return v;
}
static int last_cc(void) { return last_cc_of(EXPRESSION[0].cc); }    // first pedal's

// Scripted input timeline for the calibration flow (runs inside sleep_ms).
// `ch` is the ADC channel `adc` applies to (0 = first pedal).
typedef struct { uint32_t at; int pin; bool low; int adc; int ch; } cue_t;
#define RELEASE(at, pin)  { at, pin, false, -1, 0 }
#define TAP(at, pin)      { at, pin, true, -1, 0 }, RELEASE((at) + 100, pin)
#define PEDAL(at, ch, v)  { at, -1, false, v, ch }      // move pedal `ch` to raw count v
static const cue_t *cues; static int ncues, cue_i; static uint32_t cue_t0;
static void cue_hook(void) {
    while (cue_i < ncues && mock_ms - cue_t0 >= cues[cue_i].at) {
        const cue_t *c = &cues[cue_i++];
        if (c->pin >= 0) mock_pin_low[c->pin] = c->low;
        if (c->adc >= 0) mock_adc[c->ch] = (uint16_t)c->adc;
    }
    // A script that runs out while the setup screen still waits would spin forever.
    if (cue_i == ncues && mock_ms - cue_t0 > cues[ncues - 1].at + 10000) {
        printf("FAIL: calibration still waiting 10 s after its script ended (log: %s)\n", cal_log);
        exit(1);
    }
}
static void run_cal_script(const cue_t *script, int n) {
    cues = script; ncues = n; cue_i = 0; cue_t0 = mock_ms;
    cal_log[0] = 0; last_cal_screen = -1;
    mock_pin_low[SW(PREV)] = mock_pin_low[SW(NEXT)] = true;     // combo held at power-up
    mock_hook = cue_hook;
    check_calib_combo();
    mock_hook = NULL;
    memset(mock_pin_low, 0, sizeof mock_pin_low);
}

// After setup: rock pedal p to its heel, toe and middle readings and check what
// it sends. Heel must give 0 and toe 127 whichever way round the pot is wired.
static void check_range(const char *name, int p, int heel, int toe) {
    const int ch = EXPRESSION[p].gpio - ADC_BASE_PIN, ctl = EXPRESSION[p].cc;
    int lo = heel < toe ? heel : toe, hi = heel < toe ? toe : heel, m = (hi - lo) / 50;
    if (m < 8) m = 8;
    int mid = (heel + toe) / 2 + 1;
    int want_mid = expected_cc_for(mid, lo + m, hi - m, (heel > toe) ^ EXPRESSION[p].invert);
    expression_resync(); log_buf[0] = 0;
    mock_adc[ch] = heel; step_to(mock_ms + 300); int a = last_cc_of(ctl);
    mock_adc[ch] = toe;  step_to(mock_ms + 300); int b = last_cc_of(ctl);
    mock_adc[ch] = mid;  step_to(mock_ms + 300); int c = last_cc_of(ctl);
    char g[96]; snprintf(g, sizeof g, "heel %d, toe %d, mid %d (want 0, 127, %d)", a, b, c, want_mid);
    check(name, a == 0 && b == 127 && c == want_mid, g, NULL);
    log_buf[0] = 0;
}

// ---------------- tests ----------------
int main(void) {
    char w[256];

    // Boot combos
    mock_pin_low[SW(0)] = mock_pin_low[SW(NSW - 1)] = true;
    switches_init(); check_bootsel_combo();
    check("BOOTSEL combo -> UPDATE screen + bootloader", mock_boot_called && strstr(ui_log, "[UPDATE]"), ui_log, "[UPDATE] ");
    check("Backlight handed over as active-low activity pin",
          mock_boot_pin == WAVESHARE_LCD_BL_PIN && mock_boot_active_low, NULL, NULL);
    memset(mock_pin_low, 0, sizeof mock_pin_low); mock_boot_called = 0; ui_log[0] = 0;
    switches_init(); check_bootsel_combo(); check_calib_combo();
    check("No combo held -> normal boot", !mock_boot_called && cal_log[0] == 0, NULL, NULL);
    expression_init(); exp_last_at = 0; step_to(mock_ms + 10); log_buf[0] = 0;

    // Footswitches + what the screen is told
    uint32_t t0 = mock_ms;
    step_to(t0 + 100); mock_pin_low[SW(0)] = true;
    step_to(t0 + 103); mock_pin_low[SW(0)] = false;        // bounce
    step_to(t0 + 106); mock_pin_low[SW(0)] = true;         // bounce
    step_to(t0 + 200);
    check("Pressed mask reaches the screen", ui_pressed == 1u, NULL, NULL);
    step_to(t0 + 300); mock_pin_low[SW(0)] = false;
    step_to(t0 + 400);
    snprintf(w, sizeof w, "ON60@%u OFF60@%u ", t0 + 101, t0 + 301);
    expect("Momentary: instant on, bounce ignored, off", w);
    check("Screen: one snapshot event, no bounce dupes", strcmp(ui_log, "sw0 ") == 0, ui_log, "sw0 ");
    ui_log[0] = 0;

    t0 = mock_ms; mock_pin_low[SW(PREV)] = true; step_to(t0 + 200); mock_pin_low[SW(PREV)] = false; step_to(t0 + 300);
    snprintf(w, sizeof w, "ON70@%u OFF70@%u ", t0 + 201, t0 + 201);
    expect("Tap (200 ms) on Prev -> note 70 at release", w);

    t0 = mock_ms; mock_pin_low[SW(NEXT)] = true; step_to(t0 + 900); mock_pin_low[SW(NEXT)] = false; step_to(t0 + 1000);
    snprintf(w, sizeof w, "ON73@%u OFF73@%u ", t0 + 601, t0 + 601);   // press seen at t0+1, +600
    expect("Hold (900 ms) on Next -> note 73 at 600 ms", w);

    t0 = mock_ms; mock_pin_low[SW(NEXT)] = true; step_to(t0 + 595); mock_pin_low[SW(NEXT)] = false; step_to(t0 + 700);
    snprintf(w, sizeof w, "ON71@%u OFF71@%u ", t0 + 596, t0 + 596);
    expect("Just-under-hold (595 ms) still counts as tap", w);
    snprintf(w, sizeof w, "sw%d sw%d:hold sw%d ", (int)PREV, (int)NEXT, (int)NEXT);
    check("Screen: tap / hold / tap events in order", strcmp(ui_log, w) == 0, ui_log, w);
    ui_log[0] = 0;

    // Expression
    mock_adc[0] = 2100; step_to(mock_ms + 300);
    { int want = expected_cc(2100), got = last_cc(); char g[96];
      snprintf(g, sizeof g, "final %d, true %d, screen %d", got, want, ui_exp[0]);
      check("Mid-travel rests on TRUE value (settle)", got == want && ui_exp[0] == want, g, NULL); log_buf[0] = 0; }
    for (int i = 0; i < 100; i++) { mock_adc[0] = (i & 1) ? 2200 : 2000; step_to(mock_ms + 4); }
    expect("Heavy noise flicker (+-100 counts) -> no CCs", "");
    mock_adc[0] = 2100; step_to(mock_ms + 300); log_buf[0] = 0;
    { char want[128] = ""; for (int k = 1; k <= 4; k++) { int a = 2100 + k * 32; mock_adc[0] = a; step_to(mock_ms + 100);
        char t[16]; snprintf(t, sizeof t, "CC11=%d ", expected_cc(a)); strcat(want, t); }
      check("Slow creep: every 1-step move reported", strcmp(log_buf, want) == 0, log_buf, want); log_buf[0] = 0; }
    mock_adc[0] = 4095; step_to(mock_ms + 300);
    check("Toe-down lands exactly on 127", last_cc() == 127, NULL, NULL); log_buf[0] = 0;
    mock_adc[0] = 0; step_to(mock_ms + 300);
    check("Heel-down lands exactly on 0", last_cc() == 0, NULL, NULL); log_buf[0] = 0;

    // Host unplugged
    mock_mounted = false; ui_log[0] = 0;
    mock_pin_low[SW(1)] = true; step_to(mock_ms + 50); mock_pin_low[SW(1)] = false; step_to(mock_ms + 50);
    mock_adc[0] = 3000; step_to(mock_ms + 200);
    expect("Unplugged host: nothing sent", "");
    check("Screen told the press was NOT sent", strcmp(ui_log, "sw1:unsent ") == 0, ui_log, "sw1:unsent ");
    check("Screen still tracks pedal with no host", ui_exp[0] == expected_cc(3000), NULL, NULL);
    mock_mounted = true; expression_resync(); step_to(mock_ms + 10);
    snprintf(w, sizeof w, "CC%d=%d CC%d=%d ", EXPRESSION[0].cc, expected_cc(3000),
             EXPRESSION[1].cc, expected_cc_p(1, mock_adc[EXPRESSION[1].gpio - ADC_BASE_PIN]));
    expect("Re-mount pushes both pedal positions", w);

    // ---- Second expression pedal: its own ADC channel, its own CC ----
    { const int cc1 = EXPRESSION[0].cc, cc2 = EXPRESSION[1].cc, ch2 = EXPRESSION[1].gpio - ADC_BASE_PIN;
      char g[128];
      mock_adc[ch2] = 2100; step_to(mock_ms + 300);
      snprintf(g, sizeof g, "EXP 2 final %d (want %d), EXP 1 last %d (want none)",
               last_cc_of(cc2), expected_cc_p(1, 2100), last_cc_of(cc1));
      check("EXP 2 sends its own CC, EXP 1 stays quiet",
            last_cc_of(cc2) == expected_cc_p(1, 2100) && last_cc_of(cc1) < 0, g, NULL); log_buf[0] = 0;
      mock_adc[0] = 1000; step_to(mock_ms + 300);
      snprintf(g, sizeof g, "EXP 1 final %d (want %d), EXP 2 last %d (want none)",
               last_cc_of(cc1), expected_cc(1000), last_cc_of(cc2));
      check("EXP 1 sends only its own CC",
            last_cc_of(cc1) == expected_cc(1000) && last_cc_of(cc2) < 0, g, NULL); log_buf[0] = 0;
      snprintf(g, sizeof g, "screen %d / %d (want %d / %d)", ui_exp[0], ui_exp[1], expected_cc(1000), expected_cc_p(1, 2100));
      check("Screen tracks each pedal separately",
            ui_exp[0] == expected_cc(1000) && ui_exp[1] == expected_cc_p(1, 2100), g, NULL);
      for (int i = 0; i < 100; i++) { mock_adc[ch2] = (i & 1) ? 2200 : 2000; step_to(mock_ms + 4); }
      expect("EXP 2 noise flicker -> no CCs", "");
      mock_adc[ch2] = 2100; step_to(mock_ms + 300); log_buf[0] = 0; }

    // ---- Calibration flow (power-up combo: last two switches) ----
    // One pass: EXP 1 heel/toe, then EXP 2 heel/toe. PREV skips the pedal on screen.
    const int P = SW(PREV), N = SW(NEXT), CH2 = EXPRESSION[1].gpio - ADC_BASE_PIN;
    const char *want_both = "E1:HEEL E1:TOE E1:SAVED E2:HEEL E2:TOE E2:SAVED ";
    const cue_t both[] = {
        RELEASE(100, P), RELEASE(100, N),                   // let go of the combo
        PEDAL(300, 0, 312),     TAP(500, N),                 // EXP 1: heel down, NEXT
        PEDAL(800, 0, 3890),    TAP(1100, N),                // EXP 1: toe down, NEXT -> saved
        PEDAL(3000, CH2, 420),  TAP(3200, N),                // EXP 2: heel down, NEXT
        PEDAL(3500, CH2, 3700), TAP(3800, N),                // EXP 2: toe down, NEXT -> saved
    };
    run_cal_script(both, sizeof both / sizeof both[0]);
    check("Setup: EXP 1 then EXP 2, HEEL -> TOE -> SAVED", strcmp(cal_log, want_both) == 0, cal_log, want_both);
    snprintf(w, sizeof w, "EXP 1 %u/%u, EXP 2 %u/%u, writes %d",
             flash_heel[0], flash_toe[0], flash_heel[1], flash_toe[1], flash_writes);
    check("Setup: each pedal's heel/toe saved once", flash_heel[0] == 312 && flash_toe[0] == 3890 &&
          flash_heel[1] == 420 && flash_toe[1] == 3700 && flash_writes == 2, w, NULL);
    check_range("EXP 1 calibrated: heel=0, toe=127, mid exact", 0, 312, 3890);
    check_range("EXP 2 calibrated: heel=0, toe=127, mid exact", 1, 420, 3700);

    const char *want_rev = "E1:HEEL E1:TOE E1:SAVED E2:HEEL E2:SKIP ";
    const cue_t reversed[] = {
        RELEASE(100, P), RELEASE(100, N),
        PEDAL(300, 0, 3950), TAP(500, N),                    // this pedal's heel reads HIGH
        PEDAL(800, 0, 150),  TAP(1100, N),
        TAP(3200, P),                                        // skip EXP 2
    };
    run_cal_script(reversed, sizeof reversed / sizeof reversed[0]);
    check("Setup: PREV skips EXP 2", strcmp(cal_log, want_rev) == 0, cal_log, want_rev);
    snprintf(w, sizeof w, "EXP 2 %u/%u, writes %d", flash_heel[1], flash_toe[1], flash_writes);
    check("...EXP 2's saved setup untouched", flash_heel[1] == 420 && flash_toe[1] == 3700 && flash_writes == 3, w, NULL);
    check_range("Reversed-wiring pedal: heel still reads 0", 0, 3950, 150);
    check_range("...skipped EXP 2 still uses its setup", 1, 420, 3700);

    const char *want_only2 = "E1:HEEL E1:SKIP E2:HEEL E2:TOE E2:SAVED ";
    const cue_t only2[] = {
        RELEASE(100, P), RELEASE(100, N),
        TAP(300, P),                                         // skip EXP 1
        PEDAL(1800, CH2, 3600), TAP(2000, N),                // EXP 2, wired backwards this time
        PEDAL(2300, CH2, 500),  TAP(2600, N),
    };
    run_cal_script(only2, sizeof only2 / sizeof only2[0]);
    check("Setup: skip EXP 1, set up EXP 2 only", strcmp(cal_log, want_only2) == 0, cal_log, want_only2);
    snprintf(w, sizeof w, "EXP 1 %u/%u, EXP 2 %u/%u", flash_heel[0], flash_toe[0], flash_heel[1], flash_toe[1]);
    check("...EXP 1 untouched, EXP 2 saved", flash_heel[0] == 3950 && flash_toe[0] == 150 &&
          flash_heel[1] == 3600 && flash_toe[1] == 500, w, NULL);
    check_range("...reversed EXP 2: heel still reads 0", 1, 3600, 500);

    int writes_before = flash_writes;
    const char *want_bad = "E1:HEEL E1:TOE E1:BAD E1:HEEL E1:SKIP E2:HEEL E2:SKIP ";
    const cue_t bad_then_skip[] = {
        RELEASE(100, P), RELEASE(100, N),
        PEDAL(300, 0, 1000), TAP(500, N),
        PEDAL(800, 0, 1100), TAP(1100, N),                   // only 100 counts of travel
        TAP(4000, P),                                        // skip EXP 1
        TAP(6000, P),                                        // skip EXP 2
    };
    run_cal_script(bad_then_skip, sizeof bad_then_skip / sizeof bad_then_skip[0]);
    check("Tiny sweep -> TOO LITTLE TRAVEL, retry, skip", strcmp(cal_log, want_bad) == 0, cal_log, want_bad);
    check("...and nothing written to flash", flash_writes == writes_before, NULL, NULL);

    // Saved calibration is picked up at boot, per pedal
    flash_valid[0] = flash_valid[1] = true;
    flash_heel[0] = 500;  flash_toe[0] = 3500;
    flash_heel[1] = 3800; flash_toe[1] = 300;                // EXP 2 wired backwards
    expression_init(); expression_resync(); log_buf[0] = 0;   // init resets each pedal, then loads flash
    mock_adc[0] = 2000; mock_adc[CH2] = 1200; step_to(mock_ms + 300);
    { int m1 = 3000 / 50, want1 = expected_cc_for(2000, 500 + m1, 3500 - m1, false);
      int m2 = 3500 / 50, want2 = expected_cc_for(1200, 300 + m2, 3800 - m2, true);
      int got1 = last_cc(), got2 = last_cc_of(EXPRESSION[1].cc); char g[64];
      snprintf(g, sizeof g, "EXP 1 %d (want %d), EXP 2 %d (want %d)", got1, want1, got2, want2);
      check("Saved calibration loaded at boot, per pedal", got1 == want1 && got2 == want2, g, NULL); }

    printf("\n%s (%d failure%s)\n", fails ? "FAILED" : "ALL PASS", fails, fails == 1 ? "" : "s");
    return fails != 0;
}
