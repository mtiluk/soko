// Everything the web panel edits except Wi-Fi and the panel password: the
// home location, time zone, brightness and the app playlist. Stored as JSON
// in its own flash partition ("cfg"), so uploading logos never wipes it.
//
// {
//   "system": {"lat": 52.37, "lon": 4.90, "tz": "CET-1CEST,M3.5.0,M10.5.0/3",
//              "tzName": "Europe/Amsterdam", "brightness": 128, "units": "metric",
//              "night": {"enabled": false, "from": "23:00", "to": "07:00", "brightness": 8}},
//   "apps": [{"id": "a1", "type": "clock", "name": "Clock", "enabled": true,
//             "duration": 10, "days": 127, "from": "", "to": "", "options": {...}}, ...]
// }
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#include "settings.h"

namespace config {

struct System {
    double lat = 0, lon = 0;
    bool hasHome() const { return lat != 0 || lon != 0; }
    String tz = "GMT0";
    int brightness = 128;
    bool night = false;
    int nightFrom = 23 * 60, nightTo = 7 * 60, nightBrightness = 8;  // 0 = off at night
    bool metric = true;
};

// Load (or create from the old pre-apps settings) and apply.
void begin(const Settings &legacy);

System system();

// The stored config, secrets included. Never send this to a browser.
String raw();

// The whole config as JSON, with secrets (API tokens) replaced by "********".
String redacted();

// Validate, store and apply a whole new config. A secret left as "********"
// keeps its stored value. Returns "" on success, else an error message.
String save(const String &json);

// Set one option of one app (e.g. a Spotify token after sign-in) and store.
String setAppOption(const String &appId, const String &key, const String &value);

// Set the home location (from USB setup).
String setHome(double lat, double lon);

}  // namespace config
