#include "net.h"

#include <DNSServer.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "version.h"

namespace net {

static const char *USER_AGENT = "soko/" SOKO_VERSION " (+https://github.com/mtiluk/soko)";

static bool apActive = false;
static DNSServer dns;
static volatile uint32_t successAt = 0, attemptAt = 0;

bool connect(const Settings &s, uint32_t timeoutMs) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(SOKO_HOSTNAME);
    WiFi.setAutoReconnect(true);
    WiFi.begin(s.ssid.c_str(), s.password.c_str());
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
        esp_task_wdt_reset();
        delay(250);
    }
    if (WiFi.status() != WL_CONNECTED) return false;
    Serial.printf("net: connected as %s\n", WiFi.localIP().toString().c_str());
    configTzTime(config::system().tz.c_str(), "pool.ntp.org", "time.google.com");
    successAt = millis();
    return true;
}

String startSetupAP() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP("soko-setup");
    delay(100);
    IPAddress ip = WiFi.softAPIP();
    dns.start(53, "*", ip);  // send every lookup to us, so phones open the setup page
    apActive = true;
    Serial.printf("net: setup hotspot 'soko-setup' at %s\n", ip.toString().c_str());
    return ip.toString();
}

bool setupAPActive() { return apActive; }

void loop() {
    if (apActive) dns.processNextRequest();
}

bool online() { return WiFi.status() == WL_CONNECTED; }
uint32_t lastSuccess() { return successAt; }
uint32_t lastAttempt() { return attemptAt; }

// One request: picks plain or TLS by the URL, sends, and leaves the response
// ready to read. Certificates aren't checked: the board has no CA bundle, and
// apps only read data (Spotify tokens are the exception; see spotify.cpp).
class Session {
public:
    HTTPClient http;

    int start(const Request &r) {
        attemptAt = millis();
        if (!online()) return HTTPC_ERROR_NOT_CONNECTED;
        bool tls = r.url.startsWith("https://");
        if (tls) secure_.setInsecure();
        WiFiClient &client = tls ? (WiFiClient &)secure_ : plain_;
        http.useHTTP10(!r.http11);  // 1.0: no chunked encoding, so the stream parses directly
        if (r.http11) {
            static const char *keep[] = {"Transfer-Encoding"};
            http.collectHeaders(keep, 1);
        }
        http.setConnectTimeout(r.timeoutMs);
        http.setTimeout(r.timeoutMs);
        http.setUserAgent(USER_AGENT);
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        if (!http.begin(client, r.url)) return HTTPC_ERROR_CONNECTION_REFUSED;
        if (r.user.length()) http.setAuthorization(r.user.c_str(), r.pass.c_str());
        for (auto &h : r.headers) http.addHeader(h.first, h.second);
        if (r.contentType.length()) http.addHeader("Content-Type", r.contentType);
        int code = http.sendRequest(r.method.c_str(), r.body);
        esp_task_wdt_reset();
        if (code > 0) successAt = millis();  // a server answered: the network is fine
        else Serial.printf("net: %s failed: %s\n", host(r.url).c_str(), http.errorToString(code).c_str());
        return code;
    }

    ~Session() { http.end(); }

private:
    WiFiClient plain_;
    WiFiClientSecure secure_;

    static String host(const String &url) {
        int a = url.indexOf("://");
        a = a < 0 ? 0 : a + 3;
        int b = url.indexOf('/', a);
        return url.substring(a, b < 0 ? url.length() : b);
    }
};

// Reads a chunked HTTP/1.1 body as plain bytes, for ArduinoJson.
class ChunkedReader {
public:
    explicit ChunkedReader(Stream &s) : s_(s) {}

    int read() {
        if (done_) return -1;
        if (left_ == 0 && !nextChunk()) return -1;
        int c = get();
        if (c >= 0 && --left_ == 0) {  // end of chunk: skip its CRLF
            get();
            get();
        }
        return c;
    }

