// System screens that cover the playlist: the boot animation, setup and
// update messages. Safe to call from any task.
#pragma once
#include <Arduino.h>

enum class Overlay { None, Loading, Message };

struct OverlayState {
    Overlay kind = Overlay::None;
    String title, line1, line2;
    uint32_t until = 0;  // millis(); 0 = until replaced
};

void showLoading();
// Shown until replaced, or for `ms` if given.
void showMessage(const String &title, const String &line1 = "", const String &line2 = "", uint32_t ms = 0);
void clearOverlay();
OverlayState overlay();  // the active one (expired messages read as None)
