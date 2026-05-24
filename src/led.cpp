#include "led.h"

// Tick interval in ms — FastLED.show() called at most this often
#define TICK_MS 20

Led::Led()
    : _state(LED_IDLE_RAINBOW), _stateStart(0), _lastTick(0), _phase(0), _dirty(true)
{}

void Led::begin() {
    FastLED.addLeds<WS2812B, LED_PIN, GRB>(_leds, LED_COUNT);
    FastLED.setBrightness(LED_BRIGHTNESS);
    _stateStart = millis();
    _applyState();
    FastLED.show();
}

void Led::setState(LedState s) {
    if (_state == s) return;
    _state      = s;
    _stateStart = millis();
    _phase      = 0;
    _dirty      = true;
}

void Led::tick() {
    uint32_t now = millis();
    if ((now - _lastTick) < TICK_MS) return;
    _lastTick = now;

    _applyState();
    if (_dirty) {
        FastLED.show();
        _dirty = false;
    }
}

// Returns a smooth 0-255 sine-like breathe value over the given period
uint8_t Led::_breathe(uint32_t periodMs, uint8_t lo, uint8_t hi) {
    uint32_t t   = (millis() - _stateStart) % periodMs;
    // Map t -> 0..255 -> sine -> lo..hi
    uint8_t raw  = (uint8_t)((t * 256UL) / periodMs);
    uint8_t sine = sin8(raw); // 0-255 sine from FastLED
    return map(sine, 0, 255, lo, hi);
}

// Returns 0-255 linear ramp over durationMs, clamps at end
uint8_t Led::_ramp(uint32_t durationMs, bool up) {
    uint32_t elapsed = millis() - _stateStart;
    if (elapsed >= durationMs) return up ? 255 : 0;
    uint8_t v = (uint8_t)((elapsed * 255UL) / durationMs);
    return up ? v : (255 - v);
}

void Led::_applyState() {
    uint32_t elapsed = millis() - _stateStart;
    CRGB c = CRGB::Black;

    switch (_state) {

    // --- Discovery idle: smooth HSV rainbow cycle (4 s period) ---
    case LED_IDLE_RAINBOW: {
        uint8_t hue = (uint8_t)((elapsed / 16) & 0xFF); // ~4 s full cycle
        c = CHSV(hue, 255, 200);
        _dirty = true;
        break;
    }

    // --- Discovery press: white flash 150 ms, then auto-return to rainbow ---
    case LED_FLASH_WHITE: {
        if (elapsed < 150) {
            c = CRGB::White;
        } else {
            setState(LED_IDLE_RAINBOW);
            return;
        }
        _dirty = true;
        break;
    }

    // --- Normal idle: slow breathing purple (3 s period) ---
    case LED_IDLE_PURPLE: {
        uint8_t v = _breathe(3000, 15, 200);
        c = CHSV(192, 255, v); // purple hue
        _dirty = true;
        break;
    }

    // --- PLAY: breathing green (2 s period) ---
    case LED_PLAY: {
        uint8_t v = _breathe(2000, 20, 220);
        c = CHSV(96, 255, v); // green
        _dirty = true;
        break;
    }

    // --- STOP: solid red with fast pulse (500 ms) ---
    case LED_STOP: {
        uint8_t v = _breathe(500, 80, 255);
        c = CHSV(0, 255, v); // red
        _dirty = true;
        break;
    }

    // --- PREV: blue fade in then out (1.2 s total) ---
    case LED_PREV: {
        uint8_t v;
        if (elapsed < 600) {
            v = (uint8_t)((elapsed * 255UL) / 600);
        } else if (elapsed < 1200) {
            v = (uint8_t)(((1200 - elapsed) * 255UL) / 600);
        } else {
            setState(LED_IDLE_PURPLE);
            return;
        }
        c = CHSV(160, 255, v); // blue
        _dirty = true;
        break;
    }

    // --- NEXT: same envelope as PREV but slightly faster hue shift ---
    case LED_NEXT: {
        uint8_t v;
        if (elapsed < 600) {
            v = (uint8_t)((elapsed * 255UL) / 600);
        } else if (elapsed < 1200) {
            v = (uint8_t)(((1200 - elapsed) * 255UL) / 600);
        } else {
            setState(LED_IDLE_PURPLE);
            return;
        }
        c = CHSV(155, 255, v); // slightly different blue
        _dirty = true;
        break;
    }

    // --- UP: white brightness ramp up over 1 s ---
    case LED_UP: {
        uint8_t v = _ramp(1000, true);
        c = CHSV(0, 0, v); // white via zero saturation
        _dirty = true;
        break;
    }

    // --- DOWN: white brightness ramp down over 1 s ---
    case LED_DOWN: {
        uint8_t v = _ramp(1000, false);
        c = CHSV(0, 0, v);
        _dirty = true;
        break;
    }

    // --- LEFT: cyan double-flash ---
    case LED_LEFT: {
        bool on = (elapsed < 80) || (elapsed >= 160 && elapsed < 240);
        c = on ? CRGB(CHSV(128, 255, 220)) : CRGB(0, 0, 0);
        if (elapsed >= 400) { setState(LED_IDLE_PURPLE); return; }
        _dirty = true;
        break;
    }

    // --- RIGHT: magenta double-flash ---
    case LED_RIGHT: {
        bool on = (elapsed < 80) || (elapsed >= 160 && elapsed < 240);
        c = on ? CRGB(CHSV(213, 255, 220)) : CRGB(0, 0, 0);
        if (elapsed >= 400) { setState(LED_IDLE_PURPLE); return; }
        _dirty = true;
        break;
    }

    // --- MENU: slow gold pulse (2.5 s) ---
    case LED_MENU: {
        uint8_t v = _breathe(2500, 30, 230);
        c = CHSV(32, 240, v); // gold/amber
        _dirty = true;
        break;
    }

    // --- SETUP: fast rainbow spin party mode (0.4 s period) ---
    case LED_SETUP: {
        uint8_t hue = (uint8_t)((elapsed / 1) & 0xFF); // very fast cycle
        c = CHSV(hue, 255, 230);
        _dirty = true;
        break;
    }

    default:
        break;
    }

    _leds[0] = c;
}
