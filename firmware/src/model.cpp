#include "model.h"

#include <algorithm>
#include <math.h>

static constexpr double EARTH_RADIUS_NM = 3440.065;

static double rad(double d) { return d * M_PI / 180.0; }

double distanceNm(const LatLon &a, const LatLon &b) {
    double lat1 = rad(a.lat), lat2 = rad(b.lat);
    double dlat = lat2 - lat1, dlon = rad(b.lon - a.lon);
    double h = sin(dlat / 2) * sin(dlat / 2) + cos(lat1) * cos(lat2) * sin(dlon / 2) * sin(dlon / 2);
    return 2 * EARTH_RADIUS_NM * asin(sqrt(h));
}

double bearingDeg(const LatLon &a, const LatLon &b) {
    double lat1 = rad(a.lat), lat2 = rad(b.lat), dlon = rad(b.lon - a.lon);
    double x = sin(dlon) * cos(lat2);
    double y = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dlon);
    return fmod(atan2(x, y) * 180.0 / M_PI + 360.0, 360.0);
}

const char *compass(double deg) {
    static const char *points[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return points[((int)floor((deg + 22.5) / 45.0)) % 8];
}

static void splitHours(double hours, int &h, int &m) {
    if (hours < 0) hours = 0;
    h = (int)hours;
    m = (int)((hours - h) * 60);
}

String hhmm(double hours) {
    int h, m;
    splitHours(hours, h, m);
    char buf[16];
    if (h) snprintf(buf, sizeof buf, "%dh%02d", h, m);
    else snprintf(buf, sizeof buf, "%dm", m);
    return buf;
}

String hhmmLong(double hours) {
    int h, m;
    splitHours(hours, h, m);
    char buf[20];
    if (h) snprintf(buf, sizeof buf, "%dh %dmin", h, m);
    else snprintf(buf, sizeof buf, "%dmin", m);
    return buf;
}

String thousands(long n) {
    String s = String(n < 0 ? -n : n);
    String out;
    while (s.length() > 3) {
        out = String(",") + s.substring(s.length() - 3) + out;
        s = s.substring(0, s.length() - 3);
    }
    return String(n < 0 ? "-" : "") + s + out;
}

bool looksAirline(const String &cs) {
    return cs.length() >= 4 && isalpha(cs[0]) && isalpha(cs[1]) && isalpha(cs[2]) && isdigit(cs[3]);
}

// --- FlightState -------------------------------------------------------------

void FlightState::reset(const String &cs) {
    uint32_t stale = staleAfterMs;
    *this = FlightState();
    staleAfterMs = stale;
    callsign = cs;
    callsign.toUpperCase();
}

void FlightState::apply(const Aircraft &a) {
    if (a.type.length()) actype = a.type;
    if (a.reg.length()) reg = a.reg;
    pos = a.pos;
    hasGs = a.hasGs;
    gs = a.gs;
    hasAlt = a.hasAlt;
    alt = a.alt;
    hasTrack = a.hasTrack;
    track = a.track;
    seen = true;
    lastSeen = millis();
}

bool FlightState::fresh() const { return seen && millis() - lastSeen < staleAfterMs; }

bool FlightState::expired(uint32_t afterMs) const { return seen && millis() - lastSeen > afterMs; }

bool FlightState::legs(double &flown, double &left) const {
    if (!pos.valid || !orig.valid || !dest.valid) return false;
    flown = distanceNm(orig, pos);
    left = distanceNm(pos, dest);
    return true;
}

void FlightState::noteMovement() {
    // The departure clock only starts if we saw the aircraft on the ground or
    // just after takeoff, so booting mid-flight doesn't produce a bogus
    // flight time. Arrival freezes the clock once it has landed.
    if (!hasGs) return;
    double flown, left;
    bool haveLegs = legs(flown, left);

    if (gs <= TAXI_KT) {
        seenGround = true;
        if (departed && !arrived && haveLegs && left < NEAR_NM) {
            arrived = true;
            arrivedAt = millis();
        }
        return;
    }
    arrived = false;  // fast again: a go-around or a bad fix
    if (!departed && (seenGround || (haveLegs && flown < DEPARTURE_NM))) {
        departed = true;
        departedAt = millis();
    }
}

bool FlightState::elapsedHours(double &hours) const {
    if (!departed) return false;
    uint32_t end = arrived ? arrivedAt : millis();
    hours = (end - departedAt) / 3600000.0;
    return true;
}

// --- RadarState --------------------------------------------------------------

void RadarState::updateList(const std::vector<Aircraft> *list) {
    if (!list) {
        online = false;
        return;
    }
    online = true;
    polled = true;
    aircraft.clear();
    for (const Aircraft &a : *list) {
        if (looksAirline(a.flight) && a.pos.valid) aircraft.push_back(a);
    }
}

bool RadarState::due() const { return !hasCurrent || millis() - since >= holdMs; }

bool RadarState::choose() {
    if (aircraft.empty()) {
        hasCurrent = false;
        return false;
    }
    std::vector<const Aircraft *> cands;
    for (const Aircraft &a : aircraft) cands.push_back(&a);
    std::sort(cands.begin(), cands.end(), [this](const Aircraft *a, const Aircraft *b) {
        return distanceNm(home, a->pos) < distanceNm(home, b->pos);
    });

    const Aircraft *pick = nullptr;
    for (const Aircraft *a : cands) {
        if (std::find(shown_.begin(), shown_.end(), a->flight) == shown_.end()) {
            pick = a;
            break;
        }
    }
    if (!pick) {
        shown_.clear();
        pick = cands[0];
    }

    current.reset(pick->flight);
    current.apply(*pick);
    restoreRoute(current);
    hasCurrent = true;
    since = millis();
    shown_.push_back(current.callsign);
    if (shown_.size() > cacheSize) shown_.erase(shown_.begin());
    return true;
}

void RadarState::skip() {
    hasCurrent = false;
    since = 0;
}

void RadarState::rememberRoute(const FlightState &s) {
    for (auto it = routes_.begin(); it != routes_.end(); ++it) {
        if (it->callsign == s.callsign) {
            routes_.erase(it);
            break;
        }
    }
    RouteInfo r;
    r.callsign = s.callsign;
    r.route = s.route;
    r.origName = s.origName;
    r.destName = s.destName;
    r.logo = s.logo;
    r.orig = s.orig;
    r.dest = s.dest;
    r.missing = s.routeMissing;
    routes_.push_back(r);
    if (routes_.size() > cacheSize) routes_.erase(routes_.begin());
}

bool RadarState::restoreRoute(FlightState &s) const {
    for (const RouteInfo &r : routes_) {
        if (r.callsign == s.callsign) {
            s.route = r.route;
            s.origName = r.origName;
            s.destName = r.destName;
            s.logo = r.logo;
            s.orig = r.orig;
            s.dest = r.dest;
            s.routeMissing = r.missing;
            return true;
        }
    }
    return false;
}

bool RadarState::rangeOf(const FlightState &s, double &nm, const char *&point) const {
    if (!s.pos.valid) return false;
    nm = distanceNm(home, s.pos);
    point = compass(bearingDeg(home, s.pos));
    return true;
}