    size_t readBytes(char *buf, size_t n) {
        size_t i = 0;
        for (; i < n; i++) {
            int c = read();
            if (c < 0) break;
            buf[i] = (char)c;
        }
        return i;
    }

private:
    Stream &s_;
    size_t left_ = 0;
    bool done_ = false;

    uint8_t buf_[512];
    size_t pos_ = 0, len_ = 0;

    // Next byte, read in blocks of what's already arrived; waits up to the
    // stream's timeout only when nothing has.
    int get() {
        if (pos_ == len_) {
            pos_ = len_ = 0;
            int avail = s_.available();
            if (avail > 0) len_ = s_.readBytes(buf_, min((size_t)avail, sizeof buf_));
            else len_ = s_.readBytes(buf_, 1);
            if (!len_) return -1;
        }
        return buf_[pos_++];
    }

    // "1a2f;ext\r\n": the size in hex, then the chunk. 0 ends the body.
    bool nextChunk() {
        size_t size = 0;
        bool digits = false, ext = false;
        for (;;) {
            int c = get();
            if (c < 0) break;
            if (c == '\n') break;
            if (ext || c == '\r') continue;
            if (c == ';') { ext = true; continue; }
            int v = isdigit(c) ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (v < 0) continue;
            size = size * 16 + v;
            digits = true;
        }
        if (!digits || size == 0) {
            done_ = true;
            return false;
        }
        left_ = size;
        return true;
    }
};

bool requestJson(const Request &r, const JsonDocument *filter, JsonDocument &doc, int &code) {
    Session s;
    code = s.start(r);
    if (code != 200) return false;
    DeserializationError err;
    if (r.http11 && s.http.header("Transfer-Encoding").equalsIgnoreCase("chunked")) {
        ChunkedReader body(s.http.getStream());
        err = filter ? deserializeJson(doc, body, DeserializationOption::Filter(*filter)) : deserializeJson(doc, body);
    } else {
        err = filter ? deserializeJson(doc, s.http.getStream(), DeserializationOption::Filter(*filter))
                     : deserializeJson(doc, s.http.getStream());
    }
    esp_task_wdt_reset();
    if (err) {
        Serial.printf("net: bad JSON (%s)\n", err.c_str());
        return false;
    }
    return true;
}

static size_t readBody(HTTPClient &http, uint8_t *buf, size_t max, bool &overflow) {
    WiFiClient *stream = http.getStreamPtr();
    int expected = http.getSize();  // -1 if unknown
    size_t len = 0;
    overflow = expected > 0 && (size_t)expected > max;
    uint32_t last = millis();
    while (len < max && (expected < 0 || (int)len < expected)) {
        size_t avail = stream->available();
        if (avail) {
            len += stream->readBytes(buf + len, min(avail, max - len));
            last = millis();
        } else if (!stream->connected() || millis() - last > 5000) {
            break;
        } else {
            delay(2);
        }
        esp_task_wdt_reset();
    }
    if (len == max && (expected < 0 || (int)len < expected) && stream->available()) overflow = true;
    return len;
}

bool requestBytes(const Request &r, uint8_t *buf, size_t max, size_t &len, int &code) {
    Session s;
    len = 0;
    code = s.start(r);
    if (code != 200) return false;
    bool overflow;
    len = readBody(s.http, buf, max, overflow);
    return !overflow && len > 0;
}

bool requestText(const Request &r, String &out, size_t max, int &code) {
    Session s;
    out = "";
    code = s.start(r);
    if (code <= 0) return false;
    std::unique_ptr<uint8_t[]> buf(new uint8_t[max + 1]);
    bool overflow;
    size_t len = readBody(s.http, buf.get(), max, overflow);
    buf[len] = 0;
    out = (const char *)buf.get();
    return true;
}

bool getJson(const String &url, const JsonDocument &filter, JsonDocument &doc, int &code) {
    Request r;
    r.url = url;
    r.headers.push_back({"Accept", "application/json"});
    r.http11 = true;
    return requestJson(r, &filter, doc, code);
}

}  // namespace net
