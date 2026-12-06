// Flight and radar state, ported from soko/model.py (including the fixes on
// the fix/reliability branch: departure/arrival tracking and flight expiry).
// Times are millis(); unsigned subtraction keeps them correct across the
// 49-day wraparound.
#pragma once
#include <Arduino.h>
#include <vector>

constexpr float TAXI_KT = 40;
constexpr double NEAR_NM = 5;        // on the ground at an airport
constexpr double DEPARTURE_NM = 30;  // first seen this close to origin still counts as departing

struct LatLon {
    double lat = 0, lon = 0;
    bool valid = false;
};

double distanceNm(const LatLon &a, const LatLon &b);
double bearingDeg(const LatLon &a, const LatLon &b);
const char *compass(double deg);
String hhmm(double hours);      // "2h05" or "43m"
String hhmmLong(double hours);  // "4h 20min" or "43min"
String thousands(long n);       // 36000 -> "36,000"
bool looksAirline(const String &callsign);

// The subset of an adsb.lol aircraft record soko uses.
struct Aircraft {
    String flight, type, reg;
    LatLon pos;
    bool hasGs = false, hasAlt = false, hasTrack = false;
    float gs = 0, track = 0;
    long alt = 0;
};

struct FlightState {
    String callsign, actype, reg, logo;
    LatLon pos;
    bool hasGs = false, hasAlt = false, hasTrack = false;
    float gs = 0, track = 0;
    long alt = 0;

    String route, origName, destName;
    LatLon orig, dest;
    bool routeMissing = false;

    bool seen = false;
    uint32_t lastSeen = 0;
    uint32_t staleAfterMs = 300000;

    bool seenGround = false;
    bool departed = false, arrived = false;
    uint32_t departedAt = 0, arrivedAt = 0;

    void reset(const String &cs);
    void apply(const Aircraft &a);
    bool fresh() const;
    bool expired(uint32_t afterMs) const;
    bool haveAnything() const { return seen || route.length(); }
    void noteMovement();
    bool legs(double &flown, double &left) const;
    bool elapsedHours(double &hours) const;
};

struct RouteInfo {
    String callsign, route, origName, destName, logo;
    LatLon orig, dest;
    bool missing = false;
};

class RadarState {
public:
    LatLon home;
    int radiusNm = 25;
    uint32_t holdMs = 10000;
    size_t cacheSize = 16;

    std::vector<Aircraft> aircraft;
    bool hasCurrent = false;
    FlightState current;
    uint32_t since = 0;
    bool polled = false;  // at least one poll completed
    bool online = true;   // the latest poll succeeded

    // nullptr means the poll failed: keep the old list and go offline.
    void updateList(const std::vector<Aircraft> *list);
    bool due() const;
    // Advance to the nearest aircraft not shown recently. Returns hasCurrent.
    bool choose();
    void skip();
    void rememberRoute(const FlightState &s);
    bool restoreRoute(FlightState &s) const;
    bool rangeOf(const FlightState &s, double &nm, const char *&point) const;

private:
    std::vector<String> shown_;
    std::vector<RouteInfo> routes_;  // oldest first
};
