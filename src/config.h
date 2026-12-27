// PiPedal Stomp - user configuration. Everything you'd want to tweak lives here.
// Target: PiPedal Stomp Box PCB Rev 1.0, built around a Waveshare RP2350-LCD-0.96
// (pico-sdk board: waveshare_rp2350_lcd_0.96). GPIOs below follow that board;
// test/test_logic.c checks them against its pinout.
#pragma once
#include <stdint.h>
#include <stdbool.h>

// ---------------- MIDI ----------------
#define MIDI_CHANNEL        1       // 1-16. PiPedal is OMNI by default, so any channel works.
#define MIDI_CABLE          0

// ---------------- Buttons ----------------
// Wiring: button between GPIO and GND. The PCB has no pull-up resistors, so the
// internal ones are used, which is RP2350-E9 safe on A2 silicon (E9 only bites
// pull-down / floating inputs). GP8-GP12 and GP25 belong to the LCD module.
//
// Keep the rows in the order the buttons sit on the board, left to right: the
// tiles on screen and the power-up combos below both go by position.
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
    //  GPIO  note  hold  role            screen name    ref, module pin
    {   2,    60,   66,   ROLE_SNAPSHOT,  "SNAP 1" },   // S1, pin 4
    {   3,    61,   67,   ROLE_SNAPSHOT,  "SNAP 2" },   // S2, pin 5
    {   4,    62,   68,   ROLE_SNAPSHOT,  "SNAP 3" },   // S3, pin 6
    {   5,    63,   69,   ROLE_SNAPSHOT,  "SNAP 4" },   // S4, pin 7
    {   6,    64,   70,   ROLE_SNAPSHOT,  "SNAP 5" },   // S5, pin 9
    {   7,    65,   71,   ROLE_SNAPSHOT,  "SNAP 6" },   // S6, pin 10
    {  14,    73,   75,   ROLE_NEXT,      "PRESET" },   // S7, pin 19  (hold: next bank)
    {  15,    72,   74,   ROLE_PREV,      "PRESET" },   // S8, pin 20  (hold: prev bank)
};

#define DEBOUNCE_MS         100      // lockout after an accepted edge
#define HOLD_MS             600

// Power-up combos (hold while plugging in USB):
//   first + last button (SNAP 1 + PREV) -> UF2 bootloader (no need to reach BOOTSEL)
//   last two buttons    (NEXT + PREV)   -> knob setup screen (calibration saved to flash)
#define BOOTSEL_COMBO       1
#define CALIB_COMBO         1

// ---------------- Knobs (expression controls) ----------------
// One row per knob (up to 2), left to right, matching bars 1 and 2 on screen.
// The PCB wires each 20k pot between VREF and GND, wiper -> gpio, with 100 nF
// and 1 M from wiper to GND. Delete the row of a knob you haven't fitted.
//   invert 1 = fully left sends 127 (applies on top of calibration)
//
// EXP_RAW_LEFT / EXP_RAW_RIGHT are the raw counts at the two end stops. Rev 1.0
// has VREF on each pot's left-hand (counter-clockwise) terminal, so the reading
// FALLS as the knob turns clockwise; listing the left end as the higher count is
// what makes clockwise = up. They are only the fallback: run the on-screen setup
// (CALIB_COMBO) and each knob's measured ends are used instead.
typedef struct {
    uint8_t gpio;
    uint8_t cc;
    bool    invert;
} exp_cfg_t;

static const exp_cfg_t EXPRESSION[] = {
    //  GPIO  CC   invert
    {   27,   11,  0 },     // Left knob:  R1, ADC1, pin 32   (CC11 = Expression)
    {   26,    4,  0 },     // Right knob: R3, ADC0, pin 31   (CC4  = Foot Controller)
};

#define EXP_ENABLED         1
#define EXP_RAW_LEFT        4050    // fallback raw count (0-4095) fully counter-clockwise: sends 0
#define EXP_RAW_RIGHT       40      // fallback raw count fully clockwise: sends 127
#define EXP_PERIOD_MS       4
#define EXP_OVERSAMPLE      8       // ADC reads averaged per tick
#define EXP_SMOOTHING       0.3f    // IIR alpha per tick: higher = snappier, lower = smoother (~11 ms tau at 0.3)
#define EXP_SETTLE_MS       60      // a 1-step change is sent once it has held steady this long

// ---------------- User LED ----------------
// D2 on the PCB, active high. Lit while the Pi has the MIDI port open, with a
// short wink for every message sent. (D1 is wired to 3V3: power only.)
#define LED_GPIO            18      // module pin 24; -1 = no LED
#define LED_WINK_MS         40

// ---------------- Display (ST7735S, 160x80 IPS) ----------------
#define DISPLAY_ENABLED     1
#define DISPLAY_FLIP        0       // 1 = rotate 180 deg, to suit how the board sits in the box
#define DISPLAY_BRIGHTNESS  85      // backlight %, 1-100 (PWM at 30 kHz: above the audio band)
#define DISPLAY_DIM_AFTER_S 15      // dim after this many idle seconds; 0 = never
#define DISPLAY_DIM_LEVEL   12       // dimmed backlight %

// ---------------- Debug ----------------
// 1 = log every event on UART0 (J3 on the PCB: GP0 TX, 115200 8N1). Set to 0 for
// live use: blocking UART prints are the only thing on core 0 that could add latency.
#define DEBUG_LOG           1
