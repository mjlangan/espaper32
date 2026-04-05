#include "web_server.h"
#include "web_ui.h"
#include <WiFi.h>

// Max upload size: 4MB
#define MAX_UPLOAD_SIZE (4 * 1024 * 1024)

// Singleton pointer for upload callbacks (lambdas can't capture instance state)
static WebServerManager* _instance = nullptr;
static WiFiManager* _wifiMgr = nullptr;

WebServerManager::WebServerManager()
    : _server(80), _state(STATE_IDLE), _uploadBuf(nullptr),
      _uploadSize(0), _uploadCapacity(0), _imageReady(false) {
    _instance = this;
}

AppState WebServerManager::getState() { return _state; }
void WebServerManager::setState(AppState state) { _state = state; }
void WebServerManager::setError(const String& msg) { _errorMsg = msg; _state = STATE_ERROR; }
String WebServerManager::getError() { return _errorMsg; }
bool WebServerManager::hasNewImage() { return _imageReady; }
uint8_t* WebServerManager::getImageBuffer() { return _uploadBuf; }
size_t WebServerManager::getImageSize() { return _uploadSize; }

void WebServerManager::clearImage() {
    if (_uploadBuf) { free(_uploadBuf); _uploadBuf = nullptr; }
    _uploadSize = 0;
    _uploadCapacity = 0;
    _imageReady = false;
}

void WebServerManager::begin(WiFiManager* wifiMgr) {
    _wifiMgr = wifiMgr;
    setupRoutes(wifiMgr);
    _server.begin();
    Serial.println("HTTP server started on port 80");
}

void WebServerManager::setupRoutes(WiFiManager* wifiMgr) {
    // --- Normal UI ---
    _server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        // Serve provisioning page if not connected to a network yet
        if (WiFi.status() != WL_CONNECTED) {
            request->send_P(200, "text/html", PROVISION_HTML);
        } else {
            request->send_P(200, "text/html", WEB_UI_HTML);
        }
    });

    // Status endpoint
    _server.on("/status", HTTP_GET, [](AsyncWebServerRequest* request) {
        String json = "{";
        json += "\"state\":\"";
        switch (_instance->_state) {
            case STATE_IDLE:       json += "idle"; break;
            case STATE_UPLOADING:  json += "uploading"; break;
            case STATE_PROCESSING: json += "processing"; break;
            case STATE_ERROR:      json += "error"; break;
        }
        json += "\"";
        if (_instance->_state == STATE_ERROR)
            json += ",\"error\":\"" + _instance->_errorMsg + "\"";
        json += ",\"ssid\":\"" + WiFi.SSID() + "\"";
        json += ",\"ip\":\"" + WiFi.localIP().toString() + "\"";
        json += ",\"rssi\":" + String(WiFi.RSSI());
        json += ",\"freeHeap\":" + String(ESP.getFreeHeap());
        json += ",\"freePsram\":" + String(ESP.getFreePsram());
        json += "}";
        request->send(200, "application/json", json);
    });

    // --- Provisioning routes ---
    _server.on("/provision", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send_P(200, "text/html", PROVISION_HTML);
    });

    _server.on("/scan", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!_wifiMgr) { request->send(500); return; }
        auto networks = _wifiMgr->scanNetworks();
        String json = "[";
        for (size_t i = 0; i < networks.size(); i++) {
            if (i > 0) json += ",";
            String ssid = networks[i].ssid;
            ssid.replace("\\", "\\\\");
            ssid.replace("\"", "\\\"");
            json += "{\"ssid\":\"" + ssid + "\"";
            json += ",\"rssi\":" + String(networks[i].rssi);
            json += ",\"open\":" + String(networks[i].encryptionType == WIFI_AUTH_OPEN ? "true" : "false");
            json += "}";
        }
        json += "]";
        request->send(200, "application/json", json);
    });

    _server.on("/connect", HTTP_POST,
        [](AsyncWebServerRequest* request) {},
        NULL,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (!_wifiMgr) { request->send(500); return; }

            String body = String((char*)data, len);
            String ssid, password;

            int ssidStart = body.indexOf("\"ssid\":\"");
            if (ssidStart >= 0) {
                ssidStart += 8;
                int ssidEnd = body.indexOf("\"", ssidStart);
                if (ssidEnd > ssidStart) ssid = body.substring(ssidStart, ssidEnd);
            }
            int passStart = body.indexOf("\"password\":\"");
            if (passStart >= 0) {
                passStart += 12;
                int passEnd = body.indexOf("\"", passStart);
                if (passEnd > passStart) password = body.substring(passStart, passEnd);
            }

            if (ssid.isEmpty()) {
                request->send(400, "application/json", "{\"success\":false,\"error\":\"No SSID\"}");
                return;
            }

            Serial.printf("Provisioning: connecting to %s\n", ssid.c_str());
            if (_wifiMgr->connect(ssid, password)) {
                _wifiMgr->saveCredentials(ssid, password);
                _wifiMgr->notifyProvisioned();
                String ip = _wifiMgr->getIP();
                Serial.printf("Provisioning: connected, IP=%s\n", ip.c_str());
                request->send(200, "application/json",
                    "{\"success\":true,\"ip\":\"" + ip + "\"}");
            } else {
                request->send(200, "application/json",
                    "{\"success\":false,\"error\":\"Connection failed. Check password.\"}");
            }
        }
    );

    // --- Image upload ---
    _server.on("/upload", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            if (_instance->_imageReady) {
                request->send(200, "application/json",
                    "{\"status\":\"ok\",\"size\":" + String(_instance->_uploadSize) + "}");
            } else {
                request->send(400, "application/json", "{\"status\":\"error\"}");
            }
        },
        [](AsyncWebServerRequest* request, String filename,
           size_t index, uint8_t* data, size_t len, bool final) {
            if (!_instance) return;
            if (index == 0) {
                _instance->clearImage();
                _instance->_uploadCapacity = MAX_UPLOAD_SIZE;
                _instance->_uploadBuf = (uint8_t*)ps_malloc(MAX_UPLOAD_SIZE);
                if (!_instance->_uploadBuf) {
                    Serial.println("Failed to allocate upload buffer");
                    return;
                }
                _instance->_uploadSize = 0;
                _instance->_state = STATE_UPLOADING;
                Serial.printf("Upload start: %s\n", filename.c_str());
            }
            if (!_instance->_uploadBuf) return;
            if (_instance->_uploadSize + len <= _instance->_uploadCapacity) {
                memcpy(_instance->_uploadBuf + _instance->_uploadSize, data, len);
                _instance->_uploadSize += len;
            } else {
                Serial.println("Upload exceeds max size");
            }
            if (final) {
                Serial.printf("Upload complete: %u bytes\n", _instance->_uploadSize);
                if (_instance->_uploadSize > 0) {
                    _instance->_imageReady = true;
                    _instance->_state = STATE_PROCESSING;
                } else {
                    _instance->clearImage();
                    _instance->_state = STATE_ERROR;
                    _instance->_errorMsg = "Empty upload";
                }
            }
        }
    );

    // Captive portal redirect for unknown paths (helps mobile devices auto-open browser)
    _server.onNotFound([](AsyncWebServerRequest* request) {
        if (WiFi.status() != WL_CONNECTED) {
            request->redirect("http://192.168.4.1/");
        } else {
            request->send(404, "text/plain", "Not found");
        }
    });
}
