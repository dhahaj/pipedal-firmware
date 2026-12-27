# PiPedal Stomp

Firmware for the [PiPedal Stomp Box PCB](https://github.com/dhahaj/pipedal-pcb) **Rev 1.0**: an 8-button, two-knob USB-MIDI controller for [PiPedal](https://rerdavies.github.io/pipedal/). The board carries a **Waveshare RP2350-LCD-0.96** module, and the firmware is bare **pico-sdk + TinyUSB** (no Arduino). The module's 0.96" 160×80 IPS screen shows what you just sent, which snapshot is live, both knob positions, and whether the Pi is listening.

The Pi sees it as a class-compliant USB-MIDI device called **PiPedal Stomp**, so no driver and no MIDI DIN jacks are needed.

Tested build: pico-sdk 2.3.1, arm-none-eabi-gcc 13.2, `PICO_BOARD=waveshare_rp2350_lcd_0.96`, clean under `-Wall -Wextra`.

## The screen

```
 o PIPEDAL                 o MIDI     <- Pi connected? / MIDI activity blink
 SNAPSHOT 3                           <- what kind of action
       CRUNCH                         <- big: the name from config.h
 1 [=======--] 97  2 [==-----] 24     <- left and right knob, live
 [1][2][3][4][5][6][>][<]             <- one tile per button, in board order
```

* **Colour = action type:** cyan for snapshots, green for presets, amber for banks, violet for anything else.
* **Tiles mirror the buttons:** they sit in the same order as on the board, so NEXT comes before PREV. A tile turns white while its button is held. The last snapshot sent stays cyan, and that highlight clears when a preset or bank change loads something new.
* **Names come from `config.h`:** give the buttons your PiPedal snapshot names (`"CLEAN"`, `"CRUNCH"`, `"LEAD"`). Long names shrink automatically to fit.
* **Two knobs, side by side:** bar 1 is the left knob, bar 2 the right. Configure only one and you get a single full-width `EXP` bar.
* **Honest about delivery:** a press with no host connected shows **NOT SENT - NO HOST** in red rather than pretending it worked.
* **One-way state:** PiPedal doesn't send its state back over MIDI, so the screen shows what the *controller* last sent. A change made from your phone won't appear here.

![Every screen, rendered from the firmware's own drawing code](docs/screens.png)

The display runs entirely on **core 1**. Core 0 (USB, buttons, MIDI) never waits on it; it drops events into a lock-protected queue. Redraws happen only when something visible changes. The backlight PWM runs at **30 kHz**, above the audio band, so it can't whine into the rig.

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
* **Afterwards:** hold **SNAP 1 + PREV** (the two outermost buttons) while plugging in. The screen shows **UPDATE**, then the board reboots into the UF2 bootloader. The backlight is handed to the bootloader as its copy-activity light.

`prebuilt/pipedal_stomp_rp2350_lcd_096.uf2` is a ready-made build of the default `config.h` for the Rev 1.0 PCB.

## Pinout (PCB Rev 1.0)

| Function | Ref | GPIO | Module pin | Notes |
|---|---|---|---:|---|
| SNAP 1–6 | S1–S6 | GP2–GP7 | 4, 5, 6, 7, 9, 10 | Button to GND; internal pull-ups |
| NEXT | S7 | GP14 | 19 | Tap = next preset, hold = next bank |
| PREV | S8 | GP15 | 20 | Tap = previous preset, hold = previous bank |
| Left knob | R1 | GP27 / ADC1 | 32 | CC 11, bar 1 |
| Right knob | R3 | GP26 / ADC0 | 31 | CC 4, bar 2 |
| User LED | D2 | GP18 | 24 | Active high; see below |
| Debug UART | J3 | GP0 TX, GP1 RX | 1, 2 | 115200 8N1; output only if `DEBUG_LOG 1` |
| LCD (inside the module) | M1 | GP8–GP12, GP25 | | DC, CS, CLK, DIN, RST, backlight |

GP19–GP22 and GP28 go to J1 and J2. The firmware leaves them alone.

**User LED (D2):** lit while the Pi has the MIDI port open, with a short wink for every message sent. It flickers while you turn a knob. D1 is wired to 3.3 V and only shows power.

**Knob direction:** Rev 1.0 puts VREF on each pot's counter-clockwise terminal and GND on the clockwise one, so the raw reading falls as you turn clockwise. `EXP_RAW_LEFT` / `EXP_RAW_RIGHT` in `config.h` account for that: fully left sends 0, fully right sends 127.

**RP2350-E9:** On A2-stepping chips, inputs with pull-downs, or inputs left floating, can latch at about 2 V. The buttons use pull-ups to GND, and both ADC pins have their digital input disabled by `adc_gpio_init()`, so this design is safe on A2 and A4 alike.

Fitted only one knob? Delete the other's row from `EXPRESSION[]` in `config.h`.

## Knob setup (on-screen, saved to flash)

The knobs work without this. Run it to trim out the slack at the end stops, or if the module was set up in an earlier build: **a setup saved for other wiring is still in flash and overrides `config.h`**, which can leave a knob running backwards or short of its full range.

Hold **NEXT + PREV** while plugging in. The setup walks through both knobs in one pass, and the orange title bar says which one you're on (**KNOB 1 SETUP** is the left knob, then **KNOB 2 SETUP**). For each knob:

1. **FULL LEFT**: turn the knob fully counter-clockwise, then tap NEXT.
2. **FULL RIGHT**: turn it fully clockwise, then tap NEXT.
3. **SAVED**: that knob is done, and the setup moves on to the next one (or boots after the last). Each knob's end readings go into the last flash sector and survive firmware updates.

The screen shows the live raw ADC value of the knob being set up, and a bar with markers for the two ends. You don't need a USB-serial adapter or a recompile. The direction is detected from the two readings. A sweep of under 400 counts is rejected as **TOO LITTLE TRAVEL** and that knob's setup restarts. PREV **skips** the knob on screen at any point and keeps its previous setup. To redo only knob 2, tap PREV once to skip knob 1.

## PiPedal setup

1. **Settings → Select MIDI Input…**: tick *PiPedal Stomp*.
2. **Settings → System MIDI bindings**: bind each function with *Listen*:

| Press | Sends | Bind to |
|---|---|---|
| SNAP 1–6 tap | Note 60–65 | Snapshot 1–6 |
| SNAP 1–6 hold | Note 66–71 | Anything you like |
| NEXT tap / hold | Note 73 / 75 | Next preset / next bank |
| PREV tap / hold | Note 72 / 74 | Previous preset / previous bank |

3. **Preset MIDI Bindings** (the button below the pedalboard): bind **CC 11** (left knob) and **CC 4** (right knob) to a wah, volume, drive, etc. *Listen* picks up whichever knob you move.

Every note number is distinct, which matters because system bindings take priority over preset bindings in PiPedal.

## config.h at a glance

| Setting | Default | What it does |
|---|---|---|
| `SWITCHES[]` | — | GPIO, notes, role, and screen name per button, in board order |
| `EXPRESSION[]` | GP27 → CC 11, GP26 → CC 4 | GPIO, CC, and invert per knob, left to right (up to 2; delete a row to drop one) |
| `EXP_RAW_LEFT` / `EXP_RAW_RIGHT` | 4050 / 40 | Raw readings at the end stops, used until a knob is set up on screen |
| `LED_GPIO` / `LED_WINK_MS` | 18 / 40 | User LED pin (-1 = none) and wink length |
| `DEBOUNCE_MS` | 100 | Lockout after an accepted press or release |
| `HOLD_MS` | 600 | Tap/hold threshold |
| `DISPLAY_FLIP` | 0 | Rotate 180°, if the screen reads upside down |
| `DISPLAY_BRIGHTNESS` | 85 | Backlight %, perceptual curve |
| `DISPLAY_DIM_AFTER_S` | 15 | Dim after N idle seconds (0 = never) |
| `EXP_SMOOTHING` / `EXP_SETTLE_MS` | 0.3 / 60 | Knob response vs. noise |
| `DEBUG_LOG` | 1 | UART event log on J3 (GP0); set to 0 for live use |

## Behaviour details

* **Zero-latency debounce:** the firmware acts on the first edge, then ignores chatter for `DEBOUNCE_MS`.
* **Tap vs hold:** a button with a hold note sends its tap note on release if released before 600 ms, and sends its hold note at 600 ms otherwise.
* **Knobs:** each one gets 8× oversampling plus an IIR filter (τ ≈ 11 ms), read on the same 4 ms tick. A ±1-step flicker is suppressed, but a 1-step change that holds steady for 60 ms is sent. That way noise never spams the Pi, and a parked knob always reports its true position. The endpoints 0 and 127 always land exactly. Moving one knob never sends the other's CC.
* **Re-plug / Pi reboot:** when the host enumerates the board, it immediately sends both knob positions.
* **Serial number:** taken from the flash unique ID, so two boards can share one Pi.

## Testing without hardware

```sh
make -C test            # 14 flash-format checks (per-knob slots, old one-knob setup kept),
                        # then 46 logic checks: config.h against the PCB pinout, debounce,
                        # tap/hold, boot combos, screen events, LED, knob direction and
                        # settle/noise/endpoints, two knobs on their own CCs,
                        # one-pass setup of both (incl. reversed knob, bad sweep, skip),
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
src/main.c             core 0: buttons, knobs, LED, MIDI, boot combos, calibration flow
src/ui.c               core 1: display task, event queue, dimming
src/ui_render.c        screen layouts (pure drawing, also used by the preview tool)
src/gfx.c              framebuffer, shapes, anti-aliased text
src/lcd.c              ST7735S driver + backlight PWM
src/settings.c         per-knob calibration in the last flash sector (CRC-checked)
src/fonts.c            generated glyph tables
src/usb_descriptors.c  USB-MIDI descriptors (VID/PID, product string, serial)
src/tusb_config.h      TinyUSB: MIDI-only, full speed
test/                  host-side logic + flash-format tests, SDK mocks
tools/                 font generator + UI preview renderer
```

The VID/PID is the pid.codes test pair (`1209:0001`), which is fine for personal use. If you ever distribute these, request a free PID from pid.codes or Raspberry Pi.
