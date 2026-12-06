// Airline logos from /logos.bin on LittleFS (built by tools/convert_assets.py).
#pragma once
#include <Arduino.h>

namespace logos {

bool begin();  // mount LittleFS and read the index

// Loads the logo for an ICAO airline code. On success w/h are set and
// pixels holds w*h RGB565 values (0 = off/transparent).
bool load(const String &code, uint8_t &w, uint8_t &h, uint16_t *pixels, size_t maxPixels);

size_t count();

}  // namespace logos
