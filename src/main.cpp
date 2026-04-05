#include <Arduino.h>
#include <ESPmDNS.h>
#include "driver.h"
#include "TFT_eSPI.h"
#include "wifi_manager.h"
#include "display_ui.h"
#include "web_server.h"
#include "image_processor.h"

#define MDNS_HOSTNAME "epaper"

#ifdef EPAPER_ENABLE
EPaper epaper;
#endif

WiFiManager wifiMgr;
DisplayUI ui;
WebServerManager webServer;

// Run the AP-based WiFi provisioning flow.
// Shows instructions on e-paper, starts AP with captive portal,
// waits until user configures WiFi via their phone/laptop.
static void runProvisioning() {
    String apName = wifiMgr.getAPName();
    ui.showProvisioningScreen(apName);
    wifiMgr.startProvisioningAP();

    // Poll until provisioning completes
    while (!wifiMgr.isProvisioned()) {
        wifiMgr.handleDNS();

        // Allow reset combo even during provisioning
        ButtonPress btn = ui.pollButtons();
        if (btn == BTN_RESET_COMBO) {
            wifiMgr.clearCredentials();
            ESP.restart();
        }

        delay(10);
    }

    // Connected — tear down AP
    wifiMgr.stopProvisioningAP();
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== E-Paper Display Starting ===");

    if (psramFound()) {
        Serial.printf("PSRAM: %u bytes free\n", ESP.getFreePsram());
    } else {
        Serial.println("WARNING: No PSRAM detected!");
    }

#ifdef EPAPER_ENABLE
    epaper.begin();
    ui.initButtons();

    // Initialize the TCP/IP stack before starting the web server
    WiFi.mode(WIFI_STA);

    // Start the web server — one server, one port, always running
    webServer.begin(&wifiMgr);

    // Try saved credentials first
    String ssid, password;
    if (wifiMgr.hasCredentials() && wifiMgr.loadCredentials(ssid, password)) {
        Serial.printf("Found saved WiFi: %s\n", ssid.c_str());
        ui.showConnectingScreen(ssid);

        if (wifiMgr.connect(ssid, password)) {
            Serial.printf("Connected! IP: %s\n", wifiMgr.getIP().c_str());
        } else {
            Serial.println("Saved credentials failed, starting provisioning AP");
            runProvisioning();
        }
    } else {
        Serial.println("No saved credentials, starting provisioning AP");
        runProvisioning();
    }

    // WiFi connected — start mDNS and show welcome screen
    if (MDNS.begin(MDNS_HOSTNAME)) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("mDNS: http://%s.local\n", MDNS_HOSTNAME);
    }
    ui.showWelcomeScreen(wifiMgr.getIP());

#else
    Serial.println("EPAPER_ENABLE not defined — check driver.h / BOARD_SCREEN_COMBO.");
#endif
}

void loop() {
#ifdef EPAPER_ENABLE
    // Check for reset combo (KEY1 + KEY3 held 3s)
    ButtonPress btn = ui.pollButtons();
    if (btn == BTN_RESET_COMBO) {
        Serial.println("Reset combo detected — clearing WiFi credentials");
        wifiMgr.clearCredentials();
        ESP.restart();
    }

    // Check if web server received a new image
    if (webServer.hasNewImage()) {
        Serial.println("New image received, processing...");

        uint8_t* imgData = webServer.getImageBuffer();
        size_t imgSize = webServer.getImageSize();

        if (processImage(imgData, imgSize)) {
            Serial.println("Updating display...");
            epaper.update();
            Serial.println("Display updated!");
            webServer.setState(STATE_IDLE);
        } else {
            Serial.println("Image processing failed");
            webServer.setError("Image processing failed");
        }

        webServer.clearImage();
    }

    // Reconnect WiFi if dropped
    if (!wifiMgr.isConnected()) {
        Serial.println("WiFi disconnected, reconnecting...");
        String ssid, password;
        if (wifiMgr.loadCredentials(ssid, password)) {
            wifiMgr.connect(ssid, password);
        }
    }

    delay(50);
#endif
}
