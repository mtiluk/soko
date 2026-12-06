// Weather from Open-Meteo (free, no API key): now, plus three days ahead.
#include <mutex>

#include "../config.h"
#include "../gfx.h"
#include "../net.h"
#include "all.h"

namespace {

const uint32_t BRIGHT = 0xE0E0E0, MID = 0x808080, DIM = 0x606060, FAINT = 0x202020;

struct Day {
    String name;
    int code = -1;
    float hi = 0, lo = 0;
};

struct Data {
    bool have = false;
    float temp = 0, wind = 0;
    int humidity = 0, code = 0;
    bool isDay = true;
    Day days[4];
};

// WMO weather codes -> icon and words.
const char *iconFor(int code, bool day) {
    if (code == 0 || code == 1) return day ? "sun" : "moon";
    if (code == 2) return day ? "partly" : "cloud";
    if (code == 3) return "cloud";
    if (code == 45 || code == 48) return "fog";
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "snow";
    if (code >= 95) return "storm";
    if (code >= 51) return "rain";
    return "cloud";
}

const char *wordsFor(int code) {
    switch (code) {
        case 0: return "Clear";
        case 1: return "Mostly clear";
        case 2: return "Partly cloudy";
        case 3: return "Overcast";
        case 45: case 48: return "Fog";
        case 51: case 53: case 55: return "Drizzle";
        case 56: case 57: return "Freezing drizzle";
        case 61: return "Light rain";
        case 63: return "Rain";
        case 65: return "Heavy rain";
        case 66: case 67: return "Freezing rain";
        case 71: return "Light snow";
        case 73: return "Snow";
        case 75: return "Heavy snow";
        case 77: return "Snow grains";
        case 80: case 81: return "Showers";
        case 82: return "Heavy showers";
        case 85: case 86: return "Snow showers";
        case 95: return "Thunderstorm";
        case 96: case 99: return "Storm, hail";
        default: return "";
    }
}

class WeatherApp : public App {
public:
    void configure(JsonObjectConst o) override {
        config::System s = config::system();
        lat_ = o["lat"] | 0.0;
        lon_ = o["lon"] | 0.0;
        if (lat_ == 0 && lon_ == 0) {
            lat_ = s.lat;
            lon_ = s.lon;
        }
        String units = o["units"] | "";
        metric_ = units.length() ? units != "imperial" : s.metric;
        label_ = o["label"] | "";
    }

    bool ready() override {
        std::lock_guard<std::mutex> g(lock_);
        return data_.have || !located();
    }

    uint32_t update() override {
        if (!located()) return 3600000;
        char url[400];
        snprintf(url, sizeof url,
                 "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
                 "&current=temperature_2m,relative_humidity_2m,weather_code,is_day,wind_speed_10m"
                 "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=4%s",
                 lat_, lon_, metric_ ? "" : "&temperature_unit=fahrenheit&wind_speed_unit=mph");
        JsonDocument doc;
        int code;
        net::Request r;
        r.url = url;
        if (!net::requestJson(r, nullptr, doc, code)) {
            Serial.printf("weather: request failed (%d)\n", code);
            return 60000;
        }
        Data d;
        JsonObjectConst c = doc["current"];
        d.temp = c["temperature_2m"] | 0.0f;
        d.humidity = c["relative_humidity_2m"] | 0;
        d.code = c["weather_code"] | 0;
        d.isDay = (c["is_day"] | 1) == 1;
        d.wind = c["wind_speed_10m"] | 0.0f;
        JsonObjectConst daily = doc["daily"];
        for (int i = 0; i < 4; i++) {
            const char *date = daily["time"][i] | "";
            d.days[i].code = daily["weather_code"][i] | -1;
            d.days[i].hi = daily["temperature_2m_max"][i] | 0.0f;
            d.days[i].lo = daily["temperature_2m_min"][i] | 0.0f;
            d.days[i].name = dayName(date);
        }
        d.have = true;
        std::lock_guard<std::mutex> g(lock_);
        data_ = d;
        return 10UL * 60 * 1000;
    }

    void draw(uint32_t now) override {
        if (!located()) {
            gfx::text(4, 10, "Weather", BRIGHT);
            gfx::text(4, 30, "Set your home location", MID);
            gfx::text(4, 44, "at soko.local", DIM);
            return;
        }
        Data d;
        {
            std::lock_guard<std::mutex> g(lock_);
            d = data_;
        }
        if (!d.have) {
            gfx::textCenter(64, 32, "Weather loading...", DIM);
            return;
        }
        gfx::icon(iconFor(d.code, d.isDay), 4, 3, 2);
        String temp = String(lroundf(d.temp)) + "\xC2\xB0";  // UTF-8 degree sign
        gfx::text(34, 15, temp, BRIGHT, 3);
        gfx::textRight(124, 9, String(d.humidity) + "%", DIM);
        gfx::textRight(124, 21, String(lroundf(d.wind)) + (metric_ ? "kph" : "mph"), DIM);

        String words = label_.length() ? label_ : String(wordsFor(d.code));
        String hilo = String(lroundf(d.days[0].hi)) + "/" + String(lroundf(d.days[0].lo));
        gfx::text(4, 36, gfx::fit(words, 118 - gfx::textWidth(hilo) - 4), MID);
        gfx::textRight(124, 36, hilo, MID);

        gfx::hline(4, 41, 120, FAINT);
        for (int i = 1; i <= 3; i++) {
            const Day &day = d.days[i];
            if (day.code < 0) continue;
            int x = 2 + (i - 1) * 42;
            gfx::textCenter(x + 20, 47, day.name, DIM);
            gfx::icon(iconFor(day.code, true), x, 51, 1);
            gfx::text(x + 14, 57, String(lroundf(day.hi)) + "/" + String(lroundf(day.lo)), MID);
        }
    }

    String describe() override {
        std::lock_guard<std::mutex> g(lock_);
        if (!data_.have) return name + ": loading";
        return name + ": " + String(lroundf(data_.temp)) + (metric_ ? "C " : "F ") + wordsFor(data_.code);
    }

private:
    double lat_ = 0, lon_ = 0;
    bool metric_ = true;
    String label_;
    std::mutex lock_;
    Data data_;

    bool located() const { return lat_ != 0 || lon_ != 0; }

    // "2026-12-05" -> "Sat" (Zeller-style day of week).
    static String dayName(const char *date) {
        int y, m, d;
        if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3) return "";
        static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
        if (m < 3) y -= 1;
        int wd = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
        static const char *names[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
        return names[wd];
    }
};

}  // namespace

std::unique_ptr<App> makeWeatherApp() { return std::unique_ptr<App>(new WeatherApp()); }
