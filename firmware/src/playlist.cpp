#include "playlist.h"

#include "app.h"
#include "gfx.h"
#include "textutil.h"

namespace playlist {

// Everything here runs on the display loop (core 1), as does the web server,
// so no locking is needed.
static std::shared_ptr<AppList> list;
static int index = -1;
static App *cur = nullptr;
static uint32_t curStart = 0;
static bool interrupting = false;
static String jumpTo;
static bool skip = false;
static bool forced = false;  // jumped to from the web panel: ignore its schedule

static bool scheduled(App *a) {
    int wd = timeutil::weekday();
    if (wd < 0) return true;  // no clock yet: ignore schedules
    if (!(a->days & (1 << wd))) return false;
    return timeutil::inWindow(timeutil::minuteOfDay(), a->fromMin, a->toMin);
}

static bool eligible(App *a) { return a->enabled && scheduled(a) && a->ready(); }

static void switchTo(App *a, uint32_t now) {
    curStart = now;
    if (a == cur) return;
    if (cur) cur->visible = false;
    cur = a;
    if (a) {
        a->visible = true;
        a->refreshNow = true;
        a->enter(now);
    }
}

static void advance(uint32_t now) {
    int n = list->apps.size();
    for (int step = 1; step <= n; step++) {
        int i = (index + step + n) % n;
        App *a = list->apps[i].get();
        if (eligible(a)) {
            index = i;
            switchTo(a, now);
            return;
        }
    }
    switchTo(nullptr, now);
}

static void idle(uint32_t now) {
    if (timeutil::valid()) {
        gfx::textCenter(64, 28, timeutil::format("%H:%M"), 0x808080, 3);
        gfx::textCenter(64, 52, "No apps to show", 0x303030);
    } else {
        gfx::textCenter(64, 28, "No apps to show", 0x606060);
        gfx::textCenter(64, 40, "Add some at soko.local", 0x303030);
    }
}

void frame(uint32_t now) {
    std::shared_ptr<AppList> latest = apps::current();
    if (latest != list) {
        if (cur) cur->visible = false;
        list = latest;
        cur = nullptr;
        index = -1;
        interrupting = false;
    }
    if (list->apps.empty()) {
        idle(now);
        return;
    }

    if (jumpTo.length()) {
        for (size_t i = 0; i < list->apps.size(); i++) {
            if (list->apps[i]->id == jumpTo) {
                index = i;
                interrupting = false;
                forced = true;
                switchTo(list->apps[i].get(), now);
                break;
            }
        }
        jumpTo = "";
    }

    // An app with news cuts in (one at a time), then the playlist carries on
    // from where it was.
    if (!interrupting) {
        for (auto &app : list->apps) {
            App *a = app.get();
            if (a != cur && a->enabled && scheduled(a) && a->wantsInterrupt()) {
                a->interruptShown();
                interrupting = true;
                forced = false;
                switchTo(a, now);
                break;
            }
        }
    }

    bool usable = cur && (forced ? cur->ready() : eligible(cur));
    bool expired = !usable || skip || now - curStart >= cur->durationMs;
    skip = false;
    if (expired) {
        interrupting = false;
        forced = false;
        advance(now);
    }
    if (cur) cur->draw(now);
    else idle(now);
}

bool showNow(const String &id) {
    if (!list) return false;
    for (auto &app : list->apps) {
        if (app->id == id) {
            jumpTo = id;
            return true;
        }
    }
    return false;
}

void next() { skip = true; }

String currentId() { return cur ? cur->id : String(); }

String describe() {
    if (!cur) return "Nothing scheduled";
    String d = cur->describe();
    return d.length() ? d : cur->name;
}

}  // namespace playlist
