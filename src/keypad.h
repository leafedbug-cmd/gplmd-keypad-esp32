#pragma once
#include <Arduino.h>

// GPIO pins for the 5 keypad lines (K1-K5)
static const uint8_t KEYPAD_PINS[5] = {13, 14, 26, 27, 25};

// Button IDs — pairs are (driver_index, reader_index) into KEYPAD_PINS[]
// Pair values marked TODO: run DISCOVERY_MODE to determine actual mapping
enum ButtonID : uint8_t {
    BTN_NONE = 0,
    // TODO: replace placeholder pairs after discovery run
    BTN_SETUP,   // TODO: pair ?-?
    BTN_PREV,    // TODO: pair ?-?
    BTN_NEXT,    // TODO: pair ?-?
    BTN_MENU,    // TODO: pair ?-?
    BTN_STOP,    // TODO: pair ?-?
    BTN_UP,      // TODO: pair ?-?
    BTN_DOWN,    // TODO: pair ?-?
    BTN_LEFT,    // TODO: pair ?-?
    BTN_PLAY,    // TODO: pair ?-?  (PLAY/P)
    BTN_RIGHT,   // TODO: pair ?-?
    BTN_COUNT
};

struct KeyEvent {
    ButtonID btn;
    bool pressed; // true = press, false = release
};

class Keypad {
public:
    Keypad();
    void begin();

    // Call every loop iteration. Returns a KeyEvent; btn==BTN_NONE means no event.
    KeyEvent scan();

private:
    // Which pair is currently held (-1 = none)
    int8_t _activePair;
    uint32_t _lastChangeMs;

    // Returns the pair index (0-9) that is currently shorted, or -1
    int8_t _readPair();

    // Discovery-mode pair string, e.g. "K1-K3"
    static const char* _pairLabel(uint8_t a, uint8_t b);
};

// All 10 unique pairs from C(5,2)
// Each entry: {pin_a_index, pin_b_index}
struct PairDef {
    uint8_t a; // index into KEYPAD_PINS
    uint8_t b;
};

static const PairDef PAIRS[10] = {
    {0,1},{0,2},{0,3},{0,4},
    {1,2},{1,3},{1,4},
    {2,3},{2,4},
    {3,4}
};

// Pair labels for discovery output
static const char* const PAIR_LABELS[10] = {
    "K1-K2","K1-K3","K1-K4","K1-K5",
    "K2-K3","K2-K4","K2-K5",
    "K3-K4","K3-K5",
    "K4-K5"
};

// Placeholder mapping used in Normal mode (update after discovery)
// Index = ButtonID - 1, value = index into PAIRS[]
// All set to 0 until discovery fills them in
static const uint8_t BUTTON_PAIR_MAP[10] = {
    0, // BTN_SETUP  -> TODO
    1, // BTN_PREV   -> TODO
    2, // BTN_NEXT   -> TODO
    3, // BTN_MENU   -> TODO
    4, // BTN_STOP   -> TODO
    5, // BTN_UP     -> TODO
    6, // BTN_DOWN   -> TODO
    7, // BTN_LEFT   -> TODO
    8, // BTN_PLAY   -> TODO
    9, // BTN_RIGHT  -> TODO
};
