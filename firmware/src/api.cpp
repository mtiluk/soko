#include "api.h"

#include <ArduinoJson.h>

#include "net.h"

namespace api {

static const char *POSITION_API = "https://api.adsb.lol/v2/callsign/";
static const char *NEARBY_API = "https://api.adsb.lol/v2/point/%.4f/%.4f/%d";
static const char *ROUTE_API = "https://api.adsbdb.com/v0/callsign/";

// Only keep the fields soko uses, so even a 250nm radius fits in memory.
static const JsonDocument &aircraftFilter() {
    static JsonDocument filter;
    if (filter.isNull()) {
        JsonObject ac = filter["ac"].add<JsonObject>();
        for (const char *key : {"flight", "t", "r", "lat", "lon", "gs", "alt_baro", "track"}) {
            ac[key] = true;
        }
    }
    return filter;
}

static const JsonDocument &routeFilter() {
    static JsonDocument filter;
    if (filter.isNull()) {
        JsonObject route = filter["response"]["flightroute"].to<JsonObject>();
        route["airline"]["icao"] = true;
        for (const char *end : {"origin", "destination"}) {
            JsonObject e = route[end].to<JsonObject>();
            for (const char *key : {"municipality", "name", "latitude", "longitude", "iata_code"}) {
                e[key] = true;
            }
        }
    }
    return filter;
}

// v as a string, or fallback if it's missing or empty.
static String str(JsonVariantConst v, const char *fallback = "") {
    const char *s = v.as<const char *>();
    return (s && *s) ? String(s) : String(fallback);
}

static void parseAircraft(JsonObjectConst a, Aircraft &out) {
    out.flight = str(a["flight"]);
    out.flight.trim();
    out.flight.toUpperCase();
    out.type = str(a["t"]);
    out.reg = str(a["r"]);
    out.reg.trim();
    if (a["lat"].is<double>() && a["lon"].is<double>()) {
        out.pos = {a["lat"].as<double>(), a["lon"].as<double>(), true};
    }
    // alt_baro is the string "ground" on the ground, so check it's a number.
    if ((out.hasGs = a["gs"].is<float>())) out.gs = a["gs"].as<float>();
    if ((out.hasAlt = a["alt_baro"].is<long>() || a["alt_baro"].is<float>())) {
        out.alt = lround(a["alt_baro"].as<double>());
    }
    if ((out.hasTrack = a["track"].is<float>())) out.track = a["track"].as<float>();
}

bool fetchPosition(FlightState &s) {
    JsonDocument doc;
    int code;
    if (!net::getJson(String(POSITION_API) + s.callsign, aircraftFilter(), doc, code)) return false;
    JsonArrayConst list = doc["ac"];
    if (list.isNull() || list.size() == 0) return false;
    Aircraft a;
    parseAircraft(list[0], a);
    s.apply(a);
    return true;
}

bool fetchNearby(const LatLon &home, int radiusNm, std::vector<Aircraft> &out, int &code) {
    char url[96];
    snprintf(url, sizeof url, NEARBY_API, home.lat, home.lon, radiusNm);
    JsonDocument doc;
    out.clear();
    if (!net::getJson(url, aircraftFilter(), doc, code)) {
        Serial.printf("radar: %s failed (%d)\n", url, code);
        return false;
    }
    for (JsonObjectConst a : doc["ac"].as<JsonArrayConst>()) {
        Aircraft ac;
        parseAircraft(a, ac);
        out.push_back(ac);
    }
    return true;
}

bool fetchRoute(FlightState &s) {
    if (s.route.length() || s.routeMissing) return false;
    JsonDocument doc;
    int code;
    bool ok = net::getJson(String(ROUTE_API) + s.callsign, routeFilter(), doc, code);
    Serial.printf("route: %s %d %d\n", s.callsign.c_str(), code, ok);
    if (code == 404) {
        s.routeMissing = true;
        return false;
    }
    if (!ok) return false;
    JsonObjectConst route = doc["response"]["flightroute"];
    if (route.isNull()) return false;

    s.logo = str(route["airline"]["icao"]);
    JsonObjectConst origin = route["origin"], dest = route["destination"];
    s.origName = str(origin["municipality"], str(origin["name"]).c_str());
    s.destName = str(dest["municipality"], str(dest["name"]).c_str());

    if (!origin["latitude"].is<double>() || !dest["latitude"].is<double>()) return false;
    s.orig = {origin["latitude"].as<double>(), origin["longitude"].as<double>(), true};
    s.dest = {dest["latitude"].as<double>(), dest["longitude"].as<double>(), true};
    s.route = str(origin["iata_code"], "?") + "-" + str(dest["iata_code"], "?");
    return true;
}

}  // namespace api
