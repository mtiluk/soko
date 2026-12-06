// Clock: big pixel digits, optional seconds and date.
#include "../gfx.h"
#include "../textutil.h"
#include "all.h"

namespace {

class ClockApp : public App {
public:
    void configure(JsonObjectConst o) override {
        format24_ = o["format24"] | true;
        seconds_ = o["seconds"] | false;
        date_ = o["date"] | true;
        colour_ = gfx::parseColour(o["colour"] | "#E0E0E0", 0xE0E0E0);
        dateColour_ = gfx::parseColour(o["dateColour"] | "#606060", 0x606060);
        blink_ = o["blink"] | false;
    }

    bool ready() override { return timeutil::valid(); }

    void draw(uint32_t now) override {
        struct tm t;
        if (!timeutil::local(t)) return;
        int hour = t.tm_hour;
        String suffix;
        if (!format24_) {
            suffix = hour < 12 ? "AM" : "PM";
            hour = hour % 12;
            if (hour == 0) hour = 12;
        }
        char hm[8];
        if (format24_) snprintf(hm, sizeof hm, "%02d:%02d", hour, t.tm_min);
        else snprintf(hm, sizeof hm, "%d:%02d", hour, t.tm_min);
        String time = hm;
        if (blink_ && (now / 500) % 2) time.replace(":", " ");

        int timeY = date_ ? 24 : 32;
        if (seconds_) {
            char s[4];
            snprintf(s, sizeof s, "%02d", t.tm_sec);
            // HH:MM at 3x with seconds at 2x beside it, bottoms aligned.
            int w = gfx::textWidth(time, 3) + 3 + gfx::textWidth(s, 2);
            int x = (gfx::W - w) / 2;
            gfx::text(x, timeY, time, colour_, 3);
            gfx::text(x + gfx::textWidth(time, 3) + 3, timeY + 4, s, gfx::dim(colour_, 0.6f), 2);
        } else {
            gfx::textCenter(gfx::W / 2, timeY, time, colour_, 3);
        }
        if (suffix.length()) gfx::textRight(gfx::W - 2, 6, suffix, gfx::dim(colour_, 0.5f));

        if (date_) {
            String d = timeutil::format("%A %d %B");
            // "Friday 05 December" -> "Friday 5 December"; shorten if too wide.
            d.replace(" 0", " ");
            if (gfx::textWidth(d) > gfx::W - 4) {
                d = timeutil::format("%a %d %b");
                d.replace(" 0", " ");
            }
            gfx::textCenter(gfx::W / 2, 52, d, dateColour_);
        }
    }

    String describe() override { return name + ": " + timeutil::format(format24_ ? "%H:%M" : "%I:%M %p"); }

private:
    bool format24_ = true, seconds_ = false, date_ = true, blink_ = false;
    uint32_t colour_ = 0xE0E0E0, dateColour_ = 0x606060;
};

}  // namespace

std::unique_ptr<App> makeClockApp() { return std::unique_ptr<App>(new ClockApp()); }
