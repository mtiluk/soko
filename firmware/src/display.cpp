#include "display.h"

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "config.h"
#include "gfx.h"
#include "notify.h"
#include "playlist.h"
#include "state.h"
#include "textutil.h"

namespace display {

// MatrixPortal S3 HUB75 pins. Red and blue are swapped for this panel,
// matching the B1,G1,R1 / B2,G2,R2 order the CircuitPython version used.
static const HUB75_I2S_CFG::i2s_pins PINS = {
    /*r1*/ 40, /*g1*/ 41, /*b1*/ 42,
    /*r2*/ 37, /*g2*/ 39, /*b2*/ 38,
    /*a*/ 45, /*b*/ 36, /*c*/ 48, /*d*/ 35, /*e*/ 21,
    /*lat*/ 47, /*oe*/ 14, /*clk*/ 2};

static const uint32_t FRAME_MS = 25;  // ~40 fps: smooth scrolling and GIFs

static MatrixPanel_I2S_DMA *panel = nullptr;
static GFXcanvas16 *shown = nullptr;  // what the panel holds, to send only changes
static uint32_t lastFrame = 0, lastBrightnessCheck = 0;
static int level = -1;

static void present() {
    uint16_t *next = gfx::canvas->getBuffer(), *prev = shown->getBuffer();
    for (int y = 0; y < gfx::H; y++) {
        for (int x = 0; x < gfx::W; x++) {
            int i = y * gfx::W + x;
            if (next[i] != prev[i]) {
                panel->drawPixel(x, y, next[i]);
                prev[i] = next[i];
            }
        }
    }
}

static void drawMessage(const OverlayState &o) {
    gfx::text(4, 10, gfx::fit(o.title, 119), 0xE0E0E0);
    gfx::text(4, 30, gfx::fit(o.line1, 119), 0x808080);
    gfx::text(4, 44, gfx::fit(o.line2, 119), 0x606060);
}

static void draw(uint32_t now) {
    gfx::canvas->fillScreen(0);
    gfx::noClip();
    OverlayState o = overlay();
    if (o.kind == Overlay::Loading) gfx::loadingArt(now);
    else if (o.kind == Overlay::Message) drawMessage(o);
    else if (notify::active(now)) notify::draw(now);
    else playlist::frame(now);
    gfx::noClip();
}

static void updateBrightness() {
    config::System s = config::system();
    int want = s.brightness;
    int m = timeutil::minuteOfDay();
    if (s.night && m >= 0 && timeutil::inWindow(m, s.nightFrom, s.nightTo)) want = s.nightBrightness;
    if (want != level) {
        level = want;
        panel->setBrightness8(constrain(want, 0, 255));
    }
}

bool begin(int brightness) {
    gfx::canvas = new GFXcanvas16(gfx::W, gfx::H);
    shown = new GFXcanvas16(gfx::W, gfx::H);
    HUB75_I2S_CFG cfg(gfx::W, gfx::H, 1, PINS);
    cfg.clkphase = false;
    cfg.min_refresh_rate = 200;
    // Many high-resolution 128x64 panels use an FM6126A driver chip; if the
    // panel stays dark or shows garbage, uncomment:
    // cfg.driver = HUB75_I2S_CFG::FM6126A;
    panel = new MatrixPanel_I2S_DMA(cfg);
    if (!panel->begin()) {
        Serial.println("display: panel begin() failed");
        delete panel;
        panel = nullptr;
        return false;
    }
    level = brightness;
    panel->setBrightness8(constrain(brightness, 1, 255));
    panel->clearScreen();
    shown->fillScreen(0);
    return true;
}

void frame() {
    uint32_t now = millis();
    if (now - lastFrame < FRAME_MS) return;
    lastFrame = now;
    if (!panel) {
        // Still run the playlist so apps behave the same without a panel.
        if (gfx::canvas) draw(now);
        return;
    }
    if (now - lastBrightnessCheck > 1000) {
        lastBrightnessCheck = now;
        updateBrightness();
    }
    draw(now);
    if (level == 0) gfx::canvas->fillScreen(0);  // night mode "off"
    present();
}

void renderNow() {
    if (!panel) return;
    draw(millis());
    present();
}

int brightness() { return level; }

const uint16_t *pixels() {
    if (panel) return shown->getBuffer();
    return gfx::canvas ? gfx::canvas->getBuffer() : nullptr;
}

}  // namespace display
