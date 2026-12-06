// Over-the-air uploads from PlatformIO (pio run -e ota -t upload), and the
// soko.local name on the network.
#pragma once
#include "settings.h"

namespace ota {

void begin(const Settings &s);
void loop();

}  // namespace ota
