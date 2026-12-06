#include "web.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <base64.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "display.h"
#include "gfx.h"
#include "logos.h"
#include "net.h"
#include "notify.h"
#include "playlist.h"
#include "state.h"
#include "textutil.h"
#include "version.h"
#include "web_page.h"
#include "font_inter.h"

namespace web {

static WebServer server(80);
static Settings cfg;
static bool setup = false;
static uint32_t restartAt = 0;

static const char *IMG_DIR = "/img";
static const size_t FETCH_MAX = 24 * 1024;

// --- helpers ---------------------------------------------------------------

static bool authed() {
    if (!cfg.adminPassword.length()) return true;
    if (server.authenticate("admin", cfg.adminPassword.c_str())) return true;
    server.requestAuthentication(BASIC_AUTH, "soko");
    return false;
}

static void sendJson(int code, const JsonDocument &doc) {
    String body;
    serializeJson(doc, body);
    server.send(code, "application/json", body);
}

static void sendOk() { server.send(200, "application/json", "{\"ok\":true}"); }

static void sendError(const String &error, int code = 400) {
    JsonDocument doc;
    doc["ok"] = false;
    doc["error"] = error;
    sendJson(code, doc);
}

static String body() { return server.arg("plain"); }

static String urlEncode(const String &in) {
    String out;
    char buf[4];
    for (size_t i = 0; i < in.length(); i++) {
        char c = in[i];
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += c;
        } else {
            snprintf(buf, sizeof buf, "%%%02X", (uint8_t)c);
            out += buf;
        }
    }
    return out;
}

// Keep upload names to plain characters so paths stay simple.
static String cleanName(const String &in) {
    String out;
    int cut = max(in.lastIndexOf('/'), in.lastIndexOf('\\'));
    String base = in.substring(cut + 1);
    for (size_t i = 0; i < base.length(); i++) {
        char c = base[i];
        if (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_') out += c;
        else if (c == ' ') out += '_';
    }
    if (out.length() > 40) out = out.substring(out.length() - 40);
    return out;
}

static String describeScreen() {
    OverlayState o = overlay();
    if (o.kind == Overlay::Loading) return "Starting up";
    if (o.kind == Overlay::Message) return o.title + (o.line1.length() ? ": " + o.line1 : String());
    String n = notify::describe();
    if (n.length()) return n;
    return playlist::describe();
}

// --- status and settings ---------------------------------------------------

static void handleStatus() {
    if (!authed()) return;
    JsonDocument doc;
    doc["version"] = SOKO_VERSION;
    doc["setup"] = setup;
    doc["showing"] = describeScreen();
    doc["current"] = playlist::currentId();
    doc["ssid"] = WiFi.SSID();
    doc["rssi"] = WiFi.RSSI();
    doc["ip"] = setup ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    doc["uptime"] = millis() / 1000;
    doc["heap"] = ESP.getFreeHeap();
    doc["psram"] = ESP.getFreePsram();
    doc["heapTotal"] = ESP.getHeapSize();
    doc["psramTotal"] = ESP.getPsramSize();
    doc["logos"] = logos::count();
    doc["fsUsed"] = LittleFS.usedBytes();
    doc["fsTotal"] = LittleFS.totalBytes();
    doc["time"] = timeutil::valid() ? timeutil::format("%a %d %b %H:%M") : String("");
    doc["brightness"] = display::brightness();
    doc["notifications"] = notify::queued();
    sendJson(200, doc);
}

static void handleGetConfig() {
    if (!authed()) return;
    server.send(200, "application/json", config::redacted());
}

static void handlePostConfig() {
    if (!authed()) return;
    String err = config::save(body());
    if (err.length()) return sendError(err);
    sendOk();
}

static void handleGetWifi() {
    if (!authed()) return;
    JsonDocument doc;
    doc["ssid"] = cfg.ssid;
    doc["passwordSet"] = cfg.password.length() > 0;  // never send the passwords back
    doc["adminSet"] = cfg.adminPassword.length() > 0;
    sendJson(200, doc);
}

static void handlePostWifi() {
    if (!authed()) return;
    Settings next = cfg;
    next.ssid = server.arg("ssid");
    next.ssid.trim();
    if (server.arg("password").length()) next.password = server.arg("password");
    if (server.arg("admin").length()) next.adminPassword = server.arg("admin");
    if (server.arg("clearAdmin") == "1") next.adminPassword = "";
    if (!next.ssid.length()) return sendError("Wi-Fi network is required.");
    saveSettings(next);
    cfg = next;
    sendOk();
    showMessage("Settings saved", "Restarting...");
    restartAt = millis() + 1000;
}

// --- notifications and playlist control ------------------------------------

static void handleNotify() {
    if (!authed()) return;
    JsonDocument doc;
    String b = body();
    bool json = b.length() && !deserializeJson(doc, b) && doc.is<JsonObject>();
    auto field = [&](const char *k) -> String {
        if (!json) return server.arg(k);
        JsonVariant v = doc[k];
        if (v.isNull()) return String();
        if (v.is<const char *>()) return String(v.as<const char *>());
        String s;
        serializeJson(v, s);
        return s;
    };
    notify::Note n;
    n.text = field("text");
    if (!n.text.length()) n.text = field("message");
    n.title = field("title");
    n.icon = field("icon");
    String colour = field("colour");
    if (!colour.length()) colour = field("color");
    n.colour = gfx::parseColour(colour, 0xE0E0E0);
    String d = field("duration");
    if (d.length()) n.durationMs = (uint32_t)(d.toFloat() * 1000);
    String err = notify::push(n);
    if (err.length()) return sendError(err);
    sendOk();
}

static void handleShow() {
    if (!authed()) return;
    if (!playlist::showNow(server.arg("id"))) return sendError("No app with that id", 404);
    sendOk();
}

// --- files -----------------------------------------------------------------

static void handleListFiles() {
    if (!authed()) return;
    JsonDocument doc;
    JsonArray files = doc["files"].to<JsonArray>();
    File dir = LittleFS.open(IMG_DIR);
    if (dir && dir.isDirectory()) {
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            JsonObject o = files.add<JsonObject>();
            o["name"] = String(f.name());
            o["size"] = f.size();
        }
    }
    doc["used"] = LittleFS.usedBytes();
    doc["total"] = LittleFS.totalBytes();
    sendJson(200, doc);
}

