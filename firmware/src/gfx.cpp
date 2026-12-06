#include "gfx.h"

#include "font_spleen.h"
#include "icons_data.h"

namespace gfx {

GFXcanvas16 *canvas = nullptr;

static int clipX0 = 0, clipY0 = 0, clipX1 = W - 1, clipY1 = H - 1;

uint16_t c565(uint32_t rgb) {
    return ((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F);
}

uint32_t parseColour(const String &in, uint32_t fallback) {
    String s = in;
    s.trim();
    if (s.startsWith("#")) s.remove(0, 1);
    if (s.length() == 3) s = String(s[0]) + s[0] + s[1] + s[1] + s[2] + s[2];
    if (s.length() != 6) return fallback;
    for (char c : s) {
        if (!isxdigit(c)) return fallback;
    }
    return strtoul(s.c_str(), nullptr, 16);
}

uint32_t dim(uint32_t rgb, float f) {
    uint32_t r = ((rgb >> 16) & 0xFF) * f, g = ((rgb >> 8) & 0xFF) * f, b = (rgb & 0xFF) * f;
    r = r > 255 ? 255 : r;
    g = g > 255 ? 255 : g;
    b = b > 255 ? 255 : b;
    return (r << 16) | (g << 8) | b;
}

void clip(int x0, int y0, int x1, int y1) {
    clipX0 = max(0, x0);
    clipY0 = max(0, y0);
    clipX1 = min(W - 1, x1);
    clipY1 = min(H - 1, y1);
}

void noClip() { clip(0, 0, W - 1, H - 1); }

void pixel(int x, int y, uint16_t c) {
    if (x < clipX0 || x > clipX1 || y < clipY0 || y > clipY1) return;
    canvas->drawPixel(x, y, c);
}

static void block(int x, int y, int size, uint16_t c) {
    for (int dy = 0; dy < size; dy++)
        for (int dx = 0; dx < size; dx++) pixel(x + dx, y + dy, c);
}

// --- text ------------------------------------------------------------------

// Decode UTF-8 into the font's Latin-1. Bytes that aren't valid UTF-8 are
// kept as they are, so already-Latin-1 text passes through unchanged.
String latin1(const String &s) {
    String out;
    out.reserve(s.length());
    size_t n = s.length();
    for (size_t i = 0; i < n; i++) {
        uint8_t c = s[i];
        auto cont = [&](size_t k) { return k < n && ((uint8_t)s[k] & 0xC0) == 0x80; };
        if (c < 0x80) {
            out += (char)c;
        } else if ((c & 0xE0) == 0xC0 && cont(i + 1)) {
            uint16_t cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
            out += cp <= 0xFF ? (char)cp : '?';
            i += 1;
        } else if ((c & 0xF0) == 0xE0 && cont(i + 1) && cont(i + 2)) {
            uint32_t cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
            // Common typographic characters, mapped to plain equivalents.
            if (cp == 0x2018 || cp == 0x2019) out += '\'';
            else if (cp == 0x201C || cp == 0x201D) out += '"';
            else if (cp == 0x2013 || cp == 0x2014) out += '-';
            else if (cp == 0x2026) out += "...";
            else out += '?';
            i += 2;
        } else if ((c & 0xF8) == 0xF0 && cont(i + 1) && cont(i + 2) && cont(i + 3)) {
            out += '?';  // emoji and friends
            i += 3;
        } else {
            out += (char)c;
        }
    }
    return out;
}

int charWidth(int size) { return 5 * size; }
int lineHeight(int size) { return 8 * size; }

static int widthLatin(const String &s, int size) {
    int w = 0;
    for (size_t i = 0; i < s.length(); i++) {
        uint8_t c = s[i];
        if (c < spleenFont.first || c > spleenFont.last) continue;
        w += pgm_read_byte(&spleenGlyphs[c - spleenFont.first].xAdvance);
    }
    return w * size;
}

int textWidth(const String &s, int size) { return widthLatin(latin1(s), size); }

static String fitLatin(String s, int limit, int size) {
    if (widthLatin(s, size) <= limit) return s;
    while (s.length() && widthLatin(s + "...", size) > limit) s.remove(s.length() - 1);
    return s + "...";
}

String fit(const String &s, int limit, int size) { return fitLatin(latin1(s), limit, size); }

static void glyph(int x, int baseline, uint8_t c, uint16_t col, int size) {
    if (c < spleenFont.first || c > spleenFont.last) return;
    GFXglyph g;
    memcpy_P(&g, &spleenGlyphs[c - spleenFont.first], sizeof g);
    const uint8_t *bm = spleenBitmaps + g.bitmapOffset;
    uint8_t bits = 0;
    int bit = 0, bo = 0;
    for (int yy = 0; yy < g.height; yy++) {
        for (int xx = 0; xx < g.width; xx++) {
            if (!(bit++ & 7)) bits = pgm_read_byte(&bm[bo++]);
            if (bits & 0x80) block(x + (g.xOffset + xx) * size, baseline + (g.yOffset + yy) * size, size, col);
            bits <<= 1;
        }
    }
}

static void drawLatin(int x, int yMid, const String &s, uint16_t col, int size) {
    int baseline = yMid + (SPLEEN_ASCENT / 2) * size;
    for (size_t i = 0; i < s.length(); i++) {
        uint8_t c = s[i];
        if (x > clipX1) break;
        glyph(x, baseline, c, col, size);
        if (c >= spleenFont.first && c <= spleenFont.last) {
            x += pgm_read_byte(&spleenGlyphs[c - spleenFont.first].xAdvance) * size;
        }
    }
}

void text(int x, int yMid, const String &s, uint32_t colour, int size) {
    drawLatin(x, yMid, latin1(s), c565(colour), size);
}

void textRight(int right, int yMid, const String &s, uint32_t colour, int size) {
    String l = latin1(s);
    drawLatin(right - widthLatin(l, size), yMid, l, c565(colour), size);
}

void textCenter(int cx, int yMid, const String &s, uint32_t colour, int size) {
    String l = latin1(s);
    drawLatin(cx - widthLatin(l, size) / 2, yMid, l, c565(colour), size);
}

void textBox(int x0, int x1, int yMid, const String &s, uint32_t colour, int size, char align, uint32_t now,
             uint32_t since, int speed) {
    String l = latin1(s);
    int boxW = x1 - x0 + 1, tw = widthLatin(l, size);
    uint16_t col = c565(colour);
    int sx0 = clipX0, sy0 = clipY0, sx1 = clipX1, sy1 = clipY1;
    clip(max(x0, sx0), sy0, min(x1, sx1), sy1);
    if (tw <= boxW) {
        int x = align == 'c' ? x0 + (boxW - tw) / 2 : align == 'r' ? x1 - tw + 1 : x0;
        drawLatin(x, yMid, l, col, size);
    } else {
        const uint32_t PAUSE_MS = 1500;
        int gap = 6 * charWidth(size);
        int cycle = tw + gap;
        if (speed < 1) speed = 1;
        uint32_t period = PAUSE_MS + (uint32_t)cycle * 1000 / speed;
        uint32_t phase = (now - since) % period;
        int offset = phase < PAUSE_MS ? 0 : (int)((phase - PAUSE_MS) * speed / 1000);
        drawLatin(x0 - offset, yMid, l, col, size);
        drawLatin(x0 - offset + cycle, yMid, l, col, size);
    }
    clip(sx0, sy0, sx1, sy1);
}

int wrap(const String &s, int limit, int size, String *lines, int maxLines) {
    String l = latin1(s);
    int n = 0;
    String cur;
    auto push = [&](const String &line) {
        if (n < maxLines) lines[n++] = line;
    };
    int start = 0;
    while (start <= (int)l.length() && n < maxLines) {
        int nl = l.indexOf('\n', start);
        String para = l.substring(start, nl < 0 ? l.length() : nl);
        start = nl < 0 ? l.length() + 1 : nl + 1;
        cur = "";
        int i = 0;
        while (i < (int)para.length()) {
            int sp = para.indexOf(' ', i);
            String word = para.substring(i, sp < 0 ? para.length() : sp);
            i = sp < 0 ? para.length() : sp + 1;
            String trial = cur.length() ? cur + " " + word : word;
            if (widthLatin(trial, size) <= limit) {
                cur = trial;
                continue;
            }
            if (cur.length()) push(cur);
            // A single word wider than the line gets cut.
            while (widthLatin(word, size) > limit && n < maxLines) {
                int fitChars = max(1, limit / charWidth(size));
                push(word.substring(0, fitChars));
                word = word.substring(fitChars);
            }
            cur = word;
        }
        push(cur);
    }
    // The last line shows "..." if text was left over.
    if (n == maxLines && start <= (int)l.length()) lines[n - 1] = fitLatin(lines[n - 1] + " ...", limit, size);
    return n;
}

// --- shapes ----------------------------------------------------------------

void fillRect(int x, int y, int w, int h, uint32_t colour) {
    uint16_t c = c565(colour);
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) pixel(xx, yy, c);
}

void rect(int x, int y, int w, int h, uint32_t colour) {
    uint16_t c = c565(colour);
    for (int xx = x; xx < x + w; xx++) {
        pixel(xx, y, c);
        pixel(xx, y + h - 1, c);
    }
    for (int yy = y; yy < y + h; yy++) {
        pixel(x, yy, c);
        pixel(x + w - 1, yy, c);
    }
}

void hline(int x, int y, int w, uint32_t colour) { fillRect(x, y, w, 1, colour); }

void bar(int x, int y, int w, int h, float f, uint32_t colour, uint32_t track) {
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    fillRect(x, y, w, h, track);
    int fw = (int)lroundf(w * f);
    if (fw > 0) fillRect(x, y, fw, h, colour);
}

// --- icons -----------------------------------------------------------------

int iconCount() { return ICON_COUNT; }
const char *iconName(int i) { return ICON_NAMES[i]; }

bool icon(const String &name, int x, int y, int scale) {
    for (int i = 0; i < ICON_COUNT; i++) {
        if (name.equalsIgnoreCase(ICON_NAMES[i])) {
            for (int yy = 0; yy < ICON_SIZE; yy++) {
                for (int xx = 0; xx < ICON_SIZE; xx++) {
                    uint16_t c = pgm_read_word(&ICON_PIXELS[i][yy * ICON_SIZE + xx]);
                    if (c) block(x + xx * scale, y + yy * scale, scale, c);
                }
            }
            return true;
        }
    }
    return false;
}

// --- images ----------------------------------------------------------------

void bitmapFit(const uint16_t *px, int w, int h, int bx, int by, int bw, int bh) {
    if (!px || w <= 0 || h <= 0) return;
    // Integer upscaling looks crisp on a pixel panel, so prefer it.
    float s = min((float)bw / w, (float)bh / h);
    if (s >= 1) s = floorf(s);
    int dw = max(1, (int)(w * s)), dh = max(1, (int)(h * s));
    int ox = bx + (bw - dw) / 2, oy = by + (bh - dh) / 2;
    for (int dy = 0; dy < dh; dy++) {
        int sy = dy * h / dh;
        const uint16_t *row = px + sy * w;
        for (int dx = 0; dx < dw; dx++) pixel(ox + dx, oy + dy, row[dx * w / dw]);
    }
}

// --- loading art -----------------------------------------------------------

void loadingArt(uint32_t now) {
    const uint32_t BRIGHT = 0xE0E0E0, MID = 0x808080, DIM = 0x606060, FAINT = 0x202020, BEACON = 0x800000;
    canvas->fillTriangle(48, 36, 70, 36, 62, 50, c565(DIM));
    canvas->fillTriangle(48, 36, 62, 50, 50, 50, c565(DIM));
    canvas->fillRoundRect(50, 43, 16, 6, 3, c565(MID));
    canvas->fillTriangle(86, 28, 98, 12, 106, 12, c565(BRIGHT));
    canvas->fillTriangle(86, 28, 106, 12, 104, 28, c565(BRIGHT));
    canvas->fillRoundRect(18, 27, 86, 11, 5, c565(MID));
    canvas->fillRect(22, 29, 6, 2, c565(FAINT));
    for (int x = 0; x < 60; x += 5) canvas->drawPixel(34 + x, 31, c565(FAINT));
    if (now % 1400 < 120) canvas->fillRect(101, 10, 2, 2, c565(BEACON));
    textRight(123, H - 6, "loading", FAINT);
}

}  // namespace gfx
