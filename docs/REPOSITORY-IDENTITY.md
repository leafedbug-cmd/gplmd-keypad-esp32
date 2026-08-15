# Repository Identity

- Canonical name: GPLMD Keypad ESP32
- Purpose: Dual ESP32-WROOM-32UE firmware for a GPLMD-8708TE keypad, UART events, scanners, and a browser visualizer.
- Remote: `leafedbug-cmd/gplmd-keypad-esp32`
- Required base branch: `master`; recovery branch: `scanner-helper`
- Recovery commit: `4b6765d` (`Add scanner helper and secondary ESP32 firmware`)
- Aliases: `gplmd-keypad-esp32`, `second-wroom`, `scanner-helper`, `GPLMD-NET`.
- Entry points: `src/main.cpp`, `second-wroom/src/main.c`, `capture_scan.py`
- Manifests: `platformio.ini`, `second-wroom/platformio.ini`
- Build: `pio run`; `pio run -d second-wroom`
- Generated artifacts: `.pio/build/` and `second-wroom/.pio/build/`; ignored.

Search terms: GPLMD-8708TE GPLMD-NET gplmd-keypad-esp32 second-wroom scanner-helper capture_scan.py.
