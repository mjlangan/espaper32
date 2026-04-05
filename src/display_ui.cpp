#include "display_ui.h"

#ifdef EPAPER_ENABLE

#define DISP_W 800
#define DISP_H 480
#define MARGIN_X 20

DisplayUI::DisplayUI()
    : _lastBtnTime(0), _btnUpLast(true), _btnDownLast(true),
      _btnSelLast(true), _btnSelDownTime(0) {}

void DisplayUI::initButtons() {
    pinMode(BTN_UP, INPUT_PULLUP);
    pinMode(BTN_DOWN, INPUT_PULLUP);
    pinMode(BTN_SEL, INPUT_PULLUP);
}

ButtonPress DisplayUI::pollButtons() {
    uint32_t now = millis();
    if (now - _lastBtnTime < DEBOUNCE_MS) return BTN_NONE;

    bool up = digitalRead(BTN_UP);
    bool down = digitalRead(BTN_DOWN);
    bool sel = digitalRead(BTN_SEL);

    ButtonPress result = BTN_NONE;

    // Check for reset combo (BTN_UP + BTN_SEL held together)
    if (!up && !sel) {
        if (_btnSelDownTime == 0) _btnSelDownTime = now;
        if (now - _btnSelDownTime > COMBO_PRESS_MS) {
            _btnSelDownTime = 0;
            _lastBtnTime = now;
            return BTN_RESET_COMBO;
        }
        return BTN_NONE;
    }

    // BTN_UP: detect release
    if (_btnUpLast == false && up == true) {
        result = BTN_UP_SHORT;
        _lastBtnTime = now;
    }
    // BTN_DOWN: detect release
    else if (_btnDownLast == false && down == true) {
        result = BTN_DOWN_SHORT;
        _lastBtnTime = now;
    }
    // BTN_SEL: track press duration
    else if (!sel && _btnSelLast) {
        _btnSelDownTime = now;
    }
    else if (sel && !_btnSelLast) {
        if (_btnSelDownTime > 0) {
            uint32_t held = now - _btnSelDownTime;
            result = (held >= LONG_PRESS_MS) ? BTN_SEL_LONG : BTN_SEL_SHORT;
            _btnSelDownTime = 0;
            _lastBtnTime = now;
        }
    }

    _btnUpLast = up;
    _btnDownLast = down;
    _btnSelLast = sel;

    return result;
}

// --- Drawing helpers ---

void DisplayUI::clearScreen() {
    epaper.fillScreen(TFT_WHITE);
}

void DisplayUI::drawCenteredText(const String& text, int y, int size) {
    epaper.setTextSize(size);
    int textWidth = text.length() * 6 * size;
    int x = (DISP_W - textWidth) / 2;
    if (x < 0) x = 0;
    epaper.drawString(text.c_str(), x, y);
}

// --- Screens ---

void DisplayUI::showProvisioningScreen(const String& apName) {
    clearScreen();

    // Title
    epaper.setTextColor(TFT_RED, TFT_WHITE);
    drawCenteredText("WiFi Setup", 30, 4);

    // Instructions
    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    epaper.setTextSize(2);
    int y = 110;
    int lineH = 35;

    drawCenteredText("1. Connect to this WiFi network:", y, 2);
    y += lineH + 10;

    // AP name in large blue text
    epaper.setTextColor(TFT_BLUE, TFT_WHITE);
    drawCenteredText(apName, y, 4);
    y += 50;

    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("2. Open a browser (or wait for", y, 2);
    y += lineH;
    drawCenteredText("the captive portal popup)", y, 2);
    y += lineH + 10;

    drawCenteredText("3. Select your home WiFi and", y, 2);
    y += lineH;
    drawCenteredText("enter its password", y, 2);

    // Footer hint
    epaper.setTextSize(1);
    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("No password required to connect to the setup network", DISP_H - 30, 1);

    epaper.update();
}

void DisplayUI::showConnectingScreen(const String& ssid) {
    clearScreen();
    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("Connecting to:", DISP_H / 2 - 40, 2);
    drawCenteredText(ssid, DISP_H / 2, 3);
    drawCenteredText("Please wait...", DISP_H / 2 + 50, 2);
    epaper.update();
}

void DisplayUI::showWelcomeScreen(const String& ip) {
    clearScreen();
    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("E-Paper Display", 60, 4);

    epaper.setTextColor(TFT_BLUE, TFT_WHITE);
    drawCenteredText("Ready for images", 130, 3);

    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("Upload an image at:", 210, 2);

    epaper.setTextColor(TFT_RED, TFT_WHITE);
    drawCenteredText("http://epaper.local", 245, 3);

    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("or  http://" + ip, 295, 2);

    drawCenteredText("Supported: JPEG, PNG, BMP, GIF", 345, 2);

    epaper.setTextSize(1);
    drawCenteredText("Hold KEY1 + KEY3 for 3 seconds to reset WiFi settings", 420, 1);

    epaper.update();
}

void DisplayUI::showProcessingScreen() {
    clearScreen();
    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText("Processing image...", DISP_H / 2 - 30, 3);
    drawCenteredText("Dithering to 6 colors", DISP_H / 2 + 20, 2);
    epaper.update();
}

void DisplayUI::showErrorScreen(const String& message) {
    clearScreen();
    epaper.setTextColor(TFT_RED, TFT_WHITE);
    drawCenteredText("Error", DISP_H / 2 - 40, 3);
    epaper.setTextColor(TFT_BLACK, TFT_WHITE);
    drawCenteredText(message, DISP_H / 2 + 10, 2);
    epaper.update();
}

#endif // EPAPER_ENABLE
