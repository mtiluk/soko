// Text: your own message. Lines that don't fit scroll; {{time}} and
// friends are filled in live.
#include "../gfx.h"
#include "../textutil.h"
#include "all.h"

namespace {

class TextApp : public App {
public:
    void configure(JsonObjectConst o) override {
        text_ = o["text"] | "Hello!";
        colour_ = gfx::parseColour(o["colour"] | "#E0E0E0", 0xE0E0E0);
        size_ = constrain(o["size"] | 2, 1, 4);
        String a = o["align"] | "center";
        align_ = a == "left" ? 'l' : a == "right" ? 'r' : 'c';
        speed_ = constrain(o["speed"] | 25, 5, 200);
        icon_ = o["icon"] | "";
        background_ = gfx::parseColour(o["background"] | "#000000", 0);
    }

    void draw(uint32_t now) override {
        if (background_) gfx::fillRect(0, 0, gfx::W, gfx::H, background_);
        int x0 = 2, x1 = gfx::W - 3;
        if (icon_.length() && gfx::icon(icon_, 2, (gfx::H - 24) / 2, 2)) x0 = 30;

        String body = tmpl::expand(text_, JsonVariantConst());
        // Split on new lines; as many as fit at this size, centred vertically.
        String lines[8];
        int n = 0, start = 0;
        while (n < 8) {
            int nl = body.indexOf('\n', start);
            lines[n++] = body.substring(start, nl < 0 ? body.length() : nl);
            if (nl < 0) break;
            start = nl + 1;
        }
        int pitch = gfx::lineHeight(size_) + size_;
        int maxLines = max(1, (gfx::H + size_) / pitch);
        n = min(n, maxLines);
        int top = gfx::H / 2 - (n * pitch - size_) / 2 + gfx::lineHeight(size_) / 2;
        for (int i = 0; i < n; i++) {
            gfx::textBox(x0, x1, top + i * pitch, lines[i], colour_, size_, align_, now, enteredAt, speed_);
        }
    }

    String describe() override {
        String t = text_;
        t.replace("\n", " ");
        return name + ": " + t;
    }

private:
    String text_, icon_;
    uint32_t colour_ = 0xE0E0E0, background_ = 0;
    int size_ = 2, speed_ = 25;
    char align_ = 'c';
};

}  // namespace

std::unique_ptr<App> makeTextApp() { return std::unique_ptr<App>(new TextApp()); }
