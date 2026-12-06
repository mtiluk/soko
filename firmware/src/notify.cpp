#include "notify.h"

#include <deque>
#include <mutex>

#include "gfx.h"

namespace notify {

static const size_t MAX_QUEUED = 8;

static std::mutex lock;
static std::deque<Note> queue;
static bool showing = false;
static Note cur;
static uint32_t started = 0;

String push(const Note &n) {
    if (!n.text.length() && !n.title.length()) return "Nothing to show: give a title or text";
    std::lock_guard<std::mutex> g(lock);
    if (queue.size() >= MAX_QUEUED) return "Too many notifications waiting";
    Note c = n;
    c.durationMs = constrain(c.durationMs, 2000u, 300000u);
    queue.push_back(c);
    return "";
}

bool active(uint32_t now) {
    std::lock_guard<std::mutex> g(lock);
    if (showing && now - started >= cur.durationMs) showing = false;
    if (!showing && !queue.empty()) {
        cur = queue.front();
        queue.pop_front();
        showing = true;
        started = now;
    }
    return showing;
}

void dismiss() {
    std::lock_guard<std::mutex> g(lock);
    showing = false;
}

int queued() {
    std::lock_guard<std::mutex> g(lock);
    return queue.size() + (showing ? 1 : 0);
}

String describe() {
    std::lock_guard<std::mutex> g(lock);
    if (!showing) return "";
    return "Notification: " + (cur.title.length() ? cur.title : cur.text);
}

void draw(uint32_t now) {
    Note n;
    uint32_t since;
    {
        std::lock_guard<std::mutex> g(lock);
        if (!showing) return;
        n = cur;
        since = started;
    }
    const uint32_t BRIGHT = 0xE0E0E0, MID = 0x909090;

    // Flash a border for the first moment so it catches the eye.
    uint32_t age = now - since;
    if (age < 1200 && (age / 200) % 2 == 0) gfx::rect(0, 0, gfx::W, gfx::H, n.colour);

    int x0 = 4, x1 = 123;
    if (n.icon.length() && gfx::icon(n.icon, 4, 20, 2)) x0 = 34;
    int width = x1 - x0 + 1;
    bool hasTitle = n.title.length() > 0;
    if (hasTitle) gfx::textBox(x0, x1, 7, n.title, n.colour, 1, 'l', now, since);
    if (!n.text.length()) return;

    // Biggest text that fits: size 2 wrapped, size 1 wrapped, else a big
    // scrolling line.
    String lines[7];
    int max2 = hasTitle ? 2 : 3;
    int k = gfx::wrap(n.text, width, 2, lines, max2 + 1);
    if (k <= max2) {
        int top = hasTitle ? 26 : 32 - (k - 1) * 9;
        for (int i = 0; i < k; i++) gfx::text(x0, top + i * 18, lines[i], hasTitle ? BRIGHT : n.colour, 2);
        return;
    }
    int max1 = hasTitle ? 5 : 6;
    k = gfx::wrap(n.text, width, 1, lines, max1 + 1);
    if (k <= max1) {
        int top = hasTitle ? 19 : 32 - (k - 1) * 5;
        for (int i = 0; i < k; i++) gfx::text(x0, top + i * 10, lines[i], i == 0 && !hasTitle ? BRIGHT : MID, 1);
        return;
    }
    String one = n.text;
    one.replace("\n", "  ");
    gfx::textBox(x0, x1, hasTitle ? 36 : 32, one, BRIGHT, 2, 'l', now, since, 30);
}

}  // namespace notify
