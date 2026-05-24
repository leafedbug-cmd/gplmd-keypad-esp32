#include <Arduino.h>
#include "keypad.h"
#include "led.h"

// ── Mode selection ────────────────────────────────────────────────────────────
// Set to 1 to run discovery mode (prints pressed pairs to serial).
// Set to 0 for normal button-mapped operation.
#define DISCOVERY_MODE 1

Keypad keypad;
Led    led;

// ── Discovery helpers ─────────────────────────────────────────────────────────
#if DISCOVERY_MODE

// Returns the pair index that is currently active, scanning raw hardware.
// Reuses internal logic via a helper that exposes the raw pair index.
// In discovery mode we use evt.btn as a 1-based pair index (1-10).
static void handleDiscovery(const KeyEvent& evt) {
    if (evt.btn == BTN_NONE) return;

    uint8_t pairIdx = (uint8_t)(evt.btn) - 1; // 0-based pair index

    if (evt.pressed) {
        Serial.print("PRESSED: ");
        Serial.println(PAIR_LABELS[pairIdx]);
        led.setState(LED_FLASH_WHITE);
    } else {
        Serial.print("released: ");
        Serial.println(PAIR_LABELS[pairIdx]);
        // LED already transitions back to rainbow inside led.cpp
    }
}

#else // Normal mode

static const char* btnName(ButtonID b) {
    switch (b) {
        case BTN_SETUP: return "SETUP";
        case BTN_PREV:  return "PREV";
        case BTN_NEXT:  return "NEXT";
        case BTN_MENU:  return "MENU";
        case BTN_STOP:  return "STOP";
        case BTN_UP:    return "UP";
        case BTN_DOWN:  return "DOWN";
        case BTN_LEFT:  return "LEFT";
        case BTN_PLAY:  return "PLAY/P";
        case BTN_RIGHT: return "RIGHT";
        default:        return "?";
    }
}

static LedState ledForButton(ButtonID b) {
    switch (b) {
        case BTN_PLAY:  return LED_PLAY;
        case BTN_STOP:  return LED_STOP;
        case BTN_PREV:  return LED_PREV;
        case BTN_NEXT:  return LED_NEXT;
        case BTN_UP:    return LED_UP;
        case BTN_DOWN:  return LED_DOWN;
        case BTN_LEFT:  return LED_LEFT;
        case BTN_RIGHT: return LED_RIGHT;
        case BTN_MENU:  return LED_MENU;
        case BTN_SETUP: return LED_SETUP;
        default:        return LED_IDLE_PURPLE;
    }
}

static void handleNormal(const KeyEvent& evt) {
    if (evt.btn == BTN_NONE) return;

    if (evt.pressed) {
        Serial.print("BTN: ");
        Serial.println(btnName(evt.btn));
        led.setState(ledForButton(evt.btn));
    } else {
        led.setState(LED_IDLE_PURPLE);
    }
}

#endif // DISCOVERY_MODE

// ── Arduino entry points ──────────────────────────────────────────────────────

void setup() {
    Serial.begin(115200);
    delay(200); // let serial settle

#if DISCOVERY_MODE
    Serial.println("=== DISCOVERY MODE ===");
    Serial.println("Press each button; read the pair label, then fill in BUTTON_PAIR_MAP in keypad.h");
    led.begin();
    led.setState(LED_IDLE_RAINBOW);
#else
    Serial.println("=== NORMAL MODE ===");
    led.begin();
    led.setState(LED_IDLE_PURPLE);
#endif

    keypad.begin();
}

void loop() {
    KeyEvent evt = keypad.scan();

#if DISCOVERY_MODE
    handleDiscovery(evt);
#else
    handleNormal(evt);
#endif

    led.tick();
}
