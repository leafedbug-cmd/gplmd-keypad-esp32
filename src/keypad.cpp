#include "keypad.h"

#define DEBOUNCE_MS 50

Keypad::Keypad() : _activePair(-1), _lastChangeMs(0) {}

void Keypad::begin() {
    for (uint8_t i = 0; i < 5; i++) {
        pinMode(KEYPAD_PINS[i], INPUT_PULLUP);
    }
}

// Drive each pin LOW one at a time, read the others.
// Returns pair index (0-9) if a pair is shorted, else -1.
int8_t Keypad::_readPair() {
    for (uint8_t a = 0; a < 5; a++) {
        // Drive pin a LOW
        pinMode(KEYPAD_PINS[a], OUTPUT);
        digitalWrite(KEYPAD_PINS[a], LOW);
        delayMicroseconds(5); // settle

        for (uint8_t b = 0; b < 5; b++) {
            if (b == a) continue;
            if (digitalRead(KEYPAD_PINS[b]) == LOW) {
                // Restore before returning
                pinMode(KEYPAD_PINS[a], INPUT_PULLUP);
                // Find pair index
                for (uint8_t p = 0; p < 10; p++) {
                    if ((PAIRS[p].a == a && PAIRS[p].b == b) ||
                        (PAIRS[p].a == b && PAIRS[p].b == a)) {
                        return (int8_t)p;
                    }
                }
            }
        }

        pinMode(KEYPAD_PINS[a], INPUT_PULLUP);
    }
    return -1;
}

KeyEvent Keypad::scan() {
    KeyEvent evt = {BTN_NONE, false};

    int8_t raw = _readPair();
    uint32_t now = millis();

    if (raw == _activePair) {
        // No state change
        return evt;
    }

    // State changed — apply debounce
    if ((now - _lastChangeMs) < DEBOUNCE_MS) {
        return evt;
    }

    _lastChangeMs = now;

    if (_activePair >= 0 && raw < 0) {
        // Release
        evt.btn    = BTN_NONE; // caller can detect release via pressed=false
        evt.pressed = false;
        // Emit a release for the previously active button
#ifdef DISCOVERY_MODE
#if DISCOVERY_MODE
        evt.btn = BTN_SETUP; // dummy — discovery doesn't use BTN enum for release
#endif
#else
        // Find which ButtonID maps to _activePair
        for (uint8_t i = 0; i < 10; i++) {
            if (BUTTON_PAIR_MAP[i] == (uint8_t)_activePair) {
                evt.btn = (ButtonID)(i + 1);
                break;
            }
        }
#endif
        _activePair = -1;
        return evt;
    }

    if (raw >= 0) {
        // New press
        _activePair = raw;
        evt.pressed = true;

#ifdef DISCOVERY_MODE
#if DISCOVERY_MODE
        evt.btn = (ButtonID)(raw + 1); // repurpose enum value as pair index in discovery
#else
        for (uint8_t i = 0; i < 10; i++) {
            if (BUTTON_PAIR_MAP[i] == (uint8_t)raw) {
                evt.btn = (ButtonID)(i + 1);
                break;
            }
        }
#endif
#else
        for (uint8_t i = 0; i < 10; i++) {
            if (BUTTON_PAIR_MAP[i] == (uint8_t)raw) {
                evt.btn = (ButtonID)(i + 1);
                break;
            }
        }
#endif
    }

    return evt;
}
