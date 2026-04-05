#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <vector>

struct NetworkInfo {
    String ssid;
    int32_t rssi;
    uint8_t encryptionType;
};

class WiFiManager {
public:
    WiFiManager();

    // Scan for available networks, returns sorted by signal strength, deduped
    std::vector<NetworkInfo> scanNetworks();

    // Connect to a network with timeout (ms). Returns true on success.
    bool connect(const String& ssid, const String& password, uint32_t timeoutMs = 15000);

    // Start AP mode with captive portal for WiFi provisioning.
    // Blocks until credentials are received and connection succeeds.
    // AP name will be "EPaper-XXXX" where XXXX is from the MAC.
    void startProvisioningAP();

    // Must be called in loop() during provisioning to handle DNS
    void handleDNS();

    // Stop the provisioning AP and server
    void stopProvisioningAP();

    // Check if provisioning is complete (connected to a network)
    bool isProvisioned();

    // Called by web server's /connect handler when connection succeeds
    void notifyProvisioned();

    // Get the AP name
    String getAPName();

    // NVS credential storage
    bool hasCredentials();
    bool loadCredentials(String& ssid, String& password);
    void saveCredentials(const String& ssid, const String& password);
    void clearCredentials();

    // Get current IP address as string
    String getIP();

    // Check if currently connected
    bool isConnected();

private:
    Preferences _prefs;
    DNSServer* _dnsServer;
    bool _provisioned;

    static const char* NVS_NAMESPACE;
    static const char* NVS_KEY_SSID;
    static const char* NVS_KEY_PASS;
    static const char* AP_PREFIX;
};
