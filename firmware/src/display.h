// The HUB75 panel: draws a frame (system overlay, notification or the
// playlist's app) and sends only the pixels that changed.
#pragma once
#include <Arduino.h>

namespace display {

bool begin(int brightness);

// Draw and show one frame. Call from the main loop; it paces itself.
void frame();
// Draw the current overlay immediately (for code that's about to block).
void renderNow();

int brightness();  // what the panel is set to right now (night mode included)

// The frame on the panel: W x H RGB565, for the web panel's live mirror.
const uint16_t *pixels();

}  // namespace display
