// adsb.lol (positions) and adsbdb (routes), ported from soko/api.py.
#pragma once
#include <vector>

#include "model.h"

namespace api {

// Latest fix for s.callsign. Returns true if anything came back.
bool fetchPosition(FlightState &s);

// Aircraft within radiusNm of home. Returns false if the request failed (as
// opposed to true with an empty list for an empty sky).
bool fetchNearby(const LatLon &home, int radiusNm, std::vector<Aircraft> &out, int &code);

// Route for s.callsign, once per flight: kept on success, and a 404 marks it
// missing so it isn't asked again.
bool fetchRoute(FlightState &s);

}  // namespace api