static File uploadFile;
static String uploadPath;
static bool uploadOk = false;
static String uploadError;

// Streams a multipart upload to `fixedPath`, or /img/<file name> if empty.
static void receiveFile(const String &fixedPath) {
    HTTPUpload &up = server.upload();
    esp_task_wdt_reset();
    if (up.status == UPLOAD_FILE_START) {
        uploadOk = false;
        uploadError = "";
        if (cfg.adminPassword.length() && !server.authenticate("admin", cfg.adminPassword.c_str())) {
            uploadError = "auth";
            return;
        }
        uploadPath = fixedPath;
        if (!uploadPath.length()) {
            String name = cleanName(up.filename);
            if (!name.length()) {
                uploadError = "Bad file name";
                return;
            }
            LittleFS.mkdir(IMG_DIR);
            uploadPath = String(IMG_DIR) + "/" + name;
        }
        uploadFile = LittleFS.open(uploadPath, "w");
        if (!uploadFile) uploadError = "Can't create " + uploadPath;
        Serial.printf("web: receiving %s\n", uploadPath.c_str());
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (uploadFile && uploadFile.write(up.buf, up.currentSize) != up.currentSize) {
            uploadError = "Storage full";
            uploadFile.close();
            LittleFS.remove(uploadPath);
        }
    } else if (up.status == UPLOAD_FILE_END) {
        if (uploadFile) {
            uploadFile.close();
            uploadOk = uploadError.length() == 0;
        }
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (uploadFile) {
            uploadFile.close();
            LittleFS.remove(uploadPath);
        }
        uploadError = "Upload interrupted";
    }
}

