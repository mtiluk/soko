// Notifications pushed over HTTP (POST /api/notify): shown over everything
// else for a few seconds, one after another.
#pragma once
#include <Arduino.h>

namespace notify {

struct Note {
    String title, text, icon;  // icon: a name from web/icons.json, or empty
    uint32_t colour = 0xE0E0E0;
    uint32_t durationMs = 10000;
};

// Queue a notification. Returns "" or an error.
String push(const Note &n);
// Is one on screen (or waiting)? Advances the queue as notes expire.
bool active(uint32_t now);
void draw(uint32_t now);
String describe();
int queued();
void dismiss();  // drop the one on screen

}  // namespace notify
