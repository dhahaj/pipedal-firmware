# PiPedal Stomp

An 8-switch, two-expression-pedal USB-MIDI foot controller for [PiPedal](https://rerdavies.github.io/pipedal/), built on the **Waveshare RP2350-LCD-0.96** with bare **pico-sdk + TinyUSB** (no Arduino). The board's 0.96" 160×80 IPS screen shows what you just sent, which snapshot is live, both expression positions, and whether the Pi is listening.

The Pi sees it as a class-compliant USB-MIDI device called **PiPedal Stomp**, so no driver and no MIDI DIN jacks are needed.

Tested build: pico-sdk 2.2.0, arm-none-eabi-gcc 13.2, `PICO_BOARD=waveshare_rp2350_lcd_0.96`, clean under `-Wall -Wextra`.

## The screen

```
 o PIPEDAL                 o MIDI     <- Pi connected? / MIDI activity blink
 SNAPSHOT 3                           <- what kind of action
       CRUNCH                         <- big: the name from config.h
 1 [=======--] 97  2 [==-----] 24     <- expression pedals 1 and 2, live
 [1][2][3][4][5][6][<][>]             <- one tile per footswitch
```

* **Colour = action type:** cyan for snapshots, green for presets, amber for banks, violet for anything else.
* **Tiles mirror the footswitches:** a tile turns white while its switch is held. The last snapshot sent stays cyan, and that highlight clears when a preset or bank change loads something new.
* **Names come from `config.h`:** give the switches your PiPedal snapshot names (`"CLEAN"`, `"CRUNCH"`, `"LEAD"`). Long names shrink automatically to fit.
* **Two pedals, side by side:** each expression pedal gets its own numbered bar. Configure only one and you get the original full-width `EXP` bar.
* **Honest about delivery:** a press with no host connected shows **NOT SENT - NO HOST** in red rather than pretending it worked.
* **One-way state:** PiPedal doesn't send its state back over MIDI, so the screen shows what the *pedal* last sent. A change made from your phone won't appear here.

![Every screen, rendered from the firmware's own drawing code](docs/screens.png)

The display runs entirely on **core 1**. Core 0 (USB, switches, MIDI) never waits on it; it drops events into a lock-protected queue. Redraws happen only when something visible changes. The backlight PWM runs at **30 kHz**, above the audio band, so it can't whine into the rig.

## Build

```sh
export PICO_SDK_PATH=~/pico-sdk          # with lib/tinyusb submodule initialised
cmake -B build -G Ninja                  # defaults to PICO_BOARD=waveshare_rp2350_lcd_0.96
cmake --build build
# -> build/pipedal_stomp.uf2
```

The official **Raspberry Pi Pico VS Code extension** imports this folder as-is if you'd rather use an IDE. For a board without the screen, set `DISPLAY_ENABLED 0` and pass `-DPICO_BOARD=pico2` (or your board).

## Flash

* **First time:** hold BOOT, plug in USB, and drag `pipedal_stomp.uf2` onto the `RP2350` drive.
* **Afterwards (closed enclosure):** hold **switch 1 + switch 8** while plugging in. The screen shows **UPDATE**, then the pedal reboots into the UF2 bootloader. The backlight is handed to the bootloader as its copy-activity light.

## Wiring (Waveshare RP2350-LCD-0.96)

GP8–GP12 and GP25 are used by the on-board LCD, so the switches avoid them.

| Function | GPIO | Pin | Notes |
|---|---|---:|---|
| Switch 1–6 (snapshots) | GP2–GP7 | 4, 5, 6, 7, 9, 10 | Switch to GND; internal pull-ups |
| Switch 7 (prev) | GP14 | 19 | Tap = prev preset, hold = prev bank |
| Switch 8 (next) | GP15 | 20 | Tap = next preset, hold = next bank |
| Expression 1 wiper | GP26 / ADC0 | 31 | 100 nF to AGND, 1 MΩ pulldown |
| Expression 2 wiper | GP27 / ADC1 | 32 | 100 nF to AGND, 1 MΩ pulldown |
| Expression tops (both jacks) | 3V3(OUT) | 36 | **3.3 V only**, never 5 V |
| Expression bottoms (both jacks) | AGND | 33 | |
| Switch commons | GND | 3, 8, 13, 18, 23, 28, 38 | |
| Debug UART TX | GP0 | 1 | 115200 8N1, only if `DEBUG_LOG 1` |

**RP2350-E9:** On A2-stepping chips, inputs with pull-downs, or inputs left floating, can latch at about 2 V. The switches use pull-ups to GND, and both ADC pins have their digital input disabled by `adc_gpio_init()`, so this design is safe on A2 and A4 alike.

Only have one pedal jack? Delete its row from `EXPRESSION[]` in `config.h`. An ADC pin with nothing wired to it floats and would send junk CCs.

## Expression pedal setup (on-screen, saved to flash)

Hold **switch 7 + switch 8** while plugging in. The setup walks through both pedals in one pass, and the orange title bar says which one you're on (**EXPRESSION 1 SETUP**, then **EXPRESSION 2 SETUP**). For each pedal:

1. **HEEL DOWN**: rock the pedal fully back, then tap NEXT (switch 8).
2. **TOE DOWN**: rock it fully forward, then tap NEXT.
3. **SAVED**: that pedal is done, and the setup moves on to the next one (or boots after the last). Each pedal's heel/toe readings go into the last flash sector and survive firmware updates.

The screen shows the live raw ADC value of the pedal being set up, and a bar with heel/toe markers. You don't need a USB-serial adapter or a recompile. Pedals wired backwards (heel reads high) are detected and handled automatically. A sweep of under 400 counts is rejected as **TOO LITTLE TRAVEL** (usually a pedal that isn't plugged in) and that pedal's setup restarts. PREV (switch 7) **skips** the pedal on screen at any point and keeps its previous setup. To redo only pedal 2, tap PREV once to skip pedal 1.

Until a pedal is set up, the fallback range `EXP_MIN` / `EXP_MAX` in `config.h` is used for it. Firmware from before the second pedal stored one pedal's setup; this version still reads it as pedal 1, so updating doesn't lose it.

## PiPedal setup

1. **Settings → Select MIDI Input…**: tick *PiPedal Stomp*.
2. **Settings → System MIDI bindings**: bind each function with *Listen*:

| Press | Sends | Bind to |
|---|---|---|
| Switch 1–6 | Note 60–65 | Snapshot 1–6 |
| Switch 7 tap / hold | Note 70 / 72 | Previous preset / previous bank |
| Switch 8 tap / hold | Note 71 / 73 | Next preset / next bank |

3. **Preset MIDI Bindings** (the button below the pedalboard): bind **CC 11** (expression 1) and **CC 4** (expression 2) to a wah, volume, drive, etc. *Listen* picks up whichever pedal you move.

Every note number is distinct, which matters because system bindings take priority over preset bindings in PiPedal.

## config.h at a glance

| Setting | Default | What it does |
|---|---|---|
| `SWITCHES[]` | — | GPIO, notes, role, and screen name per switch |
| `EXPRESSION[]` | GP26 → CC 11, GP27 → CC 4 | GPIO, CC, and invert per expression pedal (up to 2; delete a row to drop one) |
| `HOLD_MS` | 600 | Tap/hold threshold |
| `DISPLAY_FLIP` | 0 | Rotate 180°, depending on how the board sits in the box |
| `DISPLAY_BRIGHTNESS` | 80 | Backlight %, perceptual curve |
| `DISPLAY_DIM_AFTER_S` | 0 | Dim after N idle seconds (0 = never) |
| `EXP_SMOOTHING` / `EXP_SETTLE_MS` | 0.3 / 60 | Expression response vs. noise |
| `DEBUG_LOG` | 0 | UART event log on GP0 |

## Behaviour details

* **Zero-latency debounce:** the firmware acts on the first edge, then ignores chatter for 15 ms.
* **Tap vs hold:** a hold-enabled switch sends its tap note on release if released before 600 ms, and sends its hold note at 600 ms otherwise.
* **Expression:** each pedal gets 8× oversampling plus an IIR filter (τ ≈ 11 ms), read on the same 4 ms tick. A ±1-step flicker is suppressed, but a 1-step change that holds steady for 60 ms is sent. That way noise never spams the Pi, and a parked pedal always reports its true position. The endpoints 0 and 127 always land exactly. Moving one pedal never sends the other's CC.
* **Re-plug / Pi reboot:** when the host enumerates the pedal, it immediately sends both expression positions.
* **Serial number:** taken from the flash unique ID, so two pedals can share one Pi.

## Testing without hardware

```sh
make -C test            # 14 flash-format checks (per-pedal slots, old one-pedal setup kept),
                        # then 37 logic checks: debounce, tap/hold, boot combos, screen events,
                        # expression settle/noise/endpoints, two pedals on their own CCs,
                        # one-pass setup of both (incl. reversed pedal, bad sweep, skip),
                        # saved calibration at boot, unplugged host
make -C tools/preview   # renders every screen from the real UI code to
                        # tools/preview/out/*.png (needs Pillow)
```

On the Pi: `aseqdump -l`, then `aseqdump -p "PiPedal Stomp"` and stomp.

## Fonts

`src/fonts.c` is generated by `tools/gen_fonts.py`, which renders 4-bit anti-aliased glyphs. To change faces or sizes, edit `FONTS` in that script and re-run it.

* **Spleen** 5×8 / 6×12 (pixel-crisp small text): © Frederic Cambus, BSD 2-Clause, `tools/fonts/LICENSE-spleen`.
* **Inter** / Inter Display (big labels): © The Inter Project Authors, SIL OFL 1.1, `tools/fonts/LICENSE-inter`.

## Files

```
src/config.h           pins, notes, names, timings, display options: everything you'd tweak
src/main.c             core 0: switches, expression, MIDI, boot combos, calibration flow
src/ui.c               core 1: display task, event queue, dimming
src/ui_render.c        screen layouts (pure drawing, also used by the preview tool)
src/gfx.c              framebuffer, shapes, anti-aliased text
src/lcd.c              ST7735S driver + backlight PWM
src/settings.c         per-pedal calibration in the last flash sector (CRC-checked)
src/fonts.c            generated glyph tables
src/usb_descriptors.c  USB-MIDI descriptors (VID/PID, product string, serial)
src/tusb_config.h      TinyUSB: MIDI-only, full speed
test/                  host-side logic + flash-format tests, SDK mocks
tools/                 font generator + UI preview renderer
```

The VID/PID is the pid.codes test pair (`1209:0001`), which is fine for personal use. If you ever distribute these, request a free PID from pid.codes or Raspberry Pi.
