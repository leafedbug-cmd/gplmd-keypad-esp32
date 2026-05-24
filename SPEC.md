# Technical Specification — gplmd-keypad-esp32

## Board

| Field       | Value                        |
|-------------|------------------------------|
| Module      | ESP32 WROOM-UE               |
| Edition     | Lonely Binary Gold Edition   |
| PlatformIO  | `esp32dev`                   |
| Framework   | Arduino                      |
| Flash speed | default (40 MHz)             |
| Serial baud | 115200                       |

---

## Keypad PCB

| Field         | Value         |
|---------------|---------------|
| Part number   | GPLMD-8708TE  |
| Button count  | 10            |
| Matrix type   | 5-line any-pair |
| Unique pairs  | C(5,2) = 10   |

### Wire-to-GPIO mapping

| Wire color | Line | GPIO | Internal label |
|------------|------|------|----------------|
| Red        | K1   | 13   | KEYPAD_PINS[0] |
| Yellow     | K2   | 14   | KEYPAD_PINS[1] |
| White      | K3   | 26   | KEYPAD_PINS[2] |
| Blue       | K4   | 27   | KEYPAD_PINS[3] |
| Brown      | K5   | 25   | KEYPAD_PINS[4] |

### All 10 pairs (pair index → label)

| Index | Pair  | Label  |
|-------|-------|--------|
| 0     | K1-K2 | K1-K2  |
| 1     | K1-K3 | K1-K3  |
| 2     | K1-K4 | K1-K4  |
| 3     | K1-K5 | K1-K5  |
| 4     | K2-K3 | K2-K3  |
| 5     | K2-K4 | K2-K4  |
| 6     | K2-K5 | K2-K5  |
| 7     | K3-K4 | K3-K4  |
| 8     | K3-K5 | K3-K5  |
| 9     | K4-K5 | K4-K5  |

### Button list

| ButtonID   | Physical label | Pair (post-discovery) |
|------------|----------------|-----------------------|
| BTN_SETUP  | SETUP          | TODO                  |
| BTN_PREV   | PREV           | TODO                  |
| BTN_NEXT   | NEXT           | TODO                  |
| BTN_MENU   | MENU           | TODO                  |
| BTN_STOP   | STOP           | TODO                  |
| BTN_UP     | UP             | TODO                  |
| BTN_DOWN   | DOWN           | TODO                  |
| BTN_LEFT   | LEFT           | TODO                  |
| BTN_PLAY   | PLAY/P         | TODO                  |
| BTN_RIGHT  | RIGHT          | TODO                  |

---

## LED

| Field     | Value       |
|-----------|-------------|
| Type      | WS2812B     |
| GPIO      | 2           |
| Count     | 1           |
| Library   | FastLED ^3.6.0 |
| Protocol  | GRB         |

---

## Defines

| Define           | Default | Description                                      |
|------------------|---------|--------------------------------------------------|
| `DISCOVERY_MODE` | `1`     | 1 = pair-scan print mode; 0 = button-mapped mode |
| `LED_BRIGHTNESS` | `180`   | FastLED global brightness (0-255)                |
| `DEBOUNCE_MS`    | `50`    | Keypad debounce window in milliseconds           |
| `LED_PIN`        | `2`     | WS2812B data GPIO                                |
| `LED_COUNT`      | `1`     | Number of LEDs in chain                          |
| `TICK_MS`        | `20`    | LED animation tick interval (~50 fps)            |

---

## LED Animation State Machine

```
                         ┌─────────────────────────────────────────────┐
                         │           DISCOVERY_MODE = 1                │
                         └─────────────────────────────────────────────┘

   power-on ──► LED_IDLE_RAINBOW ◄──────────────────────────────────────┐
                     │                                                   │
              (any key pressed)                                          │
                     │                                                   │
                     ▼                                                   │
              LED_FLASH_WHITE                                            │
              (150 ms white)  ──────────────────────────────────────────┘
                                         (auto after 150 ms)


                         ┌─────────────────────────────────────────────┐
                         │           DISCOVERY_MODE = 0                │
                         └─────────────────────────────────────────────┘

   power-on ──► LED_IDLE_PURPLE ◄────────────────────── (key release)
                     │
              (key press)
                     │
                     ▼
          ┌──────────────────────┐
          │  per-button states   │
          │  LED_PLAY            │  breathing green      (continuous until release)
          │  LED_STOP            │  fast red pulse       (continuous until release)
          │  LED_PREV            │  blue fade in/out     (1.2 s, auto-exits)
          │  LED_NEXT            │  blue fade in/out     (1.2 s, auto-exits)
          │  LED_UP              │  white ramp up        (1 s, holds at 255)
          │  LED_DOWN            │  white ramp down      (1 s, holds at 0)
          │  LED_LEFT            │  cyan double-flash    (400 ms, auto-exits)
          │  LED_RIGHT           │  magenta double-flash (400 ms, auto-exits)
          │  LED_MENU            │  slow gold pulse      (continuous until release)
          │  LED_SETUP           │  fast rainbow spin    (continuous until release)
          └──────────────────────┘
                     │
              (key release)
                     │
                     └──────────────────────────────────► LED_IDLE_PURPLE


States that auto-exit (PREV, NEXT, LEFT, RIGHT) return to LED_IDLE_PURPLE
regardless of whether the key is still held, to keep animations crisp.
```

---

## Matrix scan algorithm

1. For each pin `a` in K1-K5:
   - Set `a` as OUTPUT LOW
   - Wait 5 µs for line to settle
   - For each pin `b ≠ a`: read `b` as INPUT_PULLUP
     - If `b == LOW`: a button shorts this pair → return pair index
   - Restore `a` to INPUT_PULLUP
2. If no pair detected, return -1 (no press)
3. Debounce: only emit event if pair state changed AND ≥ 50 ms since last change

No blocking delays. `delayMicroseconds(5)` is the only sub-millisecond stall, used solely for GPIO settle time.
