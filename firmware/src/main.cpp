// soko: a customisable display for HUB75 LED panels. Flights, clock,
// weather, Spotify, images, your own data and notifications, set up from a
// web panel at http://soko.local.
//
// Core 1 (this loop): panel drawing, web panel, OTA.
// Core 0 (worker task): network requests for every app.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "console.h"
#include "display.h"
#include "logos.h"
#include "net.h"
#include "ota.h"
#include "settings.h"
#include "state.h"
#include "version.h"
#include "web.h"
#include "worker.h"

static const uint32_t WATCHDOG_MS = 60000;
static const uint32_t WIFI_CONNECT_MS = 30000;
// If Wi-Fi failed at boot, keep the setup hotspot up this long, then restart
// and try again (unless someone is connected to it).
static const uint32_t SETUP_RETRY_MS = 5UL * 60 * 1000;

static Settings settings;
static bool setupMode = false;
static bool retryAfterSetup = false;
static uint32_t setupStarted = 0;

static void startSetup(const char *title, const char *line1) {
    setupMode = true;
    setupStarted = millis();
    String ip = net::startSetupAP();
    showMessage(title, line1, ip);
    display::renderNow();
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.printf("\nsoko %s (reset reason %d)\n", SOKO_VERSION, (int)esp_reset_reason());

    loadSettings(settings);
    // Mounts the filesystem too, formatting it on first boot, which can take
    // a while: done before the watchdog is armed.
    logos::begin();
    config::begin(settings);    // time zone, brightness, apps

    esp_task_wdt_config_t wdt = {.timeout_ms = WATCHDOG_MS, .idle_core_mask = 0, .trigger_panic = true};
    if (esp_task_wdt_reconfigure(&wdt) != ESP_OK) esp_task_wdt_init(&wdt);
    esp_task_wdt_add(nullptr);
    if (!display::begin(config::system().brightness)) Serial.println("main: no panel, carrying on without it");
    showLoading();
    display::renderNow();

    if (!settings.ssid.length()) {
        startSetup("Setup: join Wi-Fi", "soko-setup, then open");
    } else if (!net::connect(settings, WIFI_CONNECT_MS)) {
        Serial.println("main: wifi failed, starting setup hotspot");
        retryAfterSetup = true;
        startSetup("Wi-Fi failed", "Join soko-setup to fix");
    }

    web::begin(settings, setupMode);
    if (setupMode) return;

    ota::begin(settings);
    showMessage("Connected", "Settings: soko.local", WiFi.localIP().toString(), 4000);
    workerStart();
}

void loop() {
    esp_task_wdt_reset();
    console::loop(settings);
    net::loop();
    web::loop();
    if (!setupMode) ota::loop();
    display::frame();

    if (setupMode && retryAfterSetup && millis() - setupStarted > SETUP_RETRY_MS &&
        WiFi.softAPgetStationNum() == 0) {
        Serial.println("main: retrying wifi");
        ESP.restart();
    }
    delay(2);
}
