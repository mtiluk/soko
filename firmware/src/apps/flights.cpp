// Flights: radar (aircraft near home) or follow one callsign. The original
// soko screens, ported from screens/flight.py and screens/radar.py.
#include <mutex>

#include "../api.h"
#include "../config.h"
#include "../gfx.h"
#include "../logos.h"
#include "../model.h"
#include "all.h"

namespace {

const uint32_t BRIGHT = 0xE0E0E0, MID = 0x808080, DIM = 0x606060, FAINT = 0x202020, GREEN = 0x006000;
const int LOGO_SCALE = 2, LOGO_W = 23, LOGO_H = 18, LOGO_X = 4, LOGO_Y = 2;
const int MARGIN_L = 4, MARGIN_R = 123, TEXT_X = 52;
const int ROW_1 = 10, ROW_2 = 20, ROW_3 = 30, ROW_4 = 54, ROW_5 = 44, BAR_Y = 61;

const uint32_t POLL_MS = 15000;
const int RADAR_TRIES = 4;
// No position for this long means the tracked flight is over.
const uint32_t FLIGHT_RESET_MS = 8UL * 3600 * 1000;

// What draw() needs, copied out of the worker's state under the lock.
struct View {
    bool radar = true;
    bool polled = false;  // anything to show yet
    bool hasCurrent = false, online = true;
    int radiusNm = 0;
    int error = 0;  // the last failed request's HTTP status, or <= 0
    String rangeText;
    FlightState flight;
};

void drawLogo(const String &code) {
    static uint16_t pixels[LOGO_W * LOGO_H * 2];
    uint8_t w, h;
    if (logos::load(code, w, h, pixels, sizeof pixels / sizeof pixels[0])) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint16_t c = pixels[y * w + x];
                if (c) gfx::canvas->fillRect(LOGO_X + x * LOGO_SCALE, LOGO_Y + y * LOGO_SCALE, LOGO_SCALE, LOGO_SCALE, c);
            }
        return;
    }
    // Placeholder: a 2px box with the first three letters, both at 2x.
    int bw = LOGO_W * LOGO_SCALE, bh = LOGO_H * LOGO_SCALE;
    gfx::rect(LOGO_X, LOGO_Y, bw, bh, FAINT);
    gfx::rect(LOGO_X + 1, LOGO_Y + 1, bw - 2, bh - 2, FAINT);
    gfx::textCenter(LOGO_X + bw / 2, LOGO_Y + bh / 2, code.substring(0, 3), DIM, 2);
}

void drawRows(const String &callsign, uint32_t csColour, const String &route, const String &actype) {
    int limit = MARGIN_R - TEXT_X;
    gfx::text(TEXT_X, ROW_1, gfx::fit(callsign, limit), csColour);
    gfx::text(TEXT_X, ROW_2, gfx::fit(route, limit), MID);
    gfx::text(TEXT_X, ROW_3, gfx::fit(actype, limit), DIM);
}

// line1 sits on ROW_4 (bottom), line2 on ROW_5 above it.
void drawStatus(const String &line1, const String &line2, uint32_t colour, int limit1 = MARGIN_R - MARGIN_L) {
    gfx::text(MARGIN_L, ROW_4, gfx::fit(line1, limit1), colour);
    gfx::text(MARGIN_L, ROW_5, gfx::fit(line2, MARGIN_R - MARGIN_L), colour);
}

void drawProgress(double f) {
    gfx::hline(MARGIN_L, BAR_Y, MARGIN_R - MARGIN_L + 1, FAINT);
    f = constrain(f, 0.0, 1.0);
    int end = MARGIN_L + (int)((MARGIN_R - MARGIN_L) * f);
    if (end > MARGIN_L) gfx::hline(MARGIN_L, BAR_Y, end - MARGIN_L + 1, GREEN);
}

String telemetry(const FlightState &f) {
    String alt = f.hasAlt ? String(thousands(f.alt) + "ft") : String("--");
    String spd = (f.hasGs && f.gs > 0) ? String(String((int)f.gs) + "kt") : String("--");
    return alt + "  " + spd;
}

