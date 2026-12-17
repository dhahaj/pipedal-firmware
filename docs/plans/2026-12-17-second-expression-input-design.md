# Second expression input: design

Date: 2026-12-17. Status: implemented.

## Goal

A second expression pedal, on its own TRS jack, that sends its own CC and
has its own calibration, shown on screen next to the first.

## Decisions

| Topic | Decision | Why |
|---|---|---|
| Pin | GP27 / ADC1, header pin 32 | Next ADC pin; GP26-28 are the only ADC pins on the board's header. Wired like EXP 1 (100 nF + 1 MΩ to AGND). |
| CC | CC 4 (Foot Controller) | Distinct from CC 11; PiPedal binds by *Listen*, so any number works. |
| Config | `EXPRESSION[]` table in `config.h`: GPIO, CC, invert per row | Same shape as `SWITCHES[]`. Deleting a row removes that pedal (a floating ADC pin would send junk). `EXP_MIN`/`EXP_MAX` stay as the shared fallback. |
| Limit | Up to 2 rows | The main screen has room for two bars. |
| Sampling | Same 4 ms tick; `adc_select_input()` before each pedal's 8-sample burst | The 100 nF on each wiper makes channel switching clean. ~32 µs per tick for both. |
| Calibration | One pass: EXP 1 heel/toe, then EXP 2 heel/toe. PREV skips the pedal on screen and keeps its previous setup. | Chosen by the user over "pick the pedal first" and "separate combo": same controls as today, nothing hidden. |
| Flash | Settings v2: per-pedal heel/toe slots (4 reserved), `0xFFFF` = not set up. A v1 block still loads as EXP 1. Saving one pedal keeps the others. | Existing calibration survives the update. |
| Screen | Two pedals: the EXP row splits into two half-width bars. One pedal: unchanged. Setup header names the pedal. | Both positions visible at a glance. |

## Behaviour

* Each pedal has its own filter, settle timer, last-sent value, and calibrated range.
* Moving one pedal never sends the other's CC.
* On (re)mount both positions are pushed.
* Setup screens: `EXPRESSION 1 SETUP` / `EXPRESSION 2 SETUP` header; hint `PREV = skip`;
  the skip screen reads `SKIPPED / previous setup kept`.
* With one row in `EXPRESSION[]` every screen is pixel-identical to the
  one-pedal firmware (checked against the old `docs/screens.png`), including
  `EXPRESSION SETUP`, `PREV = cancel` and `CANCELLED`.
* The two meters sit 8 px apart so the first value can't run into the second label.

## Testing

* `test/test_logic.c`: per-channel mock ADC; EXP 2 sends CC 4 independently;
  re-mount pushes both; one-pass calibration (both saved, skip either, bad sweep
  then skip); saved calibration for both loaded at boot.
* `test/test_settings.c` (new): `settings.c` against a fake flash: erased flash,
  v1 block migrates to EXP 1, saving EXP 2 keeps EXP 1, round trip, bad CRC.
* `tools/preview`: renders the split bar and the EXP 2 setup screens.
