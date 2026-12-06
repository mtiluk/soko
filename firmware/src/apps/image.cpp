// Image: a picture or animated GIF uploaded in the web panel (stored in
// /img on the board). Stills are converted to .sim (raw RGB565) by the
// browser; GIFs are stored as they are and decoded here, frame by frame.
#include <AnimatedGIF.h>
#include <LittleFS.h>

#include "../gfx.h"
#include "all.h"

namespace {

const int MAX_GIF_SIDE = 256;

// --- AnimatedGIF file and memory callbacks ---------------------------------

void *gifOpen(const char *name, int32_t *size) {
    File *f = new File(LittleFS.open(name, "r"));
    if (!*f) {
        delete f;
        return nullptr;
    }
    *size = f->size();
    return f;
}

void gifClose(void *handle) {
    File *f = (File *)handle;
    if (f) {
        f->close();
        delete f;
    }
}

int32_t gifRead(GIFFILE *g, uint8_t *buf, int32_t len) {
    File *f = (File *)g->fHandle;
    int32_t n = min(len, g->iSize - g->iPos);
    if (n <= 0) return 0;
    n = f->read(buf, n);
    g->iPos = f->position();
    return n;
}

int32_t gifSeek(GIFFILE *g, int32_t pos) {
    File *f = (File *)g->fHandle;
    f->seek(pos);
    g->iPos = f->position();
    return g->iPos;
}

void *gifAlloc(uint32_t size) { return ps_malloc(size); }
void gifFree(void *p) { free(p); }

struct Frame {
    uint16_t *px = nullptr;
    int w = 0, h = 0;
};

// Cooked mode hands over finished RGB565 lines; copy them into our frame.
void gifDraw(GIFDRAW *d) {
    Frame *f = (Frame *)d->pUser;
    int y = d->iY + d->y;
    if (y < 0 || y >= f->h) return;
    const uint16_t *src = (const uint16_t *)d->pPixels;
    for (int x = 0; x < d->iWidth; x++) {
        int tx = d->iX + x;
        if (tx >= 0 && tx < f->w) f->px[y * f->w + tx] = src[x];
    }
}

class ImageApp : public App {
public:
    ~ImageApp() override { closeAll(); }

    void configure(JsonObjectConst o) override {
        file_ = o["file"] | "";
        if (file_.length() && !file_.startsWith("/")) file_ = "/img/" + file_;
        background_ = gfx::parseColour(o["background"] | "#000000", 0);
        caption_ = o["caption"] | "";
        captionColour_ = gfx::parseColour(o["captionColour"] | "#E0E0E0", 0xE0E0E0);
    }

    // Checked at most every few seconds: the playlist asks every frame.
    bool ready() override {
        uint32_t now = millis();
        if (!checkedAt_ || now - checkedAt_ > 5000) {
            checkedAt_ = now ? now : 1;
            exists_ = file_.length() && LittleFS.exists(file_);
        }
        return exists_;
    }

    void enter(uint32_t now) override {
        App::enter(now);
        closeAll();
        open();
    }

    void draw(uint32_t now) override {
        if (background_) gfx::fillRect(0, 0, gfx::W, gfx::H, background_);
        if (!frame_.px) {
            gfx::textCenter(64, 28, "Can't show", 0x808080);
            gfx::textCenter(64, 40, gfx::fit(file_.substring(5), 120), 0x606060);
            return;
        }
        if (gif_ && (int32_t)(now - nextFrame_) >= 0) {
            int delayMs = 100;
            int r = gif_->playFrame(false, &delayMs, &frame_);
            if (r == 0) gif_->reset();  // loop
            if (r < 0) {
                Serial.printf("image: GIF error %d in %s\n", gif_->getLastError(), file_.c_str());
                closeGif();
            }
            nextFrame_ = now + max(delayMs, 20);
        }
        int boxH = caption_.length() ? gfx::H - 10 : gfx::H;
        gfx::bitmapFit(frame_.px, frame_.w, frame_.h, 0, 0, gfx::W, boxH);
        if (caption_.length()) gfx::textBox(2, gfx::W - 3, gfx::H - 5, caption_, captionColour_, 1, 'c', now, enteredAt);
    }

    String describe() override { return name + ": " + file_.substring(5); }

private:
    String file_, caption_;
    uint32_t background_ = 0, captionColour_ = 0xE0E0E0;
    AnimatedGIF *gif_ = nullptr;
    Frame frame_;
    uint32_t nextFrame_ = 0, checkedAt_ = 0;
    bool exists_ = false;

    void open() {
        if (file_.endsWith(".gif") || file_.endsWith(".GIF")) openGif();
        else openSim();
    }

    void openSim() {
        File f = LittleFS.open(file_, "r");
        if (!f) return;
        uint8_t head[8];
        if (f.read(head, 8) != 8 || memcmp(head, "SIMG", 4)) return;
        int w = head[4] | (head[5] << 8), h = head[6] | (head[7] << 8);
        if (w <= 0 || h <= 0 || w > 512 || h > 512) return;
        uint16_t *px = (uint16_t *)ps_malloc(w * h * 2);
        if (!px) return;
        if (f.read((uint8_t *)px, w * h * 2) != (size_t)(w * h * 2)) {
            free(px);
            return;
        }
        frame_ = {px, w, h};
    }

    void openGif() {
        gif_ = new AnimatedGIF();
        gif_->begin(GIF_PALETTE_RGB565_LE);
        if (!gif_->open(file_.c_str(), gifOpen, gifClose, gifRead, gifSeek, gifDraw)) {
            Serial.printf("image: can't open %s (%d)\n", file_.c_str(), gif_->getLastError());
            closeGif();
            return;
        }
        int w = gif_->getCanvasWidth(), h = gif_->getCanvasHeight();
        if (w <= 0 || h <= 0 || w > MAX_GIF_SIDE || h > MAX_GIF_SIDE) {
            Serial.printf("image: %s is %dx%d; GIFs can be at most %d px a side\n", file_.c_str(), w, h, MAX_GIF_SIDE);
            closeGif();
            return;
        }
        gif_->setDrawType(GIF_DRAW_COOKED);
        if (gif_->allocFrameBuf(gifAlloc) != GIF_SUCCESS) {
            closeGif();
            return;
        }
        frame_.w = w;
        frame_.h = h;
        frame_.px = (uint16_t *)ps_calloc(w * h, 2);
        if (!frame_.px) closeGif();
        nextFrame_ = 0;
    }

    void closeGif() {
        if (!gif_) return;
        gif_->close();
        gif_->freeFrameBuf(gifFree);
        delete gif_;
        gif_ = nullptr;
    }

    void closeAll() {
        closeGif();
        free(frame_.px);
        frame_ = Frame();
    }
};

}  // namespace

std::unique_ptr<App> makeImageApp() { return std::unique_ptr<App>(new ImageApp()); }
