// Web panel and HTTP API, at http://soko.local (or http://192.168.4.1 on the
// setup hotspot). The page itself is web/index.html, built into the firmware.
//
//   GET  /api/status            what's on screen, network, memory
//   GET  /api/frame             the panel's pixels (128x64 RGB565, little-endian)
//   GET  /api/config            apps + system settings (secrets masked)
//   POST /api/config            replace them (JSON body), applied at once
//   GET  /api/wifi, POST /api/wifi   Wi-Fi and panel password (restarts)
//   POST /api/notify            {"text", "title", "icon", "colour", "duration"}
//   POST /api/show?id=..., POST /api/next
//   GET  /api/files, POST /api/files (upload), POST /api/files/delete?name=
//   POST /api/logos             replace logos.bin
//   POST /api/fetch             fetch a URL for the layout builder
//   POST /api/spotify           finish Spotify sign-in
//   POST /update                firmware .bin
//   POST /api/restart
//
// With a panel password set, everything needs HTTP basic auth, user "admin".
#pragma once
#include "settings.h"

namespace web {

void begin(const Settings &s, bool setupMode);
void loop();

}  // namespace web
