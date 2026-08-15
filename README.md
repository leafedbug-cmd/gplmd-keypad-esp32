# gplmd-keypad-esp32

Firmware for two ESP32-WROOM-32UE boards connected to a GPLMD-8708TE 10-button keypad.

The primary ESP32 scans the keypad. The secondary ESP32 receives button press and release events from the primary over UART.
The secondary ESP32 also boots as the default network node: it starts a local AP, runs WiFi/BLE/Bluetooth Classic scanners, and serves a browser visualizer.

Repository recovery details: [docs/REPOSITORY-IDENTITY.md](docs/REPOSITORY-IDENTITY.md).

---

## Hardware wiring

### Keypad to primary ESP32

| Wire color | Line | Primary GPIO |
|------------|------|--------------|
| Red        | K1   | 13           |
| Yellow     | K2   | 14           |
| White      | K3   | 26           |
| Blue       | K4   | 27           |
| Brown      | K5   | 25           |

All 10 buttons are encoded as unique shorted pairs across these 5 lines (C(5,2) = 10).

### Primary ESP32 to secondary ESP32

| Primary ESP32-WROOM-32UE | Secondary ESP32-WROOM-32UE |
|--------------------------|----------------------------|
| 3.3V                     | 3.3V                       |
| GND                      | GND                        |
| GPIO17 TX                | GPIO16 RX                  |
| GPIO16 RX                | GPIO17 TX                  |

Use a common ground. If both boards are powered by USB while programming or monitoring, do not also tie both 3.3V regulator outputs together.

### RGB status LED

Both firmware images drive a one-pixel WS2812B-compatible status LED on GPIO2.

| RGB LED signal | ESP32 GPIO |
|----------------|------------|
| Data           | GPIO2      |
| Power          | 3.3V       |
| GND            | GND        |

---

## UART protocol

The primary sends one newline-terminated event per keypad state change:

```text
P:PLAY
R:PLAY
```

`P:` means pressed. `R:` means released.

The secondary sends status and scan telemetry back over the same UART link:

```text
>MODE INQUIRY
>DEV 0 AA:BB:CC:11:22:33 rssi=-52 cod=0x5a020c MyPhone *NEW*
CSV:WIFI,ssid,AA:BB:CC:11:22:33,-61,6
```

---

## Firmware

### Primary ESP32

Build from the repository root:

```bash
pio run
pio run --target upload
pio device monitor
```

The primary prints local keypad events on USB serial and forwards them to the secondary on `Serial2` at 115200 baud using GPIO16/17.

### Secondary ESP32

Build from `second-wroom/`:

```bash
cd second-wroom
pio run
pio run --target upload
pio device monitor
```

The secondary listens on `Serial2` at 115200 baud using GPIO16/17, flashes its RGB LED for keypad events, and starts the network scanner UI.

Keypad controls handled by the secondary:

| Button | Action |
|--------|--------|
| MENU | Advance `IDLE -> INQUIRY -> SDP -> OBEX -> IDLE` |
| SETUP | Step backward through modes |
| PLAY/P | Run inquiry scanning in INQUIRY mode; emit fallback notices in SDP/OBEX |
| STOP | Cancel scanning and return to IDLE |
| UP/DOWN | Select a discovered Bluetooth Classic target |

Default network service:

| Field | Value |
|-------|-------|
| WiFi mode | AP + STA, with AP enabled by default |
| Local AP SSID | `GPLMD-NET` |
| Local AP password | `gplmd5793` |
| Visualizer URL | `http://192.168.42.1/` |
| JSON API | `http://192.168.42.1/api` |

The AP provides the scanner/visualizer service. It is not configured as an internet pass-through router.

---

## Project layout

```text
gplmd-keypad-esp32/
|-- platformio.ini
|-- README.md
|-- SPEC.md
|-- src/
|   |-- main.cpp       # primary ESP32 setup/loop and UART forwarding
|   `-- keypad.h/.cpp  # 5-line matrix scanner and button map
`-- second-wroom/
    |-- platformio.ini
    `-- src/main.c     # secondary ESP-IDF scanner, AP, and browser UI
```
