#include <mutex>

#include "app.h"
#include "apps/all.h"

namespace apps {

static std::mutex lock;
static std::shared_ptr<AppList> live = std::make_shared<AppList>();

std::unique_ptr<App> create(const String &type) {
    if (type == "flights") return makeFlightsApp();
    if (type == "clock") return makeClockApp();
    if (type == "text") return makeTextApp();
    if (type == "weather") return makeWeatherApp();
    if (type == "spotify") return makeSpotifyApp();
    if (type == "image") return makeImageApp();
    if (type == "custom") return makeCustomApp();
    return nullptr;
}

// "07:30" -> 450, anything else -> -1.
static int minutes(const char *s) {
    int h, m;
    if (!s || sscanf(s, "%d:%d", &h, &m) != 2 || h < 0 || h > 24 || m < 0 || m > 59) return -1;
    return (h * 60 + m) % (24 * 60);
}

void build(JsonArrayConst config) {
    auto list = std::make_shared<AppList>();
    for (JsonObjectConst c : config) {
        String type = c["type"] | "";
        std::unique_ptr<App> app = create(type);
        if (!app) {
            Serial.printf("apps: unknown type '%s', skipped\n", type.c_str());
            continue;
        }
        app->type = type;
        app->id = c["id"] | "";
        app->name = c["name"] | type.c_str();
        app->enabled = c["enabled"] | true;
        app->durationMs = (uint32_t)constrain(c["duration"] | 10, 2, 3600) * 1000;
        app->days = (c["days"] | 0x7F) & 0x7F;
        app->fromMin = minutes(c["from"]);
        app->toMin = minutes(c["to"]);
        app->configure(c["options"].as<JsonObjectConst>());
        list->apps.push_back(std::move(app));
    }
    Serial.printf("apps: %u loaded\n", (unsigned)list->apps.size());
    std::lock_guard<std::mutex> g(lock);
    live = list;
}

std::shared_ptr<AppList> current() {
    std::lock_guard<std::mutex> g(lock);
    return live;
}

}  // namespace apps
