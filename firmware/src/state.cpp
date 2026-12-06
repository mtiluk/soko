#include "state.h"

#include <mutex>

static std::mutex lock;
static OverlayState current;

void showLoading() {
    std::lock_guard<std::mutex> g(lock);
    current = OverlayState();
    current.kind = Overlay::Loading;
}

void showMessage(const String &title, const String &line1, const String &line2, uint32_t ms) {
    std::lock_guard<std::mutex> g(lock);
    current.kind = Overlay::Message;
    current.title = title;
    current.line1 = line1;
    current.line2 = line2;
    current.until = ms ? millis() + ms : 0;
    if (ms && !current.until) current.until = 1;
}

void clearOverlay() {
    std::lock_guard<std::mutex> g(lock);
    current = OverlayState();
}

OverlayState overlay() {
    std::lock_guard<std::mutex> g(lock);
    if (current.kind == Overlay::Message && current.until && (int32_t)(millis() - current.until) >= 0) {
        current = OverlayState();
    }
    return current;
}
