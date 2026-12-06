// Wi-Fi, the setup hotspot, and HTTP(S) requests for the apps.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#include <utility>
#include <vector>

#include "settings.h"

namespace net {

// Join the configured network, waiting up to timeoutMs. Keeps
// auto-reconnect on afterwards, and starts network time (NTP).
bool connect(const Settings &s, uint32_t timeoutMs);

// Open setup hotspot "soko-setup" (no STA). Returns its IP.
String startSetupAP();
bool setupAPActive();
void loop();  // captive-portal DNS while the setup hotspot is up

bool online();

// When the last request got any answer from a server, and when the last
// request was attempted (millis). The worker restarts the board if requests
// keep failing for a long time.
uint32_t lastSuccess();
uint32_t lastAttempt();

struct Request {
    String url;
    String method = "GET";
    String body, contentType;
    std::vector<std::pair<String, String>> headers;
    String user, pass;  // HTTP basic auth, if user is set
    uint32_t timeoutMs = 10000;
    // HTTP/1.1 instead of 1.0, for servers that refuse 1.0 (adsb.lol answers
    // 426). Only requestJson handles the chunked bodies this can bring.
    bool http11 = false;
};

// JSON body parsed through filter (pass nullptr to keep everything). True
// only for HTTP 200 with valid JSON; code is the HTTP status, or <= 0 for a
// connection error.
bool requestJson(const Request &r, const JsonDocument *filter, JsonDocument &doc, int &code);
// Raw body into buf (up to max bytes). True for HTTP 200 that fitted.
bool requestBytes(const Request &r, uint8_t *buf, size_t max, size_t &len, int &code);
// Body as text, cut at max bytes. True for any HTTP response.
bool requestText(const Request &r, String &out, size_t max, int &code);

// Shorthand used by the flight API.
bool getJson(const String &url, const JsonDocument &filter, JsonDocument &doc, int &code);

}  // namespace net
