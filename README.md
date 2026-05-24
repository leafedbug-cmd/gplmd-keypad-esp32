# gplmd-keypad-esp32

Firmware for an ESP32 WROOM-UE (Lonely Binary Gold Edition) with a GPLMD-8708TE 10-button keypad PCB and a WS2812B RGB LED.

---

## Hardware wiring

### Keypad (5-line any-pair matrix)

| Wire color | Line | GPIO |
|------------|------|------|
| Red        | K1   | 13   |
| Yellow     | K2   | 14   |
| White      | K3   | 26   |
| Blue       | K4   | 27   |
| Brown      | K5   | 25   |

All 10 buttons are encoded as unique shorted pairs across these 5 lines (C(5,2) = 10).

### WS2812B LED

| Signal | GPIO |
|--------|------|
| Data   | 2    |
| Power  | 3.3V or 5V (see LED datasheet) |
| GND    | GND  |

---

## Modes

### Phase 1 — Discovery mode (default)

`DISCOVERY_MODE 1` is set in `src/main.cpp`.

1. Build and upload (see below).
2. Open the serial monitor at **115200 baud**.
3. Press each of the 10 physical buttons one at a time.
4. The serial output prints `PRESSED: Kx-Ky` for each press.
5. Note which physical button (PLAY, STOP, etc.) maps to which pair.
6. Open `src/keypad.h` and fill in `BUTTON_PAIR_MAP[]` and the `// TODO: pair` comments on the enum.
7. Switch to Phase 2.

The LED cycles through a rainbow idle animation while no button is pressed, and flashes white briefly on each press.

### Phase 2 — Normal mode

In `src/main.cpp`, set `#define DISCOVERY_MODE 0`.

Each button triggers a unique LED animation and a serial print of the button name. Idle animation is a slow breathing purple. All animations are non-blocking.

---

## Build & upload (PlatformIO)

```bash
# Install PlatformIO CLI if needed
pip install platformio

# Build
pio run

# Upload (connect ESP32 via USB)
pio run --target upload

# Serial monitor
pio device monitor
```

Or use the PlatformIO IDE extension in VS Code — use the Upload and Monitor buttons.

---

## Project layout

```
gplmd-keypad-esp32/
├── platformio.ini
├── README.md
├── SPEC.md
└── src/
    ├── main.cpp      # setup/loop, mode switch
    ├── keypad.h/.cpp # 5-line matrix scanner, debounce, ButtonID enum
    └── led.h/.cpp    # FastLED animation state machine
```
