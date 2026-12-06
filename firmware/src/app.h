// An app is one kind of screen in the playlist: flights, clock, weather...
//
// Two tasks touch every app:
//   - the worker task (core 0) calls update() to fetch data over the network;
//   - the display loop (core 1) calls draw() about 40 times a second.
// Apps that share data between the two guard it with their own mutex, and
// draw() must never block on the network.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#include <atomic>
#include <memory>
#include <vector>

class App {
public:
    virtual ~App() = default;

    // Common settings, filled in by apps::build().
    String id, type, name;
    bool enabled = true;
    uint32_t durationMs = 10000;
    uint8_t days = 0x7F;           // bit 0 = Sunday ... bit 6 = Saturday
    int fromMin = -1, toMin = -1;  // daily window in minutes; -1 = all day

    // Set while this app is on screen, so update() can poll faster.
    std::atomic<bool> visible{false};
    // Set by the playlist when the app comes on screen: the worker then runs
    // update() straight away instead of waiting for its next turn.
    std::atomic<bool> refreshNow{false};

    // Read the app's own options from config.
    virtual void configure(JsonObjectConst options) {}

    // Worker task. Fetch whatever the app needs; return how long until the
    // next call (ms).
    virtual uint32_t update() { return 3600000; }

    // Display loop. Whether the app has anything worth showing right now;
    // the playlist skips apps that aren't ready.
    virtual bool ready() { return true; }
    // Called when the app comes on screen.
    virtual void enter(uint32_t now) { enteredAt = now; }
    // Draw one frame into gfx::canvas.
    virtual void draw(uint32_t now) = 0;

    // Ask to be shown now, out of turn (a plane overhead, a new song).
    virtual bool wantsInterrupt() { return false; }
    virtual void interruptShown() {}

    // One line for the web panel's status box.
    virtual String describe() { return name; }

protected:
    uint32_t enteredAt = 0;
};

struct AppList {
    std::vector<std::unique_ptr<App>> apps;
};

namespace apps {

// Builds a fresh list from config and makes it current. The old list lives on
// until both tasks have let go of it.
void build(JsonArrayConst config);
std::shared_ptr<AppList> current();

// Types the web panel can add, and a factory for them.
std::unique_ptr<App> create(const String &type);

}  // namespace apps
