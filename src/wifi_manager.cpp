#include "wifi_manager.h"
#include <algorithm>

const char* WiFiManager::NVS_NAMESPACE = "wifi";
const char* WiFiManager::NVS_KEY_SSID = "ssid";
const char* WiFiManager::NVS_KEY_PASS = "pass";
const char* WiFiManager::AP_PREFIX = "EPaper";

WiFiManager::WiFiManager()
    : _dnsServer(nullptr), _provisioned(false) {}

std::vector<NetworkInfo> WiFiManager::scanNetworks() {
    std::vector<NetworkInfo> results;

    // WIFI_AP_STA keeps AP alive while scanning
    WiFi.mode(WIFI_AP_STA);
    delay(100);

    int n = WiFi.scanNetworks();
    if (n <= 0) return results;

    for (int i = 0; i < n; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;

        bool found = false;
        for (auto& net : results) {
            if (net.ssid == ssid) {
                if (WiFi.RSSI(i) > net.rssi) net.rssi = WiFi.RSSI(i);
                found = true;
                break;
            }
        }
        if (!found) {
            NetworkInfo info;
            info.ssid = ssid;
            info.rssi = WiFi.RSSI(i);
            info.encryptionType = WiFi.encryptionType(i);
            results.push_back(info);
        }
    }

    WiFi.scanDelete();

    std::sort(results.begin(), results.end(),
        [](const NetworkInfo& a, const NetworkInfo& b) { return a.rssi > b.rssi; });

    return results;
}

bool WiFiManager::connect(const String& ssid, const String& password, uint32_t timeoutMs) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(true);
    delay(100);
    WiFi.begin(ssid.c_str(), password.c_str());

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > timeoutMs) {
            WiFi.disconnect();
            return false;
        }
        delay(250);
    }
    return true;
}

String WiFiManager::getAPName() {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char name[20];
    snprintf(name, sizeof(name), "%s-%02X%02X", AP_PREFIX, mac[4], mac[5]);
    return String(name);
}

void WiFiManager::startProvisioningAP() {
    _provisioned = false;

    String apName = getAPName();
    Serial.printf("Starting AP: %s\n", apName.c_str());

    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(apName.c_str()); // No password — open network for easy access
    delay(100);

    IPAddress apIP = WiFi.softAPIP();
    Serial.printf("AP IP: %s\n", apIP.toString().c_str());

    // DNS: redirect everything to our IP so the captive portal triggers
    _dnsServer = new DNSServer();
    _dnsServer->start(53, "*", apIP);
}

void WiFiManager::handleDNS() {
    if (_dnsServer) _dnsServer->processNextRequest();
}

void WiFiManager::stopProvisioningAP() {
    if (_dnsServer) {
        _dnsServer->stop();
        delete _dnsServer;
        _dnsServer = nullptr;
    }
    WiFi.softAPdisconnect(true);
    // Stay in STA mode (connect() already set this)
    Serial.println("Provisioning AP stopped");
}

bool WiFiManager::isProvisioned() { return _provisioned; }
void WiFiManager::notifyProvisioned() { _provisioned = true; }

bool WiFiManager::hasCredentials() {
    _prefs.begin(NVS_NAMESPACE, true);
    bool has = _prefs.isKey(NVS_KEY_SSID);
    _prefs.end();
    return has;
}

bool WiFiManager::loadCredentials(String& ssid, String& password) {
    _prefs.begin(NVS_NAMESPACE, true);
    ssid = _prefs.getString(NVS_KEY_SSID, "");
    password = _prefs.getString(NVS_KEY_PASS, "");
    _prefs.end();
    return !ssid.isEmpty();
}

void WiFiManager::saveCredentials(const String& ssid, const String& password) {
    _prefs.begin(NVS_NAMESPACE, false);
    _prefs.putString(NVS_KEY_SSID, ssid);
    _prefs.putString(NVS_KEY_PASS, password);
    _prefs.end();
}

void WiFiManager::clearCredentials() {
    _prefs.begin(NVS_NAMESPACE, false);
    _prefs.clear();
    _prefs.end();
}

String WiFiManager::getIP() { return WiFi.localIP().toString(); }
bool WiFiManager::isConnected() { return WiFi.status() == WL_CONNECTED; }