void drawFlight(const FlightState &f) {
    drawLogo(f.logo.length() ? f.logo : f.callsign.substring(0, 3));
    drawRows(f.callsign, f.fresh() ? BRIGHT : MID, f.route.length() ? f.route : "---",
             f.actype.length() ? f.actype : "----");
    double flown, left;
    bool moving = f.hasGs && f.gs > TAXI_KT;
    if (!f.legs(flown, left)) {
        drawProgress(0);
        if (f.pos.valid && f.fresh()) drawStatus("In flight", telemetry(f), MID);
        else drawStatus("Searching", "No route data", DIM);
        return;
    }
    if (left < NEAR_NM && !moving) {
        drawProgress(1);
        double hours;
        String took = (f.elapsedHours(hours) && hours > 0) ? String("Took ") + hhmmLong(hours) : String("Flight complete");
        drawStatus(took, "Flight landed", GREEN);
        return;
    }
    if (flown < NEAR_NM && !moving) {
        drawProgress(0);
        drawStatus("On ground", "Preparing to takeoff", MID);
        return;
    }
    drawProgress(flown / (flown + left));
    if (f.hasGs && f.gs > 0) {
        drawStatus(String("Departed ") + hhmm(flown / f.gs) + " ago", String("Arriving in ") + hhmm(left / f.gs), MID);
    } else {
        drawStatus("In flight", String((int)left) + "nm to run", MID);
    }
}

void drawRadar(const View &v) {
    if (!v.hasCurrent) {
        drawLogo("");
        drawRows("RADAR", MID, "---", "----");
        if (v.online) drawStatus("Scanning", String(v.radiusNm) + "nm radius", DIM);
        else drawStatus(v.error > 0 ? String("Error ") + v.error + ", retrying" : String("Retrying..."), "No flight data", DIM);
        return;
    }
    const FlightState &f = v.flight;
    drawLogo(f.logo.length() ? f.logo : f.callsign.substring(0, 3));
    String route, line1, line2;
    if (f.route.length()) {
        route = f.route;
        line1 = String("From ") + (f.origName.length() ? f.origName : String("?"));
        line2 = String("To ") + (f.destName.length() ? f.destName : String("?"));
    } else {
        route = f.reg.length() ? f.reg : "---";
        line1 = f.hasTrack ? String("Heading ") + compass(f.track) : String("In flight");
        line2 = telemetry(f);
    }
    drawRows(f.callsign, BRIGHT, route, f.actype.length() ? f.actype : "----");
    gfx::textRight(MARGIN_R, ROW_4, v.rangeText, DIM);
    drawStatus(line1, line2, MID, MARGIN_R - MARGIN_L - gfx::textWidth(v.rangeText) - 4);
}

class FlightsApp : public App {
public:
    void configure(JsonObjectConst o) override {
        radarMode_ = String(o["mode"] | "radar") != "flight";
        callsign_ = o["callsign"] | "";
        callsign_.toUpperCase();
        callsign_.replace(" ", "");
        radar_.radiusNm = constrain(o["radius"] | 25, 1, 250);
        radar_.holdMs = (uint32_t)constrain(o["rotate"] | 10, 3, 120) * 1000;
        interrupt_ = o["interrupt"] | false;
        interruptNm_ = o["interruptNm"] | 3.0;
        skipEmpty_ = o["skipEmpty"] | false;
        config::System s = config::system();
        radar_.home = {s.lat, s.lon, s.hasHome()};
        flight_.reset(callsign_);
        view_.radar = radarMode_;
        view_.radiusNm = radar_.radiusNm;
    }

    uint32_t update() override {
        uint32_t now = millis();
        if (radarMode_ && !radar_.home.valid) return 60000;  // draw() asks for a home location
        if (!polledOnce_ || now - lastPoll_ >= POLL_MS) {
            polledOnce_ = true;
            lastPoll_ = now;
            if (radarMode_) {
                int code = 0;
                bool ok = api::fetchNearby(radar_.home, radar_.radiusNm, list_, code);
                error_ = ok ? 0 : code;
                radar_.updateList(ok ? &list_ : nullptr);
                checkOverhead();
                dirty_ = true;
            } else {
                if (flight_.expired(FLIGHT_RESET_MS)) {
                    Serial.printf("flights: flight over, resetting %s\n", flight_.callsign.c_str());
                    flight_.reset(callsign_);
                }
                api::fetchPosition(flight_);
                flight_.noteMovement();
                api::fetchRoute(flight_);
            }
            publish();
        }
        // With an empty sky due() is always true; only redraw after a poll.
        if (radarMode_ && radar_.due() && (!radar_.aircraft.empty() || dirty_)) {
            advance();
            dirty_ = false;
            publish();
        }
        return 200;
    }

