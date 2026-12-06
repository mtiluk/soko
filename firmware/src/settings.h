// Wi-Fi and the panel password, stored in flash (NVS). Everything else the
// web panel edits lives in config.h.
#pragma once
#include <Arduino.h>

struct Settings {
    String ssid, password;
    String adminPassword;  // web panel + OTA; empty means no password

    // From before apps existed (v0.2). Read once, to build the first app
    // list and home location; not used after that.
    String mode = "radar";
    String callsign;
    double lat = 0, lon = 0;
    int radiusNm = 25;
    int brightness = 128;
};

void loadSettings(Settings &s);
void saveSettings(const Settings &s);
