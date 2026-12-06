// Spotify: what's playing, with album art.
//
// Uses your own Spotify developer app (client id + secret) and a refresh
// token, which the web panel gets for you (see "Connect Spotify" there).
#include <JPEGDEC.h>
#include <base64.h>

#include <mutex>

#include "../config.h"
#include "../gfx.h"
#include "../net.h"
#include "all.h"

namespace {

const uint32_t BRIGHT = 0xE0E0E0, MID = 0x909090, DIM = 0x606060, FAINT = 0x202020, GREEN = 0x1DB954;
const int ART = 64;
const size_t MAX_JPEG = 96 * 1024;

struct Track {
    bool have = false;      // a response came back
    bool playing = false;   // something is playing right now
    bool active = false;    // something is loaded (playing or paused)
    String id, title, artist, album, artUrl;
    uint32_t progressMs = 0, durationMs = 0, fetchedAt = 0;
};

// JPEG decoding writes through this (JPEGDEC's callback has no context).
struct Decode {
    uint16_t *px = nullptr;
    int w = 0, h = 0;
};
Decode *decodeTarget = nullptr;

int jpegDraw(JPEGDRAW *d) {
    Decode *t = decodeTarget;
    for (int y = 0; y < d->iHeight; y++) {
        int ty = d->y + y;
        if (ty >= t->h) break;
        for (int x = 0; x < d->iWidth; x++) {
            int tx = d->x + x;
            if (tx < t->w) t->px[ty * t->w + tx] = d->pPixels[y * d->iWidth + x];
        }
    }
    return 1;
}

String mmss(uint32_t ms) {
    uint32_t s = ms / 1000;
    char buf[12];
    snprintf(buf, sizeof buf, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    return buf;
}

class SpotifyApp : public App {
public:
    ~SpotifyApp() override {
        free(art_);
        free(artNext_);
    }

    void configure(JsonObjectConst o) override {
        clientId_ = o["clientId"] | "";
        clientSecret_ = o["clientSecret"] | "";
        refreshToken_ = o["refreshToken"] | "";
        onlyPlaying_ = o["onlyPlaying"] | true;
        interruptOnChange_ = o["interruptOnChange"] | false;
    }

    bool connected() const { return clientId_.length() && clientSecret_.length() && refreshToken_.length(); }

    uint32_t update() override {
        if (!connected()) return 3600000;
        uint32_t now = millis();
        if (!accessToken_.length() || (int32_t)(now - tokenExpires_) >= 0) {
            if (!refresh()) return 5UL * 60 * 1000;
        }
        net::Request r;
        r.url = "https://api.spotify.com/v1/me/player/currently-playing?additional_types=episode";
        r.headers.push_back({"Authorization", "Bearer " + accessToken_});
        JsonDocument doc;
        int code;
        bool ok = net::requestJson(r, &filter(), doc, code);
        if (code == 401) {
            accessToken_ = "";
            return 1000;
        }
        if (code == 429) return 60000;  // rate limited
        Track t;
        t.have = code == 204 || ok;
        if (ok) parse(doc, t);
        t.fetchedAt = millis();
        if (t.have) setError("");
        else if (code != 204) setError("Spotify unreachable");

        String oldId, oldArt;
        {
            std::lock_guard<std::mutex> g(lock_);
            oldId = track_.id;
            oldArt = artUrl_;
        }
        if (t.artUrl.length() && t.artUrl != oldArt) loadArt(t.artUrl);
        if (interruptOnChange_ && t.playing && t.id.length() && oldId.length() && t.id != oldId) changed_ = true;
        {
            std::lock_guard<std::mutex> g(lock_);
            track_ = t;
        }
        if (visible) return 3000;
        return (onlyPlaying_ || interruptOnChange_) ? 10000 : 30000;
    }

    bool ready() override {
        if (!connected()) return true;  // shows how to connect
        std::lock_guard<std::mutex> g(lock_);
        if (error_.length()) return !onlyPlaying_;
        return onlyPlaying_ ? track_.playing : track_.have;
    }

    void draw(uint32_t now) override {
        if (!connected()) {
            gfx::icon("music", 4, 4, 2);
            gfx::text(32, 12, "Spotify", BRIGHT);
            gfx::text(4, 38, "Connect your account", MID);
            gfx::text(4, 50, "at soko.local", DIM);
            return;
        }
        Track t;
        String err;
        bool haveArt;
        {
            std::lock_guard<std::mutex> g(lock_);
            t = track_;
            err = error_;
            haveArt = art_ != nullptr && artUrl_ == t.artUrl;
            if (haveArt) gfx::bitmapFit(art_, ART, ART, 0, 0, ART, ART);
        }
        if (!haveArt) {
            gfx::rect(0, 0, ART, ART, FAINT);
            gfx::icon("music", 20, 20, 2);
        }
        int x0 = 68, x1 = 125;
        if (err.length()) {
            gfx::text(x0, 20, "Spotify", BRIGHT);
            gfx::textBox(x0, x1, 34, err, MID, 1, 'l', now, enteredAt);
            return;
        }
        if (!t.active) {
            gfx::text(x0, 26, "Nothing", MID);
            gfx::text(x0, 38, "playing", MID);
            return;
        }
        if (t.id != shownId_) {  // restart scrolling for a new track
            shownId_ = t.id;
            trackSince_ = now;
        }
        uint32_t since = max(enteredAt, trackSince_);
        gfx::textBox(x0, x1, 8, t.title, BRIGHT, 1, 'l', now, since);
        gfx::textBox(x0, x1, 20, t.artist, MID, 1, 'l', now, since);
        gfx::textBox(x0, x1, 32, t.album, DIM, 1, 'l', now, since);

        uint32_t pos = t.progressMs + (t.playing ? now - t.fetchedAt : 0);
        if (t.durationMs) pos = min(pos, t.durationMs);
        gfx::bar(x0, 45, x1 - x0 + 1, 2, t.durationMs ? (float)pos / t.durationMs : 0, t.playing ? GREEN : DIM, FAINT);
        if (t.playing) {
            gfx::text(x0, 56, mmss(pos), DIM);
            gfx::textRight(x1 + 1, 56, mmss(t.durationMs), DIM);
        } else {
            gfx::text(x0, 56, "Paused", DIM);
        }
    }

    bool wantsInterrupt() override { return changed_; }
    void interruptShown() override { changed_ = false; }

    String describe() override {
        if (!connected()) return name + ": not connected";
        std::lock_guard<std::mutex> g(lock_);
        if (error_.length()) return name + ": " + error_;
        if (!track_.active) return name + ": nothing playing";
        return name + ": " + track_.title + " - " + track_.artist + (track_.playing ? "" : " (paused)");
    }

private:
    String clientId_, clientSecret_, refreshToken_, accessToken_;
    uint32_t tokenExpires_ = 0;
    bool onlyPlaying_ = true, interruptOnChange_ = false;
    std::atomic<bool> changed_{false};

    std::mutex lock_;
    Track track_;
    String error_;
    uint16_t *art_ = nullptr;      // ART x ART, guarded by lock_
    uint16_t *artNext_ = nullptr;  // decoded off-lock, then swapped in
    String artUrl_;

    // Display loop only.
    String shownId_;
    uint32_t trackSince_ = 0;

    void setError(const String &e) {
        std::lock_guard<std::mutex> g(lock_);
        error_ = e;
    }

    static const JsonDocument &filter() {
        static JsonDocument f;
        if (f.isNull()) {
            f["is_playing"] = true;
            f["progress_ms"] = true;
            f["currently_playing_type"] = true;
            JsonObject item = f["item"].to<JsonObject>();
            item["id"] = true;
            item["name"] = true;
            item["duration_ms"] = true;
            item["artists"][0]["name"] = true;
            item["album"]["name"] = true;
            item["album"]["images"][0]["url"] = true;
            item["album"]["images"][0]["width"] = true;
            item["show"]["name"] = true;
            item["show"]["publisher"] = true;
            item["images"][0]["url"] = true;
            item["images"][0]["width"] = true;
        }
        return f;
    }

    // The smallest image at least ART pixels wide (Spotify lists 640, 300, 64).
    static String pickImage(JsonArrayConst images) {
        String best;
        int bestW = 100000;
        for (JsonObjectConst im : images) {
            int w = im["width"] | 0;
            if (w >= ART && w < bestW) {
                bestW = w;
                best = im["url"] | "";
            }
        }
        if (!best.length() && images.size()) best = images[images.size() - 1]["url"] | "";
        return best;
    }

    static void parse(JsonDocument &doc, Track &t) {
        JsonObjectConst item = doc["item"];
        if (item.isNull()) return;
        t.active = true;
        t.playing = doc["is_playing"] | false;
        t.progressMs = doc["progress_ms"] | 0;
        t.id = item["id"] | "";
        t.title = item["name"] | "";
        t.durationMs = item["duration_ms"] | 0;
        if (String(doc["currently_playing_type"] | "") == "episode") {
            t.artist = item["show"]["name"] | "";
            t.album = item["show"]["publisher"] | "";
            t.artUrl = pickImage(item["images"]);
        } else {
            String artists;
            for (JsonObjectConst a : item["artists"].as<JsonArrayConst>()) {
                if (artists.length()) artists += ", ";
                artists += a["name"] | "";
            }
            t.artist = artists;
            t.album = item["album"]["name"] | "";
            t.artUrl = pickImage(item["album"]["images"]);
        }
    }

    bool refresh() {
        net::Request r;
        r.url = "https://accounts.spotify.com/api/token";
        r.method = "POST";
        r.contentType = "application/x-www-form-urlencoded";
        r.body = "grant_type=refresh_token&refresh_token=" + refreshToken_;
        r.headers.push_back({"Authorization", "Basic " + base64::encode(clientId_ + ":" + clientSecret_)});
        JsonDocument doc;
        int code;
        if (!net::requestJson(r, nullptr, doc, code)) {
            Serial.printf("spotify: token refresh failed (%d)\n", code);
            setError(code == 400 || code == 401 ? "Sign-in expired: reconnect at soko.local" : "Spotify unreachable");
            return false;
        }
        accessToken_ = doc["access_token"] | "";
        tokenExpires_ = millis() + ((doc["expires_in"] | 3600) - 60) * 1000UL;
        String rotated = doc["refresh_token"] | "";
        if (rotated.length() && rotated != refreshToken_) {
            refreshToken_ = rotated;
            config::setAppOption(id, "refreshToken", rotated);  // rebuilds the apps; fine
        }
        return accessToken_.length() > 0;
    }

    void loadArt(const String &url) {
        uint8_t *jpeg = (uint8_t *)ps_malloc(MAX_JPEG);
        if (!jpeg) return;
        net::Request r;
        r.url = url;
        size_t len;
        int code;
        bool ok = net::requestBytes(r, jpeg, MAX_JPEG, len, code);
        if (ok) ok = decode(jpeg, len);
        free(jpeg);
        if (!ok) {
            Serial.printf("spotify: album art failed (%d)\n", code);
            return;
        }
        std::lock_guard<std::mutex> g(lock_);
        std::swap(art_, artNext_);
        artUrl_ = url;
    }

    // JPEG -> ART x ART RGB565 in artNext_, using the decoder's 1/2, 1/4 or
    // 1/8 scaling to get close, then nearest-neighbour for the rest.
    bool decode(uint8_t *jpeg, size_t len) {
        std::unique_ptr<JPEGDEC> dec(new JPEGDEC());
        if (!dec->openRAM(jpeg, len, jpegDraw)) return false;
        int w = dec->getWidth(), h = dec->getHeight();
        int scale = 0, div = 1;
        if (w >= ART * 8 && h >= ART * 8) scale = JPEG_SCALE_EIGHTH, div = 8;
        else if (w >= ART * 4 && h >= ART * 4) scale = JPEG_SCALE_QUARTER, div = 4;
        else if (w >= ART * 2 && h >= ART * 2) scale = JPEG_SCALE_HALF, div = 2;
        Decode d;
        d.w = (w + div - 1) / div;
        d.h = (h + div - 1) / div;
        d.px = (uint16_t *)ps_malloc(d.w * d.h * 2);
        if (!d.px) return false;
        memset(d.px, 0, d.w * d.h * 2);
        dec->setPixelType(RGB565_LITTLE_ENDIAN);
        decodeTarget = &d;
        bool ok = dec->decode(0, 0, scale) == 1;
        decodeTarget = nullptr;
        dec->close();
        if (ok) {
            if (!artNext_) artNext_ = (uint16_t *)ps_malloc(ART * ART * 2);
            if (!artNext_) ok = false;
        }
        if (ok) {
            for (int y = 0; y < ART; y++)
                for (int x = 0; x < ART; x++) artNext_[y * ART + x] = d.px[(y * d.h / ART) * d.w + x * d.w / ART];
        }
        free(d.px);
        return ok;
    }
};

}  // namespace

std::unique_ptr<App> makeSpotifyApp() { return std::unique_ptr<App>(new SpotifyApp()); }
