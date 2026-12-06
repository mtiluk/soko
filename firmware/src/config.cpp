#include "config.h"

#include <Preferences.h>

#include <mutex>

#include "app.h"

namespace config {

static const char *PARTITION = "cfg";
static const char *NS = "soko";
static const char *KEY = "config";
static const char *MASK = "********";
static const size_t MAX_BYTES = 48 * 1024;
static const size_t MAX_APPS = 24;

// Option keys holding credentials: never sent back to the browser.
static const char *SECRET_KEYS[] = {"clientSecret", "refreshToken", "headerValue"};

static std::mutex lock;
static String stored;  // JSON
static System sys;

static bool isSecret(const char *key) {
    for (const char *s : SECRET_KEYS) {
        if (!strcmp(key, s)) return true;
    }
    return false;
}

static int minutes(const char *s, int fallback) {
    int h, m;
    if (!s || sscanf(s, "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return fallback;
    return h * 60 + m;
}

static void defaults(JsonDocument &doc, const Settings &legacy) {
    JsonObject s = doc["system"].to<JsonObject>();
    s["lat"] = legacy.lat;
    s["lon"] = legacy.lon;
    s["tz"] = "GMT0";
    s["tzName"] = "UTC";
    s["brightness"] = legacy.brightness;
    s["units"] = "metric";
    JsonObject night = s["night"].to<JsonObject>();
    night["enabled"] = false;
    night["from"] = "23:00";
    night["to"] = "07:00";
    night["brightness"] = 8;

    JsonArray apps = doc["apps"].to<JsonArray>();
    JsonObject f = apps.add<JsonObject>();
    f["id"] = "flights";
    f["type"] = "flights";
    f["name"] = "Flights";
    f["duration"] = 30;
    JsonObject fo = f["options"].to<JsonObject>();
    fo["mode"] = legacy.mode.length() ? legacy.mode : String("radar");
    fo["callsign"] = legacy.callsign;
    fo["radius"] = legacy.radiusNm;
    fo["rotate"] = 10;
    fo["interrupt"] = false;
    fo["interruptNm"] = 3;
    fo["skipEmpty"] = false;

    JsonObject c = apps.add<JsonObject>();
    c["id"] = "clock";
    c["type"] = "clock";
    c["name"] = "Clock";
    c["duration"] = 10;
    JsonObject co = c["options"].to<JsonObject>();
    co["format24"] = true;
    co["seconds"] = false;
    co["date"] = true;
    co["colour"] = "#E0E0E0";

    JsonObject w = apps.add<JsonObject>();
    w["id"] = "weather";
    w["type"] = "weather";
    w["name"] = "Weather";
    w["duration"] = 10;
    w["options"].to<JsonObject>();
}

static String validate(JsonDocument &doc) {
    if (!doc.is<JsonObject>()) return "Config must be a JSON object";
    JsonObject s = doc["system"];
    if (s.isNull()) return "Missing system settings";
    double lat = s["lat"] | 0.0, lon = s["lon"] | 0.0;
    if (lat < -90 || lat > 90) return "Latitude must be between -90 and 90";
    if (lon < -180 || lon > 180) return "Longitude must be between -180 and 180";
    int b = s["brightness"] | 128;
    if (b < 1 || b > 255) return "Brightness must be 1-255";
    String tz = s["tz"] | "";
    if (!tz.length() || tz.length() > 60) return "Time zone missing";

    JsonArray apps = doc["apps"];
    if (apps.isNull()) return "Missing app list";
    if (apps.size() > MAX_APPS) return String("At most ") + MAX_APPS + " apps";
    int n = 0;
    for (JsonObject a : apps) {
        String type = a["type"] | "";
        if (!apps::create(type)) return "Unknown app type '" + type + "'";
        String id = a["id"] | "";
        if (!id.length()) a["id"] = id = String("a") + String(esp_random() % 1000000);
        // Ids must be unique: they're how secrets and "show now" find an app.
        int seen = 0;
        for (JsonObject b2 : apps) {
            if (id == (b2["id"] | "")) seen++;
        }
        if (seen > 1) return "Two apps share the id '" + id + "'";
        if (a["options"].isNull()) a["options"].to<JsonObject>();
        String err;
        if (type == "flights") {
            String mode = a["options"]["mode"] | "radar";
            if (mode == "flight" && !String(a["options"]["callsign"] | "").length())
                err = "needs a callsign to follow";
            int r = a["options"]["radius"] | 25;
            if (r < 1 || r > 250) err = "radius must be 1-250nm";
        }
        if (err.length()) return String(a["name"] | type.c_str()) + ": " + err;
        n++;
    }
    return "";
}

// Copy secrets left as MASK from the stored config (matched by app id).
static void keepSecrets(JsonDocument &doc) {
    JsonDocument old;
    if (deserializeJson(old, stored)) return;
    for (JsonObject a : doc["apps"].as<JsonArray>()) {
        JsonObject opts = a["options"];
        for (JsonPair kv : opts) {
            if (!isSecret(kv.key().c_str()) || String(kv.value() | "") != MASK) continue;
            for (JsonObject o : old["apps"].as<JsonArray>()) {
                if (String(o["id"] | "") == String(a["id"] | "")) {
                    kv.value().set(o["options"][kv.key()]);
                }
            }
            if (String(kv.value() | "") == MASK) kv.value().set("");
        }
    }
}

static void apply(const JsonDocument &doc) {
    JsonObjectConst s = doc["system"];
    System next;
    next.lat = s["lat"] | 0.0;
    next.lon = s["lon"] | 0.0;
    next.tz = s["tz"] | "GMT0";
    next.brightness = s["brightness"] | 128;
    next.metric = String(s["units"] | "metric") != "imperial";
    next.night = s["night"]["enabled"] | false;
    next.nightFrom = minutes(s["night"]["from"], 23 * 60);
    next.nightTo = minutes(s["night"]["to"], 7 * 60);
    next.nightBrightness = constrain(s["night"]["brightness"] | 8, 0, 255);
    {
        std::lock_guard<std::mutex> g(lock);
        sys = next;
    }
    setenv("TZ", next.tz.c_str(), 1);
    tzset();
    apps::build(doc["apps"].as<JsonArrayConst>());
}

static bool store(const String &json) {
    Preferences p;
    if (!p.begin(NS, false, PARTITION)) {
        Serial.println("config: can't open the cfg partition");
        return false;
    }
    size_t n = p.putBytes(KEY, json.c_str(), json.length());
    p.end();
    return n == json.length();
}

void begin(const Settings &legacy) {
    String json;
    Preferences p;
    if (p.begin(NS, true, PARTITION)) {
        size_t n = p.getBytesLength(KEY);
        if (n && n <= MAX_BYTES) {
            std::unique_ptr<char[]> buf(new char[n + 1]);
            p.getBytes(KEY, buf.get(), n);
            buf[n] = 0;
            json = buf.get();
        }
        p.end();
    }
    JsonDocument doc;
    if (!json.length() || deserializeJson(doc, json) || validate(doc).length()) {
        if (json.length()) Serial.println("config: stored config unusable, using defaults");
        else Serial.println("config: first boot, creating default apps");
        doc.clear();
        defaults(doc, legacy);
        json = "";
        serializeJson(doc, json);
        store(json);
    }
    {
        std::lock_guard<std::mutex> g(lock);
        stored = json;
    }
    apply(doc);
}

System system() {
    std::lock_guard<std::mutex> g(lock);
    return sys;
}

String raw() {
    std::lock_guard<std::mutex> g(lock);
    return stored;
}

String redacted() {
    JsonDocument doc;
    deserializeJson(doc, raw());
    for (JsonObject a : doc["apps"].as<JsonArray>()) {
        for (JsonPair kv : a["options"].as<JsonObject>()) {
            if (isSecret(kv.key().c_str()) && String(kv.value() | "").length()) kv.value().set(MASK);
        }
    }
    String out;
    serializeJson(doc, out);
    return out;
}

String save(const String &json) {
    if (json.length() > MAX_BYTES) return "Config too large";
    JsonDocument doc;
    DeserializationError e = deserializeJson(doc, json);
    if (e) return String("Bad JSON: ") + e.c_str();
    {
        std::lock_guard<std::mutex> g(lock);
        keepSecrets(doc);
    }
    String err = validate(doc);
    if (err.length()) return err;
    String out;
    serializeJson(doc, out);
    if (!store(out)) return "Couldn't write to flash";
    {
        std::lock_guard<std::mutex> g(lock);
        stored = out;
    }
    apply(doc);
    Serial.printf("config: saved (%u bytes)\n", (unsigned)out.length());
    return "";
}

String setAppOption(const String &appId, const String &key, const String &value) {
    JsonDocument doc;
    deserializeJson(doc, raw());
    for (JsonObject a : doc["apps"].as<JsonArray>()) {
        if (String(a["id"] | "") == appId) {
            a["options"][key] = value;
            String out;
            serializeJson(doc, out);
            if (!store(out)) return "Couldn't write to flash";
            {
                std::lock_guard<std::mutex> g(lock);
                stored = out;
            }
            apply(doc);
            return "";
        }
    }
    return "No app with id " + appId;
}

String setHome(double lat, double lon) {
    if (lat < -90 || lat > 90 || lon < -180 || lon > 180) return "Location out of range";
    JsonDocument doc;
    deserializeJson(doc, raw());
    doc["system"]["lat"] = lat;
    doc["system"]["lon"] = lon;
    String out;
    serializeJson(doc, out);
    return save(out);
}

}  // namespace config
