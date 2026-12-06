// Decides which app is on screen: steps through the enabled apps in order,
// each for its duration, skipping ones outside their schedule or with
// nothing to show, and lets apps cut in when something happens.
#pragma once
#include <Arduino.h>

namespace playlist {

// Draw the current app into gfx::canvas (display loop only).
void frame(uint32_t now);

// Jump to an app by id now (from the web panel). False if there's no such app.
bool showNow(const String &id);
void next();

String currentId();
String describe();

}  // namespace playlist
