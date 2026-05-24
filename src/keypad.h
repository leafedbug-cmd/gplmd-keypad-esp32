#pragma once
#include <Arduino.h>

// GPIO pins for the 5 keypad lines (K1-K5)
static const uint8_t KEYPAD_PINS[5] = {13, 14, 26, 27, 25};

// Button IDs — verified by discovery run 2026-05-24
enum ButtonID : uint8_t {
    BTN_NONE = 0,
    BTN_SETUP,   // K1-K2
    BTN_PREV,    // K1-K4
    BTN_NEXT,    // K1-K5
    BTN_MENU,    // K1-K3
    BTN_STOP,    // K2-K4
    BTN_UP,      // K2-K5
    BTN_DOWN,    // K3-K5
    BTN_LEFT,    // K4-K5
    BTN_PLAY,    // K3-K4  (PLAY/P)
    BTN_RIGHT,   // K2-K3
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

// Index = ButtonID - 1, value = index into PAIRS[]
// Verified by discovery run 2026-05-24
static const uint8_t BUTTON_PAIR_MAP[10] = {
    0, // BTN_SETUP  -> K1-K2 (PAIRS[0])
    2, // BTN_PREV   -> K1-K4 (PAIRS[2])
    3, // BTN_NEXT   -> K1-K5 (PAIRS[3])
    1, // BTN_MENU   -> K1-K3 (PAIRS[1])
    5, // BTN_STOP   -> K2-K4 (PAIRS[5])
    6, // BTN_UP     -> K2-K5 (PAIRS[6])
    8, // BTN_DOWN   -> K3-K5 (PAIRS[8])
    9, // BTN_LEFT   -> K4-K5 (PAIRS[9])
    7, // BTN_PLAY   -> K3-K4 (PAIRS[7])
    4, // BTN_RIGHT  -> K2-K3 (PAIRS[4])
};
