// Drawing toolkit shared by every app: the frame canvas, colours, the Spleen
// pixel font (with clipping, so text can scroll inside a box), icons and
// images.
//
// Text positions use the vertical centre of the line (yMid), matching the
// CircuitPython layout. Strings passed to text functions are UTF-8; they are
// converted to the font's Latin-1 internally.
#pragma once
#include <Adafruit_GFX.h>
#include <Arduino.h>

namespace gfx {

constexpr int W = 128, H = 64;

extern GFXcanvas16 *canvas;  // the frame being drawn

uint16_t c565(uint32_t rgb);
// "#RRGGBB", "RRGGBB" or "#RGB". Returns fallback if it doesn't parse.
uint32_t parseColour(const String &s, uint32_t fallback);
uint32_t dim(uint32_t rgb, float factor);

// --- clipping (text and images honour it) ---
void clip(int x0, int y0, int x1, int y1);  // inclusive
void noClip();

// --- text ---
String latin1(const String &utf8);
int charWidth(int size = 1);  // 5px at size 1 (monospaced)
int lineHeight(int size = 1); // 8px at size 1
int textWidth(const String &utf8, int size = 1);
String fit(const String &utf8, int limit, int size = 1);  // trims, adds "..."
void text(int x, int yMid, const String &utf8, uint32_t colour, int size = 1);
void textRight(int right, int yMid, const String &utf8, uint32_t colour, int size = 1);
void textCenter(int cx, int yMid, const String &utf8, uint32_t colour, int size = 1);
// Text in the box x0..x1: drawn as-is if it fits (aligned by align: 'l',
// 'c' or 'r'), otherwise scrolled left continuously, pausing at the start.
// `since` is when the text appeared, so each new text starts at its start.
void textBox(int x0, int x1, int yMid, const String &utf8, uint32_t colour, int size, char align,
             uint32_t now, uint32_t since, int speedPxPerSec = 20);
// Word-wraps into at most maxLines lines of `limit` pixels.
int wrap(const String &utf8, int limit, int size, String *lines, int maxLines);

// --- shapes ---
void fillRect(int x, int y, int w, int h, uint32_t colour);
void rect(int x, int y, int w, int h, uint32_t colour);
void hline(int x, int y, int w, uint32_t colour);
void bar(int x, int y, int w, int h, float fraction, uint32_t colour, uint32_t track);
void pixel(int x, int y, uint16_t c565);

// --- icons (12x12 pixel art, see web/icons.json) ---
bool icon(const String &name, int x, int y, int scale = 1);
int iconCount();
const char *iconName(int i);

// --- images ---
// Draws an RGB565 bitmap (w x h) scaled into the box (bx, by, bw, bh),
// keeping its aspect ratio and centring it. 0x0000 pixels are drawn black.
void bitmapFit(const uint16_t *px, int w, int h, int bx, int by, int bw, int bh);

// --- the boot/loading screen art (plane over a runway, blinking beacon) ---
void loadingArt(uint32_t now);

}  // namespace gfx
