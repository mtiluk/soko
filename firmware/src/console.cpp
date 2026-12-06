#include "console.h"

#include <ArduinoJson.h>

#include "config.h"
#include "state.h"

namespace console {

static String line;

static void reply(bool ok, const String &msg) { Serial.printf("%s %s\n", ok ? "OK" : "ERR", msg.c_str()); }

static void handleSet(const Settings &current, const String &json) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) return reply(false, "bad JSON");

    // Home location applies straight away.
    if (!doc["lat"].isNull() || !doc["lon"].isNull()) {
        config::System s = config::system();
        double lat = doc["lat"].isNull() ? s.lat : doc["lat"].as<double>();
        double lon = doc["lon"].isNull() ? s.lon : doc["lon"].as<double>();
        String err = config::setHome(lat, lon);
        if (err.length()) return reply(false, err);
    }

    // Wi-Fi and the panel password need a restart.
    bool wifi = doc["ssid"].is<const char *>() || doc["password"].is<const char *>() || doc["admin"].is<const char *>();
    if (!wifi) return reply(true, "saved");
    Settings next = current;
    if (doc["ssid"].is<const char *>()) next.ssid = doc["ssid"].as<String>();
    if (doc["password"].is<const char *>()) next.password = doc["password"].as<String>();
    if (doc["admin"].is<const char *>()) next.adminPassword = doc["admin"].as<String>();
    next.ssid.trim();
    if (!next.ssid.length()) return reply(false, "Wi-Fi network is required");
    saveSettings(next);
    reply(true, "saved, restarting");  // never echo the passwords
    showMessage("Settings saved", "Restarting...");
    Serial.flush();
    delay(500);
    ESP.restart();
}

void loop(const Settings &current) {
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\r') continue;
        if (c != '\n') {
            if (line.length() < 1024) line += c;
            continue;
        }
        String cmd = line;
        line = "";
        cmd.trim();
        if (cmd.startsWith("SET ")) {
            handleSet(current, cmd.substring(4));
        } else if (cmd == "STATUS") {
            config::System s = config::system();
            Serial.printf("OK ssid=%s lat=%.4f lon=%.4f\n", current.ssid.c_str(), s.lat, s.lon);
        } else if (cmd.length()) {
            reply(false, "unknown command (SET {json} or STATUS)");
        }
    }
}

}  // namespace console
