// PiPedal Stomp - user configuration. Everything you'd want to tweak lives here.
// Target: Waveshare RP2350-LCD-0.96 (pico-sdk board: waveshare_rp2350_lcd_0.96).
#pragma once
#include <stdint.h>
#include <stdbool.h>

// ---------------- MIDI ----------------
#define MIDI_CHANNEL        1       // 1-16. PiPedal is OMNI by default, so any channel works.
#define MIDI_CABLE          0

// ---------------- Footswitches ----------------
// Wiring: switch between GPIO and GND. Internal pull-ups are used, which is
// RP2350-E9 safe on A2 silicon (E9 only bites pull-down / floating inputs).
// GP8-GP12 and GP25 belong to the LCD on this board; don't use them here.
//
// hold_note == 0 : momentary - Note On at press, Note Off at release (fires instantly)
// hold_note != 0 : tap sends `note`, holding HOLD_MS sends `hold_note` instead
//
// `role` only changes what the SCREEN shows; the MIDI sent is just the notes.
//   ROLE_SNAPSHOT : its tile stays lit as "current snapshot"
//   ROLE_PREV     : shown as  < PRESET  (tap) /  << BANK  (hold)
//   ROLE_NEXT     : shown as  PRESET >  (tap) /  BANK >>  (hold)
//   ROLE_PLAIN    : anything else you bind (a boost bypass, a tap tempo...)
// `name` is the big text on screen. Use your PiPedal snapshot names here
// ("CLEAN", "CRUNCH", "LEAD"...) and the pedal reads like the app does.
typedef enum { ROLE_SNAPSHOT, ROLE_PREV, ROLE_NEXT, ROLE_PLAIN } sw_role_t;

typedef struct {
    uint8_t     gpio;
    uint8_t     note;
    uint8_t     hold_note;
    sw_role_t   role;
    const char *name;
} switch_cfg_t;

static const switch_cfg_t SWITCHES[] = {
    //  GPIO  note  hold  role            screen name
    {   2,    60,   66,   ROLE_SNAPSHOT,  "SNAP 1" },   // pin 4
    {   3,    61,   67,   ROLE_SNAPSHOT,  "SNAP 2" },   // pin 5
    {   4,    62,   68,   ROLE_SNAPSHOT,  "SNAP 3" },   // pin 6
    {   5,    63,   69,   ROLE_SNAPSHOT,  "SNAP 4" },   // pin 7
    {   6,    64,   70,   ROLE_SNAPSHOT,  "SNAP 5" },   // pin 9
    {   7,    65,   71,   ROLE_SNAPSHOT,  "SNAP 6" },   // pin 10
    {  19,    72,   74,   ROLE_PREV,      "PRESET" },   // pin 24  (hold: prev bank)
    {  18,    73,   75,   ROLE_NEXT,      "PRESET" },   // pin 25  (hold: next bank)
};

#define DEBOUNCE_MS         100      // lockout after an accepted edge
#define HOLD_MS             600

// Power-up combos (hold while plugging in USB):
//   first + last switch  -> UF2 bootloader (no need to open the enclosure for BOOTSEL)
//   last two switches    -> expression pedal setup screen (calibration saved to flash)
#define BOOTSEL_COMBO       1
#define CALIB_COMBO         1

// ---------------- Expression pedals ----------------
// One row per pedal jack (up to 2). TRS jack: pot ends to 3V3 / AGND (3.3 V only),
// wiper -> gpio. 100 nF wiper-to-AGND for RC filtering; 1 M pulldown so an
// empty jack parks at 0. ADC pins on this board: GP26-28.
// Delete the row of a jack you haven't wired: a floating ADC pin wanders and
// would send junk CCs.
//   invert 1 = heel sends 127 (applies on top of calibration)
// EXP_MIN / EXP_MAX are only the fallback: run the on-screen setup once
// (CALIB_COMBO) and each pedal's measured heel/toe values are used instead.
typedef struct {
    uint8_t gpio;
    uint8_t cc;
    bool    invert;
} exp_cfg_t;

static const exp_cfg_t EXPRESSION[] = {
    //  GPIO  CC   invert
    {   26,   11,  0 },     // EXP 1: ADC0, pin 31   (CC11 = Expression)
    {   28,    4,  0 },     // EXP 2: ADC2, pin 34   (CC4  = Foot Controller)
};

#define EXP_ENABLED         1
#define EXP_MIN             40      // fallback heel-down raw count (0-4095)
#define EXP_MAX             4050    // fallback toe-down raw count
#define EXP_PERIOD_MS       4
#define EXP_OVERSAMPLE      8       // ADC reads averaged per tick
#define EXP_SMOOTHING       0.3f    // IIR alpha per tick: higher = snappier, lower = smoother (~11 ms tau at 0.3)
#define EXP_SETTLE_MS       60      // a 1-step change is sent once it has held steady this long

// ---------------- Display (ST7735S, 160x80 IPS) ----------------
#define DISPLAY_ENABLED     1
#define DISPLAY_FLIP        0       // 1 = rotate 180 deg, to suit how the board sits in the box
#define DISPLAY_BRIGHTNESS  85      // backlight %, 1-100 (PWM at 30 kHz: above the audio band)
#define DISPLAY_DIM_AFTER_S 15      // dim after this many idle seconds; 0 = never
#define DISPLAY_DIM_LEVEL   12       // dimmed backlight %

// ---------------- Debug ----------------
// 1 = log every event on UART0 (GP0 TX, 115200 8N1). Off by default: blocking
// UART prints are the only thing on core 0 that could add latency.
#define DEBUG_LOG           1