    bool ready() override {
        if (!skipEmpty_ || !radarMode_) return true;
        std::lock_guard<std::mutex> g(lock_);
        return view_.hasCurrent;
    }

    void draw(uint32_t now) override {
        View v;
        {
            std::lock_guard<std::mutex> g(lock_);
            v = view_;
        }
        if (radarMode_ && !radar_.home.valid) {
            gfx::text(4, 10, "Radar", BRIGHT);
            gfx::text(4, 30, "Set your home location", MID);
            gfx::text(4, 44, "at soko.local", DIM);
            return;
        }
        if (!v.polled) {
            gfx::loadingArt(now);
            return;
        }
        if (v.radar) drawRadar(v);
        else drawFlight(v.flight);
    }

    bool wantsInterrupt() override { return overhead_; }
    void interruptShown() override { overhead_ = false; }

    String describe() override {
        std::lock_guard<std::mutex> g(lock_);
        if (!view_.polled) return name + ": loading";
        if (view_.radar && !view_.hasCurrent) {
            if (view_.online) return name + ": scanning " + view_.radiusNm + "nm";
            return name + ": no flight data" + (view_.error ? String(" (error ") + view_.error + ")" : String(""));
        }
        String out = name + ": " + view_.flight.callsign;
        if (view_.flight.route.length()) out += " " + view_.flight.route;
        if (view_.rangeText.length()) out += ", " + view_.rangeText;
        return out;
    }

private:
    bool radarMode_ = true, interrupt_ = false, skipEmpty_ = false;
    double interruptNm_ = 3;
    String callsign_;
    RadarState radar_;
    FlightState flight_;
    std::vector<Aircraft> list_;
    std::vector<String> announced_;  // callsigns that already cut in
    bool polledOnce_ = false, dirty_ = false;
    uint32_t lastPoll_ = 0;
    int error_ = 0;
    std::atomic<bool> overhead_{false};

    std::mutex lock_;
    View view_;

    // A plane coming within interruptNm cuts into the playlist once.
    void checkOverhead() {
        if (!interrupt_) return;
        std::vector<String> close;
        for (const Aircraft &a : list_) {
            if (!a.pos.valid || !a.flight.length()) continue;
            if (distanceNm(radar_.home, a.pos) <= interruptNm_) close.push_back(a.flight);
        }
        for (const String &cs : close) {
            bool seen = false;
            for (const String &s : announced_) seen |= s == cs;
            if (!seen) {
                overhead_ = true;
                radar_.since = millis() - radar_.holdMs;  // rotate to it now
                break;
            }
        }
        announced_ = close;  // forget planes once they've left
    }

    // Pick the next aircraft, preferring ones with a known route.
    void advance() {
        bool have = false;
        FlightState picked;
        for (int i = 0; i < RADAR_TRIES; i++) {
            if (!radar_.choose()) {
                have = false;
                break;
            }
            have = true;
            FlightState &cur = radar_.current;
            if (!cur.route.length() && !cur.routeMissing) {
                api::fetchRoute(cur);
                radar_.rememberRoute(cur);
            }
            picked = cur;
            if (cur.route.length()) break;
            radar_.skip();
        }
        if (have && !radar_.hasCurrent) {
            radar_.current = picked;
            radar_.hasCurrent = true;
            radar_.since = millis();
        }
    }

    void publish() {
        View v;
        v.radar = radarMode_;
        v.radiusNm = radar_.radiusNm;
        if (radarMode_) {
            // A failed poll counts too: it shows the error, not the loading art.
            v.polled = radar_.hasCurrent || radar_.polled || !radar_.online;
            v.hasCurrent = radar_.hasCurrent;
            v.online = radar_.online;
            v.error = error_;
            if (radar_.hasCurrent) {
                v.flight = radar_.current;
                double nm;
                const char *point;
                if (radar_.rangeOf(radar_.current, nm, point)) v.rangeText = String((int)nm) + "nm " + point;
            }
        } else {
            v.polled = flight_.haveAnything() || polledOnce_;
            v.flight = flight_;
        }
        std::lock_guard<std::mutex> g(lock_);
        view_ = v;
    }
};

}  // namespace

std::unique_ptr<App> makeFlightsApp() { return std::unique_ptr<App>(new FlightsApp()); }
