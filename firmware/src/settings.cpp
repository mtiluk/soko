#include "settings.h"

#include <Preferences.h>

static const char *NS = "soko";

void loadSettings(Settings &s) {
    Preferences p;
    p.begin(NS, true);
    s.ssid = p.getString("ssid", "");
    s.password = p.getString("pass", "");
    s.mode = p.getString("mode", "radar");
    s.callsign = p.getString("callsign", "");
    s.lat = p.getDouble("lat", 0);
    s.lon = p.getDouble("lon", 0);
    s.radiusNm = p.getInt("radius", 25);
    s.brightness = p.getInt("bright", 128);
    s.adminPassword = p.getString("admin", "");
    p.end();
}

void saveSettings(const Settings &s) {
    Preferences p;
    p.begin(NS, false);
    p.putString("ssid", s.ssid);
    p.putString("pass", s.password);
    p.putString("mode", s.mode);
    p.putString("callsign", s.callsign);
    p.putDouble("lat", s.lat);
    p.putDouble("lon", s.lon);
    p.putInt("radius", s.radiusNm);
    p.putInt("bright", s.brightness);
    p.putString("admin", s.adminPassword);
    p.end();
}
