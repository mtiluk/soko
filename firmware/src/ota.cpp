#include "ota.h"

#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <esp_task_wdt.h>

#include "display.h"
#include "state.h"
#include "version.h"

namespace ota {

void begin(const Settings &s) {
    ArduinoOTA.setHostname(SOKO_HOSTNAME);  // also starts mDNS as soko.local
    if (s.adminPassword.length()) ArduinoOTA.setPassword(s.adminPassword.c_str());

    ArduinoOTA.onStart([] {
        bool fs = ArduinoOTA.getCommand() == U_SPIFFS;
        if (fs) LittleFS.end();
        Serial.printf("ota: start (%s)\n", fs ? "logos" : "firmware");
        showMessage("Updating...", fs ? "Logos" : "Firmware", "Do not unplug");
        display::renderNow();  // the loop is blocked until OTA ends
    });
    ArduinoOTA.onProgress([](unsigned int, unsigned int) { esp_task_wdt_reset(); });
    ArduinoOTA.onEnd([] { Serial.println("ota: done, restarting"); });
    ArduinoOTA.onError([](ota_error_t err) {
        Serial.printf("ota: error %u\n", err);
        showMessage("Update failed", "Error " + String(err), "", 10000);
    });
    ArduinoOTA.begin();
    MDNS.addService("http", "tcp", 80);
    Serial.printf("ota: ready at %s.local\n", SOKO_HOSTNAME);
}

void loop() { ArduinoOTA.handle(); }

}  // namespace ota
