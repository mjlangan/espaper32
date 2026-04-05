#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include "wifi_manager.h"

// Application states visible to the web UI
enum AppState {
    STATE_IDLE,
    STATE_UPLOADING,
    STATE_PROCESSING,
    STATE_ERROR
};

class WebServerManager {
public:
    WebServerManager();

    // Start the HTTP server. Call this once, before any WiFi logic.
    // Pass a pointer to WiFiManager so provisioning routes can use it.
    void begin(WiFiManager* wifiMgr);

    // Current state (for status endpoint and main loop)
    AppState getState();
    void setState(AppState state);
    void setError(const String& msg);
    String getError();

    // Check if a new image is ready to process
    bool hasNewImage();

    // Get the uploaded image buffer and size.
    uint8_t* getImageBuffer();
    size_t getImageSize();

    // Clear the image buffer after processing
    void clearImage();

private:
    AsyncWebServer _server;
    AppState _state;
    String _errorMsg;

    // Upload buffer in PSRAM
    uint8_t* _uploadBuf;
    size_t _uploadSize;
    size_t _uploadCapacity;
    bool _imageReady;

    void setupRoutes(WiFiManager* wifiMgr);
};
