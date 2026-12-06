#include "worker.h"

#include <esp_task_wdt.h>

#include <map>

#include "app.h"
#include "net.h"

// Wi-Fi down this long: restart the board.
static const uint32_t OFFLINE_RESTART_MS = 5UL * 60 * 1000;
// Requests being made but none answered for this long: restart too.
static const uint32_t NO_ANSWER_RESTART_MS = 15UL * 60 * 1000;

static void workerTask(void *) {
    esp_task_wdt_add(nullptr);
    std::shared_ptr<AppList> list;
    std::map<App *, uint32_t> due;  // next update time per app
    bool wasOnline = true;
    uint32_t offlineSince = 0;

    for (;;) {
        esp_task_wdt_reset();
        uint32_t now = millis();

        std::shared_ptr<AppList> latest = apps::current();
        if (latest != list) {  // config changed: start every app afresh
            list = latest;
            due.clear();
        }

        if (!net::online()) {
            if (wasOnline) {
                Serial.println("worker: wifi lost, waiting for reconnect");
                wasOnline = false;
                offlineSince = now;
            } else if (now - offlineSince > OFFLINE_RESTART_MS) {
                Serial.println("worker: offline too long, restarting");
                ESP.restart();
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        if (!wasOnline) {
            Serial.println("worker: wifi back");
            wasOnline = true;
            due.clear();  // refresh everything straight away
        }

        for (auto &app : list->apps) {
            if (!app->enabled) continue;
            App *a = app.get();
            auto it = due.find(a);
            bool poked = a->refreshNow.exchange(false);
            if (!poked && it != due.end() && (int32_t)(millis() - it->second) < 0) continue;
            uint32_t wait = a->update();
            due[a] = millis() + max<uint32_t>(wait, 50);
            esp_task_wdt_reset();
            if (apps::current() != list) break;  // config changed mid-pass
        }

        uint32_t attempt = net::lastAttempt(), success = net::lastSuccess();
        if (now - attempt < 60000 && now - success > NO_ANSWER_RESTART_MS) {
            Serial.println("worker: no server has answered for 15 minutes, restarting");
            ESP.restart();
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void workerStart() {
    // Core 0, alongside Wi-Fi; the display and web server run on core 1.
    // A large stack: TLS and the album-art decoder both need room.
    xTaskCreatePinnedToCore(workerTask, "worker", 24576, nullptr, 1, nullptr, 0);
}
