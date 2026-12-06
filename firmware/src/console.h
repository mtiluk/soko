// Setup over USB, for when the soko-setup hotspot isn't reachable.
// tools/usb_setup.py sends one line:  SET {"ssid": "...", "password": "...", ...}
// Any field left out keeps its current value. The board saves and restarts.
#pragma once
#include "settings.h"

namespace console {

void loop(const Settings &current);

}  // namespace console
