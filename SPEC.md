# Technical Specification - gplmd-keypad-esp32

## Boards

| Role      | Module             | PlatformIO env | Framework | Serial baud |
|-----------|--------------------|----------------|-----------|-------------|
| Primary   | ESP32-WROOM-32UE   | `esp32dev`     | Arduino   | 115200      |
| Secondary | ESP32-WROOM-32UE   | `second-wroom` | ESP-IDF   | 115200      |

The primary scans the keypad and forwards button events to the secondary over UART.
The secondary runs the default WiFi AP, scanner, and web visualizer.

---

## Keypad PCB

| Field         | Value           |
|---------------|-----------------|
| Part number   | GPLMD-8708TE    |
| Button count  | 10              |
| Matrix type   | 5-line any-pair |
| Unique pairs  | C(5,2) = 10     |

### Wire-to-GPIO mapping

| Wire color | Line | Primary GPIO | Internal label |
|------------|------|--------------|----------------|
| Red        | K1   | 13           | KEYPAD_PINS[0] |
| Yellow     | K2   | 14           | KEYPAD_PINS[1] |
| White      | K3   | 26           | KEYPAD_PINS[2] |
| Blue       | K4   | 27           | KEYPAD_PINS[3] |
| Brown      | K5   | 25           | KEYPAD_PINS[4] |

### Button list

| ButtonID   | Physical label | Pair  |
|------------|----------------|-------|
| BTN_SETUP  | SETUP          | K1-K2 |
| BTN_PREV   | PREV           | K1-K4 |
| BTN_NEXT   | NEXT           | K1-K5 |
| BTN_MENU   | MENU           | K1-K3 |
| BTN_STOP   | STOP           | K2-K4 |
| BTN_UP     | UP             | K2-K5 |
| BTN_DOWN   | DOWN           | K3-K5 |
| BTN_LEFT   | LEFT           | K4-K5 |
| BTN_PLAY   | PLAY/P         | K3-K4 |
| BTN_RIGHT  | RIGHT          | K2-K3 |

---

## Board-to-board UART

| Primary ESP32-WROOM-32UE | Secondary ESP32-WROOM-32UE | Purpose |
|--------------------------|----------------------------|---------|
| 3.3V                     | 3.3V                       | Power   |
| GND                      | GND                        | Ground  |
| GPIO17                   | GPIO16                     | Primary TX -> secondary RX |
| GPIO16                   | GPIO17                     | Primary RX <- secondary TX |

| Field    | Value    |
|----------|----------|
| UART     | Serial2  |
| Baud     | 115200   |
| Data     | 8 bits   |
| Parity   | None     |
| Stop     | 1 bit    |

Protocol:

```text
P:<button-name>\n
R:<button-name>\n
```

Examples:

```text
P:PLAY/P
R:PLAY/P
```

---

## Secondary RGB LED

| Field     | Value       |
|-----------|-------------|
| Type      | WS2812B-compatible RGB LED |
| GPIO      | 2           |
| Count     | 1           |
| Driver    | ESP-IDF RMT |
| Protocol  | GRB         |

The secondary ESP32 flashes this RGB LED for each `P:` event received from the primary ESP32.

---

## Secondary Network Mode

| Field | Value |
|-------|-------|
| WiFi mode | AP + STA, with AP enabled by default |
| Upstream STA | not configured by default |
| Local AP SSID | `GPLMD-NET` |
| Local AP password | `gplmd5793` |
| Local AP IP | `192.168.42.1` |
| HTTP UI | `http://192.168.42.1/` |
| API | `http://192.168.42.1/api` |
| WiFi scan interval | 30 s |
| Bluetooth Classic scan interval | 45 s |
| BLE scan interval | 45 s |

The scanner/visualizer is the default board B boot path. The AP is available without an upstream hotspot.

The AP is for local scanner visualization and is not configured as an internet pass-through router.

### Secondary keypad mode map

| Button | Action |
|--------|--------|
| MENU | Advance `IDLE -> INQUIRY -> SDP -> OBEX -> IDLE` |
| SETUP | Step backward through modes |
| PLAY/P | Run inquiry scanning in INQUIRY mode; emit fallback notices in SDP/OBEX |
| STOP | Cancel scanning and return to IDLE |
| UP/DOWN | Select a discovered Bluetooth Classic target |

On-device SDP and OBEX push are not wired in this firmware. SDP mode reports the selected target and directs the operator to the BlueZ fallback. OBEX mode emits the same explicit fallback notice.

---

## Defines

| Define           | Default | Description                                      |
|------------------|---------|--------------------------------------------------|
| `DISCOVERY_MODE` | `0`     | 1 = pair-scan print mode; 0 = button-mapped mode |
| `DEBOUNCE_MS`    | `50`    | Keypad debounce window in milliseconds           |

---

## Matrix scan algorithm

1. For each pin `a` in K1-K5:
   - Set `a` as OUTPUT LOW
   - Wait 5 us for line to settle
   - For each pin `b != a`: read `b` as INPUT_PULLUP
   - If `b == LOW`: a button shorts this pair, so return the pair index
   - Restore `a` to INPUT_PULLUP
2. If no pair is detected, return -1.
3. Debounce: only emit an event if pair state changed and at least 50 ms elapsed since the last accepted change.

No blocking delays. `delayMicroseconds(5)` is the only sub-millisecond stall, used solely for GPIO settle time.