static void finishUpload(bool restart) {
    if (uploadError == "auth") {
        authed();
        return;
    }
    if (!uploadOk) return sendError(uploadError.length() ? uploadError : String("Upload failed"));
    sendOk();
    if (restart) {
        showMessage("Logos updated", "Restarting...");
        restartAt = millis() + 1000;
    }
}

static void handleDeleteFile() {
    if (!authed()) return;
    String name = cleanName(server.arg("name"));
    String path = String(IMG_DIR) + "/" + name;
    if (!name.length() || !LittleFS.exists(path)) return sendError("No such file", 404);
    LittleFS.remove(path);
    sendOk();
}

static void handleImage() {
    if (!authed()) return;
    String name = cleanName(server.uri().substring(5));  // after "/img/"
    File f = LittleFS.open(String(IMG_DIR) + "/" + name, "r");
    if (!f) return server.send(404, "text/plain", "Not found");
    server.streamFile(f, name.endsWith(".gif") ? "image/gif" : "application/octet-stream");
    f.close();
}

// --- layout builder and Spotify --------------------------------------------

// One stored (unmasked) option of an app.
static String storedOption(const String &appId, const char *key) {
    JsonDocument doc;
    deserializeJson(doc, config::raw());
    for (JsonObject a : doc["apps"].as<JsonArray>()) {
        if (String(a["id"] | "") == appId) return a["options"][key] | "";
    }
    return "";
}

static void handleFetch() {
    if (!authed()) return;
    JsonDocument in;
    if (deserializeJson(in, body())) return sendError("Bad request");
    net::Request r;
    r.url = in["url"] | "";
    if (!r.url.startsWith("http://") && !r.url.startsWith("https://")) {
        return sendError("The address must start with http:// or https://");
    }
    String hn = in["headerName"] | "", hv = in["headerValue"] | "";
    if (hv == "********") hv = storedOption(in["id"] | "", "headerValue");
    if (hn.length()) r.headers.push_back({hn, hv});
    r.headers.push_back({"Accept", "application/json"});
    String text;
    int code;
    net::requestText(r, text, FETCH_MAX, code);
    JsonDocument out;
    out["ok"] = code == 200;
    out["status"] = code;
    out["body"] = text;
    out["truncated"] = text.length() >= FETCH_MAX;
    sendJson(200, out);
}

// Exchange the code from Spotify's sign-in page for a refresh token.
static void handleSpotify() {
    if (!authed()) return;
    JsonDocument in;
    if (deserializeJson(in, body())) return sendError("Bad request");
    String id = in["id"] | "", clientId = in["clientId"] | "", secret = in["clientSecret"] | "";
    String code = in["code"] | "", redirect = in["redirect"] | "";
    if (secret == "********") secret = storedOption(id, "clientSecret");
    if (!clientId.length() || !secret.length()) return sendError("Enter the client ID and secret first");
    if (!code.length()) return sendError("No code found in that address");

    net::Request r;
    r.url = "https://accounts.spotify.com/api/token";
    r.method = "POST";
    r.contentType = "application/x-www-form-urlencoded";
    r.body = "grant_type=authorization_code&code=" + urlEncode(code) + "&redirect_uri=" + urlEncode(redirect);
    r.headers.push_back({"Authorization", "Basic " + base64::encode(clientId + ":" + secret)});
    JsonDocument doc;
    int status;
    net::requestJson(r, nullptr, doc, status);
    String token = doc["refresh_token"] | "";
    if (!token.length()) {
        String why = doc["error_description"] | "";
        if (!why.length()) why = doc["error"] | "no answer";
        return sendError("Spotify said: " + why + " (" + String(status) + ")");
    }
    String err = config::setAppOption(id, "clientId", clientId);
    if (!err.length()) err = config::setAppOption(id, "clientSecret", secret);
    if (!err.length()) err = config::setAppOption(id, "refreshToken", token);
    if (err.length()) return sendError(err);
    sendOk();
}

// --- firmware --------------------------------------------------------------

static bool fwAllowed = false;

