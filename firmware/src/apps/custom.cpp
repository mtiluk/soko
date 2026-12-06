// Custom: your own layout of text, icons, bars and images, filled from any
// JSON web address (Home Assistant, a stock API, your own server...).
// Text uses {{path}} templates, e.g. "{{main.temp:1}}°C".
#include <LittleFS.h>

#include <mutex>

#include "../gfx.h"
#include "../net.h"
#include "../textutil.h"
#include "all.h"

namespace {

enum class Kind { Text, Icon, Image, Rect, Bar };

struct Element {
    Kind kind = Kind::Text;
    int x = 0, y = 0, w = 0, h = 0, size = 1;
    uint32_t colour = 0xE0E0E0, track = 0x202020;
    bool fill = true;
    char align = 'l';
    String text;  // text template, icon name, image file or bar value
    float lo = 0, hi = 100;
    // Image cache (display loop only).
    uint16_t *px = nullptr;
    int pw = 0, ph = 0;
    bool loaded = false;
};

class CustomApp : public App {
public:
    ~CustomApp() override {
        for (Element &e : elements_) free(e.px);
    }

    void configure(JsonObjectConst o) override {
        url_ = o["url"] | "";
        url_.trim();
        headerName_ = o["headerName"] | "";
        headerValue_ = o["headerValue"] | "";
        refreshMs_ = (uint32_t)constrain(o["refresh"] | 60, 5, 86400) * 1000;
        for (JsonObjectConst e : o["elements"].as<JsonArrayConst>()) {
            Element el;
            String k = e["type"] | "text";
            el.kind = k == "icon" ? Kind::Icon : k == "image" ? Kind::Image : k == "rect" ? Kind::Rect
                    : k == "bar" ? Kind::Bar : Kind::Text;
            el.x = e["x"] | 0;
            el.y = e["y"] | 0;
            el.w = e["w"] | 0;
            el.h = e["h"] | 0;
            el.size = constrain(e["size"] | 1, 1, 4);
            el.colour = gfx::parseColour(e["colour"] | "#E0E0E0", 0xE0E0E0);
            el.track = gfx::parseColour(e["track"] | "#202020", 0x202020);
            el.fill = e["fill"] | true;
            String a = e["align"] | "left";
            el.align = a == "center" ? 'c' : a == "right" ? 'r' : 'l';
            el.text = e["text"] | "";
            el.lo = e["min"] | 0.0f;
            el.hi = e["max"] | 100.0f;
            if (el.kind == Kind::Image && el.text.length() && !el.text.startsWith("/")) el.text = "/img/" + el.text;
            tmpl::paths(el.text, paths_);
            elements_.push_back(el);
        }
        for (const String &p : paths_) tmpl::addToFilter(filter_, p);
    }

    uint32_t update() override {
        if (!url_.length()) return 3600000;
        net::Request r;
        r.url = url_;
        r.headers.push_back({"Accept", "application/json"});
        if (headerName_.length()) r.headers.push_back({headerName_, headerValue_});
        auto doc = std::make_shared<JsonDocument>();
        int code;
        bool ok = net::requestJson(r, paths_.empty() ? nullptr : &filter_, *doc, code);
        std::lock_guard<std::mutex> g(lock_);
        if (ok) {
            data_ = doc;
            error_ = "";
        } else {
            error_ = code > 0 ? String("HTTP ") + code : String("No answer");
        }
        return ok ? refreshMs_ : min<uint32_t>(refreshMs_, 60000);
    }

    void draw(uint32_t now) override {
        std::shared_ptr<JsonDocument> data;
        String err;
        {
            std::lock_guard<std::mutex> g(lock_);
            data = data_;
            err = error_;
        }
        JsonVariantConst root = data ? data->as<JsonVariantConst>() : JsonVariantConst();
        for (Element &e : elements_) {
            switch (e.kind) {
                case Kind::Text: {
                    String s = tmpl::expand(e.text, root);
                    int x1 = e.w > 0 ? e.x + e.w - 1 : gfx::W - 1;
                    gfx::textBox(e.x, x1, e.y + 4 * e.size, s, e.colour, e.size, e.align, now, enteredAt);
                    break;
                }
                case Kind::Icon:
                    gfx::icon(tmpl::expand(e.text, root), e.x, e.y, e.size);
                    break;
                case Kind::Image:
                    if (!e.loaded) loadImage(e);
                    if (e.px) gfx::bitmapFit(e.px, e.pw, e.ph, e.x, e.y, e.w ? e.w : e.pw, e.h ? e.h : e.ph);
                    break;
                case Kind::Rect:
                    if (e.fill) gfx::fillRect(e.x, e.y, e.w, e.h, e.colour);
                    else gfx::rect(e.x, e.y, e.w, e.h, e.colour);
                    break;
                case Kind::Bar: {
                    float v = tmpl::expand(e.text, root).toFloat();
                    float f = e.hi != e.lo ? (v - e.lo) / (e.hi - e.lo) : 0;
                    if (e.h > e.w) {  // vertical: fills upwards
                        f = constrain(f, 0.0f, 1.0f);
                        int fh = lroundf(e.h * f);
                        gfx::fillRect(e.x, e.y, e.w, e.h, e.track);
                        gfx::fillRect(e.x, e.y + e.h - fh, e.w, fh, e.colour);
                    } else {
                        gfx::bar(e.x, e.y, e.w, max(1, e.h), f, e.colour, e.track);
                    }
                    break;
                }
            }
        }
        // A small red dot in the corner if the last fetch failed.
        if (url_.length() && err.length()) gfx::fillRect(gfx::W - 2, 0, 2, 2, 0x800000);
    }

    String describe() override {
        std::lock_guard<std::mutex> g(lock_);
        if (url_.length() && error_.length()) return name + ": " + error_;
        return name;
    }

private:
    String url_, headerName_, headerValue_;
    uint32_t refreshMs_ = 60000;
    std::vector<Element> elements_;
    std::vector<String> paths_;
    JsonDocument filter_;

    std::mutex lock_;
    std::shared_ptr<JsonDocument> data_;
    String error_;

    static void loadImage(Element &e) {
        e.loaded = true;
        File f = LittleFS.open(e.text, "r");
        uint8_t head[8];
        if (!f || f.read(head, 8) != 8 || memcmp(head, "SIMG", 4)) return;
        int w = head[4] | (head[5] << 8), h = head[6] | (head[7] << 8);
        if (w <= 0 || h <= 0 || w > 128 || h > 64) return;
        e.px = (uint16_t *)ps_malloc(w * h * 2);
        if (!e.px) return;
        if (f.read((uint8_t *)e.px, w * h * 2) != (size_t)(w * h * 2)) {
            free(e.px);
            e.px = nullptr;
            return;
        }
        e.pw = w;
        e.ph = h;
    }
};

}  // namespace

std::unique_ptr<App> makeCustomApp() { return std::unique_ptr<App>(new CustomApp()); }
