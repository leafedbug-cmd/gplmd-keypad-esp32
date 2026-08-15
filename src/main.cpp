#include <Arduino.h>
#include <FastLED.h>
#include "keypad.h"

#define DISCOVERY_MODE 0

Keypad keypad;

#define RGB_LED_PIN           2
#define RGB_LED_COUNT         1
#define STATUS_RGB_BRIGHTNESS 180
#define KEY_BLIP_MS           90

static CRGB rgb[RGB_LED_COUNT];
static CRGB lastShown = CRGB::Black;
static uint32_t keyBlipUntil = 0;

enum UiMode { UI_IDLE = 0, UI_INQUIRY, UI_SDP, UI_OBEX };
static UiMode g_uiMode = UI_IDLE;

static void showColor(const CRGB& color) {
    if (color != lastShown) {
        rgb[0] = color;
        FastLED.show();
        lastShown = color;
    }
}

static void flashRgb(const char* /*buttonName*/) {
    keyBlipUntil = millis() + KEY_BLIP_MS;
}

static void renderLed() {
    uint32_t now = millis();
    CRGB c;
    if (keyBlipUntil && (int32_t)(now - keyBlipUntil) < 0) {
        c = CRGB(70, 70, 70);
    } else {
        switch (g_uiMode) {
            case UI_INQUIRY: c = ((now / 400) % 2) ? CRGB(0, 0, 0) : CRGB::Blue;   break;
            case UI_SDP:     c = CRGB::Purple;                                     break;
            case UI_OBEX:    c = ((now / 150) % 2) ? CRGB(0, 0, 0) : CRGB::Red;    break;
            case UI_IDLE:    default:         c = CRGB(0, 16, 0);                                   break;
        }
    }
    showColor(c);
}

static void setUiModeByName(const char* name) {
    if (strcmp(name, "IDLE") == 0) g_uiMode = UI_IDLE;
    else if (strcmp(name, "INQUIRY") == 0) g_uiMode = UI_INQUIRY;
    else if (strcmp(name, "SDP") == 0) g_uiMode = UI_SDP;
    else if (strcmp(name, "OBEX") == 0) g_uiMode = UI_OBEX;
}

#if !DISCOVERY_MODE
static void pumpUplink() {
    static char buf[256];
    static size_t used = 0;
    while (Serial2.available()) {
        char c = (char)Serial2.read();
        if (c == 13) continue;
        if (c == 10) {
            buf[used] = 0;
            if (used > 0) {
                if (strncmp(buf, "CSV:", 4) == 0) Serial.println(buf);
                else { Serial.print("[B] "); Serial.println(buf); }
                if (buf[0] == 62 && strncmp(buf, ">MODE ", 6) == 0) setUiModeByName(buf + 6);
            }
            used = 0;
        } else if (used < sizeof(buf) - 1) {
            buf[used++] = c;
        } else { used = 0; }
    }
}
#endif

static const char* btnName(ButtonID b) {
    switch (b) {
        case BTN_SETUP: return "SETUP"; case BTN_PREV: return "PREV"; case BTN_NEXT: return "NEXT"; case BTN_MENU: return "MENU";
        case BTN_STOP: return "STOP"; case BTN_UP: return "UP"; case BTN_DOWN: return "DOWN"; case BTN_LEFT: return "LEFT";
        case BTN_PLAY: return "PLAY/P"; case BTN_RIGHT: return "RIGHT"; default: return "?";
    }
}

static void handleNormal(const KeyEvent& evt) {
    if (evt.btn == BTN_NONE) return;
    if (evt.pressed) {
        const char* name = btnName(evt.btn);
        Serial.print("BTN: "); Serial.println(name);
        Serial2.print("P:"); Serial2.println(name);
        flashRgb(name);
    } else {
        const char* name = btnName(evt.btn);
        Serial.print("REL: "); Serial.println(name);
        Serial2.print("R:"); Serial2.println(name);
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);
    FastLED.addLeds<WS2812B, RGB_LED_PIN, GRB>(rgb, RGB_LED_COUNT);
    FastLED.setBrightness(STATUS_RGB_BRIGHTNESS);
    showColor(CRGB::Black);
    Serial.println("=== NORMAL MODE ===");
    Serial2.begin(115200, SERIAL_8N1, 16, 17);
    keypad.begin();
}

void loop() {
    KeyEvent evt = keypad.scan();
    handleNormal(evt);
    pumpUplink();
    renderLed();
}