static void handleFirmwareDone() {
    if (!fwAllowed) {
        authed();
        return;
    }
    bool ok = !Update.hasError();
    server.send(ok ? 200 : 500, "text/plain", ok ? "OK" : Update.errorString());
    if (ok) restartAt = millis() + 1000;
    else showMessage("Update failed", Update.errorString(), "", 10000);
}

static void handleFirmwareChunk() {
    HTTPUpload &up = server.upload();
    esp_task_wdt_reset();
    if (up.status == UPLOAD_FILE_START) {
        fwAllowed = !cfg.adminPassword.length() || server.authenticate("admin", cfg.adminPassword.c_str());
        if (!fwAllowed) return;
        Serial.printf("web: receiving firmware %s\n", up.filename.c_str());
        showMessage("Updating...", "Firmware", "Do not unplug");
        display::renderNow();  // the loop is busy until the upload ends
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Update.printError(Serial);
    } else if (!fwAllowed) {
        return;
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_END) {
        if (Update.end(true)) Serial.printf("web: update ok, %u bytes\n", up.totalSize);
        else Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        clearOverlay();
    }
}

// --- routing ---------------------------------------------------------------

static void handleNotFound() {
    if (server.uri().startsWith("/img/") && server.method() == HTTP_GET) return handleImage();
    if (setup) {
        // Captive portal: send phones' connectivity checks to the setup page.
        server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
        server.send(302, "text/plain", "");
        return;
    }
    server.send(404, "text/plain", "Not found");
}

void begin(const Settings &s, bool setupMode) {
    cfg = s;
    setup = setupMode;
    const char *headers[] = {"Authorization"};
    server.collectHeaders(headers, 1);
    server.on("/", HTTP_GET, [] {
        if (!authed()) return;
        server.sendHeader("Content-Encoding", "gzip");
        server.send_P(200, "text/html", (const char *)WEB_PAGE_GZ, WEB_PAGE_GZ_LEN);
    });
    // The page's font. No password needed: it's only a font, and browsers
    // fetch fonts without credentials. Cached for a year.
    server.on("/inter.woff2", HTTP_GET, [] {
        server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
        server.send_P(200, "font/woff2", (const char *)FONT_INTER, FONT_INTER_LEN);
    });
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/frame", HTTP_GET, [] {
        if (!authed()) return;
        const uint16_t *px = display::pixels();
        if (!px) return sendError("No display", 503);
        server.sendHeader("Cache-Control", "no-store");
        server.send_P(200, "application/octet-stream", (const char *)px, gfx::W * gfx::H * 2);
    });
    server.on("/api/config", HTTP_GET, handleGetConfig);
    server.on("/api/config", HTTP_POST, handlePostConfig);
    server.on("/api/wifi", HTTP_GET, handleGetWifi);
    server.on("/api/wifi", HTTP_POST, handlePostWifi);
    server.on("/api/notify", HTTP_POST, handleNotify);
    server.on("/api/show", HTTP_POST, handleShow);
    server.on("/api/next", HTTP_POST, [] {
        if (!authed()) return;
        playlist::next();
        sendOk();
    });
    server.on("/api/files", HTTP_GET, handleListFiles);
    server.on("/api/files", HTTP_POST, [] { finishUpload(false); }, [] { receiveFile(""); });
    server.on("/api/files/delete", HTTP_POST, handleDeleteFile);
    server.on("/api/logos", HTTP_POST, [] { finishUpload(true); }, [] { receiveFile("/logos.bin"); });
    server.on("/api/fetch", HTTP_POST, handleFetch);
    server.on("/api/spotify", HTTP_POST, handleSpotify);
    server.on("/api/restart", HTTP_POST, [] {
        if (!authed()) return;
        sendOk();
        restartAt = millis() + 500;
    });
    server.on("/update", HTTP_POST, handleFirmwareDone, handleFirmwareChunk);
    server.onNotFound(handleNotFound);
    server.begin();
    Serial.println("web: listening on port 80");
}

void loop() {
    server.handleClient();
    if (restartAt && (int32_t)(millis() - restartAt) >= 0) {
        Serial.println("web: restarting");
        delay(100);
        ESP.restart();
    }
}

}  // namespace web
