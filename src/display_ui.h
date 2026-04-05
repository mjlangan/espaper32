#pragma once

#include <Arduino.h>
#include "driver.h"
#include "TFT_eSPI.h"

// Forward declare EPaper since it's defined via Seeed_GFX includes
#ifdef EPAPER_ENABLE
extern EPaper epaper;
#endif

// Button pins (active LOW)
#define BTN_UP    2   // KEY1 - GPIO2
#define BTN_DOWN  3   // KEY2 - GPIO3
#define BTN_SEL   5   // KEY3 - GPIO5

// Button press types
enum ButtonPress {
    BTN_NONE,
    BTN_UP_SHORT,
    BTN_DOWN_SHORT,
    BTN_SEL_SHORT,
    BTN_SEL_LONG,
    BTN_RESET_COMBO   // KEY1+KEY3 held ~3s
};

class DisplayUI {
public:
    DisplayUI();

    // Initialize button GPIOs
    void initButtons();

    // Poll buttons with debounce. Returns press type.
    ButtonPress pollButtons();

    // --- Screen drawing functions ---

    // Show AP provisioning instructions (connect to AP, open browser)
    void showProvisioningScreen(const String& apName);

    // Show "Connecting to <ssid>..."
    void showConnectingScreen(const String& ssid);

    // Show welcome/idle screen with IP address
    void showWelcomeScreen(const String& ip);

    // Show "Processing image..."
    void showProcessingScreen();

    // Show error message
    void showErrorScreen(const String& message);

private:
    void clearScreen();
    void drawCenteredText(const String& text, int y, int size = 2);

    // Debounce state
    uint32_t _lastBtnTime;
    bool _btnUpLast;
    bool _btnDownLast;
    bool _btnSelLast;
    uint32_t _btnSelDownTime;
    static const uint32_t DEBOUNCE_MS = 50;
    static const uint32_t LONG_PRESS_MS = 2000;
    static const uint32_t COMBO_PRESS_MS = 3000;
};
