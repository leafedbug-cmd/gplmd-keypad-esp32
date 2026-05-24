#pragma once
#include <Arduino.h>
#include <FastLED.h>

#define LED_PIN        2
#define LED_COUNT      1
#define LED_BRIGHTNESS 180

// Animation states
enum LedState : uint8_t {
    LED_IDLE_RAINBOW,     // Discovery idle: slow HSV cycle
    LED_FLASH_WHITE,      // Discovery press: brief white flash
    LED_IDLE_PURPLE,      // Normal idle: slow breathing purple
    LED_PLAY,             // breathing green
    LED_STOP,             // solid red pulse
    LED_PREV,             // blue fade in/out (swipe left)
    LED_NEXT,             // blue fade in/out (swipe right)
    LED_UP,               // white brightness ramp up
    LED_DOWN,             // white brightness ramp down
    LED_LEFT,             // cyan flash
    LED_RIGHT,            // magenta flash
    LED_MENU,             // slow gold pulse
    LED_SETUP,            // fast rainbow spin (party)
};

class Led {
public:
    Led();
    void begin();

    // Set a new animation state
    void setState(LedState s);

    // Call every loop iteration — advances animation, calls FastLED.show() as needed
    void tick();

    LedState state() const { return _state; }

private:
    CRGB        _leds[LED_COUNT];
    LedState    _state;
    uint32_t    _stateStart;   // millis() when state was set
    uint32_t    _lastTick;     // millis() of last FastLED.show()
    uint8_t     _phase;        // generic animation phase counter
    bool        _dirty;        // needs FastLED.show()

    void _applyState();        // compute _leds[] from current state/phase
    uint8_t _breathe(uint32_t periodMs, uint8_t lo = 20, uint8_t hi = 255);
    uint8_t _ramp(uint32_t durationMs, bool up);
};
