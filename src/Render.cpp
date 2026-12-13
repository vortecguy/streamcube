#include "Render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "Thumb.h"
#include "qrcode.h"

namespace {

constexpr int16_t W = 240;
constexpr int16_t H = 240;
constexpr int16_t FRAME = 8;  // width of the health frame

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
// `c` at `pct` percent over black.
constexpr uint16_t dimmed(uint8_t r, uint8_t g, uint8_t b, int pct) {
    return rgb((uint8_t)(r * pct / 100), (uint8_t)(g * pct / 100), (uint8_t)(b * pct / 100));
}

constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t WHITE = 0xFFFF;
constexpr uint16_t TEXT = rgb(0xDD, 0xDD, 0xDD);
constexpr uint16_t MUTED = rgb(0xAA, 0xAA, 0xAA);
constexpr uint16_t EYE = rgb(0x99, 0xAA, 0xAA);
constexpr uint16_t DARK = rgb(0x55, 0x55, 0x55);
constexpr uint16_t DARKER = rgb(0x44, 0x44, 0x44);
constexpr uint16_t LINE = rgb(0x22, 0x22, 0x22);
constexpr uint16_t CHIP = rgb(0x33, 0x33, 0x33);
constexpr uint16_t CHIP_TEXT = rgb(0xCC, 0xCC, 0xCC);
constexpr uint16_t GOOD = rgb(0x16, 0xC2, 0x5A);
constexpr uint16_t OK = rgb(0xFF, 0xC4, 0x00);
constexpr uint16_t BAD = rgb(0xFF, 0x2A, 0x2A);
constexpr uint16_t BAD_DIM = rgb(0x50, 0x0C, 0x0C);
constexpr uint16_t BLUE = rgb(0x2F, 0x7B, 0xFF);
constexpr uint16_t NODATA = rgb(0x77, 0x77, 0x77);
constexpr uint16_t ORANGE = rgb(0xFF, 0x8A, 0x00);
constexpr uint16_t SUBTLE = rgb(0x99, 0xAA, 0xBB);

// Everything below works in screen coordinates; this turns them into band coordinates.
struct Band {
    Adafruit_GFX& g;
    U8G2_FOR_ADAFRUIT_GFX& u8;
    int16_t top;
    int16_t height;

    bool touches(int16_t y0, int16_t y1) const { return y1 >= top && y0 < top + height; }
    int16_t y(int16_t screenY) const { return screenY - top; }

    void fillRect(int16_t x, int16_t yy, int16_t w, int16_t h, uint16_t c) {
        if (w > 0 && h > 0 && touches(yy, yy + h)) g.fillRect(x, y(yy), w, h, c);
    }
    void roundRect(int16_t x, int16_t yy, int16_t w, int16_t h, int16_t r, uint16_t c) {
        if (touches(yy, yy + h)) g.fillRoundRect(x, y(yy), w, h, r, c);
    }
    // A picture read a row at a time; with `gray`, drawn as dim grays so old frames don't look current.
    // False when a row could not be read.
    bool image(int16_t x, int16_t yy, const thumb::Source& src, bool gray) {
        uint16_t row[thumb::W];
        for (int16_t r = 0; r < thumb::H; r++) {
            if (!touches(yy + r, yy + r + 1)) continue;
            if (!src.row(r, row)) return false;
            if (gray) {
                for (int16_t c = 0; c < thumb::W; c++) {
                    const uint16_t p = row[c];
                    const uint8_t l = (uint8_t)((((p >> 11) & 0x1F) * 8 * 3 + ((p >> 5) & 0x3F) * 4 * 6 + (p & 0x1F) * 8) / 10 / 3);
                    row[c] = (uint16_t)(((l >> 3) << 11) | ((l >> 2) << 5) | (l >> 3));
                }
            }
            g.drawRGBBitmap(x, y(yy + r), row, thumb::W, 1);
        }
        return true;
    }
    void vline(int16_t x, int16_t yy, int16_t h, uint16_t c) {
        if (h > 0 && touches(yy, yy + h)) g.drawFastVLine(x, y(yy), h, c);
    }
    void dot(float x, float yy, float r, uint16_t c) {
        if (touches((int16_t)(yy - r - 1), (int16_t)(yy + r + 2))) g.fillCircle(lroundf(x), y(lroundf(yy)), lroundf(r), c);
    }
    void ring(int16_t x, int16_t yy, int16_t r, int16_t thick, uint16_t c) {
        if (!touches(yy - r, yy + r + 1)) return;
        g.fillCircle(x, y(yy), r, c);
        g.fillCircle(x, y(yy), r - thick, BLACK);
    }
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c) {
        const float lo = fminf(y0, fminf(y1, y2)), hi = fmaxf(y0, fmaxf(y1, y2));
        if (!touches((int16_t)lo, (int16_t)hi + 1)) return;
        g.fillTriangle(lroundf(x0), y(lroundf(y0)), lroundf(x1), y(lroundf(y1)), lroundf(x2), y(lroundf(y2)), c);
    }
    // A thick line with round ends.
    void thickLine(float x0, float y0, float x1, float y1, float w, uint16_t c) {
        const float len = hypotf(x1 - x0, y1 - y0);
        const int steps = (int)(len / (w * 0.35f)) + 1;
        for (int i = 0; i <= steps; i++) {
            const float t = (float)i / steps;
            dot(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w / 2, c);
        }
    }
    // A thick arc around (cx, cy), angles in degrees clockwise from pointing right.
    void arc(float cx, float cy, float r, float a0, float a1, float w, uint16_t c) {
        const int steps = (int)(fabsf(a1 - a0) * r / 120.0f) + 4;
        for (int i = 0; i <= steps; i++) {
            const float a = (a0 + (a1 - a0) * i / steps) * (float)M_PI / 180.0f;
            dot(cx + r * cosf(a), cy + r * sinf(a), w / 2, c);
        }
    }

    // Text with its baseline at screen row `baseline`.
    int16_t textWidth(const uint8_t* font, const char* s) {
        u8.setFont(font);
        return u8.getUTF8Width(s);
    }
    void text(const uint8_t* font, int16_t x, int16_t baseline, const char* s, uint16_t c) {
        u8.setFont(font);
        u8.setFontMode(1);  // transparent: setFont() turns it off whenever the font changes
        const int16_t asc = u8.getFontAscent(), desc = u8.getFontDescent();
        if (!touches(baseline - asc, baseline - desc + 1)) return;
        u8.setForegroundColor(c);
        u8.setCursor(x, y(baseline));
        u8.print(s);
    }
    void textCentered(const uint8_t* font, int16_t cx, int16_t baseline, const char* s, uint16_t c) {
        text(font, cx - textWidth(font, s) / 2, baseline, s, c);
    }
    void textRight(const uint8_t* font, int16_t right, int16_t baseline, const char* s, uint16_t c) {
        text(font, right - textWidth(font, s), baseline, s, c);
    }
    // A rounded label; returns its width. w = 0: as wide as the text plus padding.
    int16_t chip(int16_t x, int16_t yy, int16_t w, int16_t h, const uint8_t* font, const char* s, uint16_t bg,
                 uint16_t fg) {
        if (w == 0) w = textWidth(font, s) + 16;
        roundRect(x, yy, w, h, h / 2, bg);
        u8.setFont(font);
        const int16_t asc = u8.getFontAscent();
        textCentered(font, x + w / 2, yy + (h + asc) / 2, s, fg);
        return w;
    }
};

// ---- numbers ----

void withCommas(char* out, size_t n, int64_t v) {
    char raw[24];
    snprintf(raw, sizeof raw, "%lld", (long long)(v < 0 ? -v : v));
    const int len = (int)strlen(raw);
    size_t o = 0;
    if (v < 0 && o + 1 < n) out[o++] = '-';
    for (int i = 0; i < len && o + 1 < n; i++) {
        out[o++] = raw[i];
        const int left = len - 1 - i;
        if (left > 0 && left % 3 == 0 && o + 1 < n) out[o++] = ',';
    }
    out[o] = '\0';
}

// 412, 9.8K, 98K, 1.2M
void compact(char* out, size_t n, int64_t v) {
    if (v < 1000) snprintf(out, n, "%lld", (long long)v);
    else if (v < 10000) snprintf(out, n, "%.1fK", v / 1000.0);
    else if (v < 1000000) snprintf(out, n, "%lldK", (long long)(v / 1000));
    else if (v < 10000000) snprintf(out, n, "%.1fM", v / 1000000.0);
    else snprintf(out, n, "%lldM", (long long)(v / 1000000));
    // "9.9K" may round to "10.0K": keep it short.
    char* dot = strstr(out, ".0");
    if (dot) memmove(dot, dot + 2, strlen(dot + 2) + 1);
}

// 1:42:13, or 3:40 under an hour
void duration(char* out, size_t n, int64_t secs) {
    if (secs < 0) secs = 0;
    const long h = (long)(secs / 3600), m = (long)(secs / 60 % 60), s = (long)(secs % 60);
    if (h > 0) snprintf(out, n, "%ld:%02ld:%02ld", h, m, s);
    else snprintf(out, n, "%ld:%02ld", m, s);
}

// ---- icons ----

// An eye, `w` wide, centred vertically on cy, starting at x.
void eye(Band& b, int16_t x, int16_t cy, int16_t w, uint16_t c) {
    const int16_t h = (int16_t)(w * 0.48f);  // full height
    const float half = w / 2.0f;
    for (int16_t dy = -h / 2; dy <= h / 2; dy++) {
        const float t = (float)dy / (h / 2.0f);
        const float hw = half * (1 - t * t);
        const float inner = fmaxf(0.0f, hw - 2.6f - 1.5f * fabsf(t) * 2);
        const int16_t yy = cy + dy;
        if (!b.touches(yy, yy + 1)) continue;
        const int16_t outerL = (int16_t)lroundf(x + half - hw), outerR = (int16_t)lroundf(x + half + hw);
        const int16_t innerL = (int16_t)lroundf(x + half - inner), innerR = (int16_t)lroundf(x + half + inner);
        if (fabsf(t) > 0.72f || inner <= 0) {
            b.fillRect(outerL, yy, outerR - outerL + 1, 1, c);
        } else {
            b.fillRect(outerL, yy, innerL - outerL, 1, c);
            b.fillRect(innerR + 1, yy, outerR - innerR, 1, c);
        }
    }
    b.dot(x + half, cy, w * 0.17f, c);
}

void thumbsUp(Band& b, int16_t x, int16_t yy, uint16_t c) {
    b.fillRect(x, yy + 7, 5, 11, c);
    b.triangle(x + 7, yy + 7, x + 12, yy, x + 14, yy + 7, c);
    b.dot(x + 13.5f, yy + 2.5f, 2.2f, c);
    b.roundRect(x + 7, yy + 7, 16, 11, 2, c);
}

void play(Band& b, int16_t x, int16_t yy, uint16_t c) {
    b.roundRect(x, yy, 22, 16, 4, c);
    b.triangle(x + 8, yy + 4, x + 15, yy + 8, x + 8, yy + 12, BLACK);
}

void warnIcon(Band& b, int16_t x, int16_t yy, uint16_t c) {
    b.triangle(x + 11, yy, x + 22, yy + 19, x, yy + 19, c);
    b.fillRect(x + 10, yy + 6, 3, 7, BLACK);
    b.fillRect(x + 10, yy + 15, 3, 2, BLACK);
}

void errorIcon(Band& b, int16_t x, int16_t yy) {
    b.dot(x + 10, yy + 10, 10, BAD);
    b.fillRect(x + 5, yy + 8, 11, 4, BLACK);
}

void infoIcon(Band& b, int16_t x, int16_t yy) {
    b.dot(x + 10, yy + 10, 10, BLUE);
    b.fillRect(x + 9, yy + 9, 3, 7, BLACK);
    b.fillRect(x + 9, yy + 4, 3, 3, BLACK);
}

void clockIcon(Band& b, int16_t cx, int16_t cy, uint16_t c) {
    b.ring(cx, cy, 9, 2, c);
    b.fillRect(cx - 1, cy - 5, 2, 6, c);
    b.fillRect(cx - 1, cy - 1, 5, 2, c);
}

// A WiFi-like signal with a slash through it.
void noSignal(Band& b, float cx, float cy, uint16_t c) {
    b.arc(cx, cy + 34, 66, 225, 315, 7, c);
    b.arc(cx, cy + 34, 40, 225, 315, 7, c);
    b.dot(cx, cy + 30, 6, c);
    b.thickLine(cx - 48, cy - 34, cx + 48, cy + 42, 7, c);
}

void checkRing(Band& b, int16_t cx, int16_t cy, uint16_t c) {
    b.ring(cx, cy, 40, 7, c);
    b.thickLine(cx - 17, cy + 1, cx - 5, cy + 13, 8, c);
    b.thickLine(cx - 5, cy + 13, cx + 19, cy - 12, 8, c);
}

void markRing(Band& b, int16_t cx, int16_t cy, uint16_t c, bool cross) {
    b.ring(cx, cy, 40, 7, c);
    if (cross) {
        b.thickLine(cx - 14, cy - 14, cx + 14, cy + 14, 8, c);
        b.thickLine(cx + 14, cy - 14, cx - 14, cy + 14, 8, c);
    } else {  // "!"
        b.thickLine(cx, cy - 20, cx, cy + 4, 8, c);
        b.dot(cx, cy + 17, 4.5f, c);
    }
}

void youtubeLogo(Band& b, int16_t x, int16_t yy) {
    b.roundRect(x, yy, 30, 21, 6, BAD);
    b.triangle(x + 12, yy + 5.5f, x + 20, yy + 10.5f, x + 12, yy + 15.5f, WHITE);
}

// ---- frame ----

uint16_t frameColor(live::Frame f, bool flashOn) {
    switch (f) {
        case live::Frame::Good: return GOOD;
        case live::Frame::Ok: return OK;
        case live::Frame::Bad: return BAD;
        case live::Frame::SignalLost: return flashOn ? BAD : BAD_DIM;
        case live::Frame::Preview: return BLUE;
        case live::Frame::NoData:
        case live::Frame::Stale: return NODATA;
        default: return BLACK;
    }
}

void drawFrame(Band& b, live::Frame f, bool flashOn) {
    if (f == live::Frame::None) return;
    const uint16_t c = frameColor(f, flashOn);
    if (f != live::Frame::Stale) {
        b.fillRect(0, 0, W, FRAME, c);
        b.fillRect(0, H - FRAME, W, FRAME, c);
        b.fillRect(0, FRAME, FRAME, H - 2 * FRAME, c);
        b.fillRect(W - FRAME, FRAME, FRAME, H - 2 * FRAME, c);
        return;
    }
    // Dashed: 14 on, 9 off, so it can't be mistaken for a healthy frame.
    for (int16_t p = 0; p < W; p += 23) {
        const int16_t len = p + 14 > W ? W - p : 14;
        b.fillRect(p, 0, len, FRAME, c);
        b.fillRect(p, H - FRAME, len, FRAME, c);
        b.fillRect(0, p, FRAME, len, c);
        b.fillRect(W - FRAME, p, FRAME, len, c);
    }
}

// ---- pieces of the live screen ----

// `src` cut to fit `maxW` pixels, with "..." when it was cut. Cuts only between UTF-8 characters.
void fitText(Band& b, const uint8_t* font, const char* src, char* out, size_t n, int16_t maxW) {
    // The small fonts are Latin-1: swap common typographic punctuation (U+2010..U+2026) for ASCII.
    size_t o = 0;
    for (const char* p = src; *p && o + 1 < n;) {
        const uint8_t c0 = p[0], c1 = c0 ? p[1] : 0, c2 = c1 ? p[2] : 0;
        if (c0 == 0xE2 && c1 == 0x80 && c2 >= 0x90 && c2 <= 0xA6) {
            const char r = c2 <= 0x95 ? '-' : c2 <= 0x9B ? '\'' : c2 <= 0x9F ? '"' : c2 == 0xA6 ? '.' : ' ';
            out[o++] = r;
            p += 3;
        } else {
            out[o++] = *p++;
        }
    }
    out[o] = 0;
    if (b.textWidth(font, out) <= maxW) return;
    size_t len = strlen(out);
    while (len > 0) {
        do len--; while (len > 0 && ((uint8_t)out[len] & 0xC0) == 0x80);
        while (len > 0 && out[len - 1] == ' ') len--;
        if (len + 4 > n) continue;
        memcpy(out + len, "...", 4);
        if (b.textWidth(font, out) <= maxW) return;
    }
    out[0] = 0;
}

// The stream's title, one small line under the top bar.
void titleLine(Band& b, const live::State& l, bool gray) {
    if (!l.title[0]) return;
    char t[sizeof l.title + 4];
    fitText(b, u8g2_font_helvR10_tf, l.title, t, sizeof t, W - 36);
    b.text(u8g2_font_helvR10_tf, 18, 52, t, gray ? NODATA : MUTED);
}

void clockText(char* out, size_t n, const ScreenState& s);

// "● LIVE 1:42:13" on the left (how long the stream has run), the time of day on the right.
void topBar(Band& b, const ScreenState& s, bool gray) {
    const live::State& l = *s.live;
    b.dot(24, 26, 6, gray ? DARK : BAD);
    b.text(u8g2_font_helvB14_tr, 35, 33, "LIVE", gray ? NODATA : WHITE);
    if (l.startEpoch > 0 && s.now > l.startEpoch) {
        char up[16];
        duration(up, sizeof up, s.now - l.startEpoch);
        b.text(u8g2_font_helvB14_tr, 35 + b.textWidth(u8g2_font_helvB14_tr, "LIVE") + 9, 33, up, gray ? NODATA : MUTED);
    }
    if (s.clockValid) {
        char t[8];
        clockText(t, sizeof t, s);
        b.textRight(u8g2_font_helvB12_tr, 222, 32, t, NODATA);
    }
    titleLine(b, l, gray);
}

// The live screen, top to bottom: top bar and title, the viewer count with its 5-minute change,
// the viewer graph, then the live frame with likes, views and resolution beside it, and (when
// YouTube reports issues, or the data is old) one more row at the bottom.
struct LiveLayout {
    int16_t countBase;               // viewer count baseline
    int16_t graphTop, graphBottom;
    int16_t blockTop;                // live frame and stats
    bool bottomRow;
};
LiveLayout layoutFor(bool bottomRow) {
    if (bottomRow) return {95, 102, 123, 129, true};
    return {95, 104, 137, 146, false};
}

// The change over the last 5 minutes, right-aligned at `right`; returns its left edge (or `right`).
// With `draw` false it only measures.
int16_t change5(Band& b, const live::State& l, int16_t right, int16_t base, bool draw = true) {
    int32_t d = 0;
    if (!l.history.change5(d)) return right;
    char t[12];
    compact(t, sizeof t, d < 0 ? -d : d);
    const uint16_t c = d > 0 ? GOOD : d < 0 ? BAD : MUTED;
    const int16_t tx = right - b.textWidth(u8g2_font_helvB14_tr, t);
    if (!draw) return d != 0 ? tx - 17 : tx - 2;
    if (d > 0) b.triangle(tx - 15, base, tx - 8, base - 13, tx - 1, base, c);
    else if (d < 0) b.triangle(tx - 15, base - 13, tx - 1, base - 13, tx - 8, base, c);
    b.text(u8g2_font_helvB14_tr, tx, base, t, c);
    return d != 0 ? tx - 17 : tx - 2;
}

void viewerCount(Band& b, const ScreenState& s, const LiveLayout& L, bool gray, bool crossed) {
    const live::State& l = *s.live;
    eye(b, 18, L.countBase - 19, 28, gray ? DARK : EYE);
    char v[16];
    if (l.haveStats) withCommas(v, sizeof v, l.viewers);
    else snprintf(v, sizeof v, "--");
    // The count comes first: the change gives way when both don't fit.
    const int16_t right = gray ? 222 : change5(b, l, 222, L.countBase, false);
    const uint8_t* font = u8g2_font_logisoso38_tr;
    if (b.textWidth(font, v) > right - 8 - 54) font = u8g2_font_logisoso30_tr;
    if (b.textWidth(font, v) <= right - 8 - 54) {
        if (!gray) change5(b, l, 222, L.countBase);
    } else if (b.textWidth(u8g2_font_logisoso38_tr, v) <= 222 - 54) {
        font = u8g2_font_logisoso38_tr;
    }
    b.text(font, 54, L.countBase, v, gray ? DARK : WHITE);
    if (crossed) b.fillRect(50, L.countBase - 20, b.textWidth(font, v) + 8, 4, ORANGE);
}

// The viewer graph across the whole stream (or the set window), full width.
void graph(Band& b, const ScreenState& s, const LiveLayout& L, uint16_t color, uint16_t fill, bool gray, bool hatch) {
    const live::Trend& t = s.live->trend;
    const int16_t x0 = 18, x1 = hatch ? 196 : 218, top = L.graphTop, bottom = L.graphBottom;
    int first = -1, last = -1;
    int32_t mn = 0, mx = 0;
    for (int i = 0; i < t.count; i++) {
        if (!t.has(i)) continue;
        const int32_t v = (int32_t)lroundf(t.value(i));
        if (first < 0) { mn = mx = v; first = i; }
        if (v < mn) mn = v;
        if (v > mx) mx = v;
        last = i;
    }
    b.fillRect(x0, bottom - 1, x1 - x0 + 1, 1, LINE);  // the baseline
    if (first >= 0) {
        float lo = mn * 0.85f, hi = (float)mx;
        if (hi - lo < 10) hi = lo + 10;
        auto yOf = [&](float v) { return bottom - 1 - (v - lo) / (hi - lo) * (bottom - 1 - top); };
        // Bucket i sits at its share of the span: the whole stream so far, or the window's width.
        const int span = t.windowS > 0 ? t.cap() : t.count;
        const int offset = t.windowS > 0 ? span - t.count : 0;  // a window fills from the right
        auto xOf = [&](int i) { return span <= 1 ? (float)x1 : x0 + (float)(i + offset) / (span - 1) * (x1 - x0); };
        int16_t prevY = -1;
        int seg = first;  // the bucket at or before x that has data
        for (int16_t x = (int16_t)lroundf(xOf(first)); x <= (int16_t)lroundf(xOf(last)); x++) {
            while (seg < last) {  // move to the data bucket at or left of x
                int nx = seg + 1;
                while (nx < last && !t.has(nx)) nx++;
                if (xOf(nx) > x) break;
                seg = nx;
            }
            int nx = seg + 1;
            while (nx <= last && !t.has(nx)) nx++;
            float v = t.value(seg);
            if (nx <= last) {
                const float f = (x - xOf(seg)) / (xOf(nx) - xOf(seg));
                v = t.value(seg) * (1 - f) + t.value(nx) * f;
            }
            const int16_t yy = (int16_t)lroundf(yOf(v));
            b.vline(x, yy, bottom - 1 - yy, fill);
            const int16_t a = prevY < 0 ? yy : (prevY < yy ? prevY : yy);
            const int16_t z = prevY < 0 ? yy : (prevY < yy ? yy : prevY);
            b.vline(x, a - 1, z - a + 3, color);
            prevY = yy;
        }
        b.dot(xOf(last), yOf(t.value(last)), 3.5f, color);
    }
    if (hatch) {  // the time since the last good data: no line drawn there
        for (int16_t yy = top; yy < bottom; yy++)
            for (int16_t x = 202; x < 222; x++)
                if (((x + yy) % 6) < 2) b.fillRect(x, yy, 1, 1, DARK);
    }
    (void)gray;
}

// The live frame at the left of the bottom block; an empty tile until the first one arrives.
void frameTile(Band& b, const ScreenState& s, int16_t top, bool gray) {
    constexpr int16_t X = 18;
    b.fillRect(X - 1, top - 1, thumb::W + 2, thumb::H + 2, gray ? LINE : DARKER);
    if (s.thumb && b.image(X, top, *s.thumb, gray)) return;
    b.fillRect(X, top, thumb::W, thumb::H, rgb(0x14, 0x14, 0x14));
    play(b, X + thumb::W / 2 - 11, top + thumb::H / 2 - 8, DARKER);
}

// Likes, views and resolution, stacked to the right of the live frame.
void statsColumn(Band& b, const live::State& l, int16_t top, bool gray) {
    constexpr int16_t X = 18 + thumb::W + 10;
    const uint16_t c = gray ? DARK : TEXT;
    char likes[12], views[12];
    compact(likes, sizeof likes, l.likes);
    compact(views, sizeof views, l.views);
    thumbsUp(b, X, top + 1, c);
    b.text(u8g2_font_helvB14_tr, X + 26, top + 18, likes, c);
    play(b, X, top + 24, c);
    b.text(u8g2_font_helvB14_tr, X + 26, top + 39, views, c);
    if (l.resolution[0]) {
        const int16_t w = b.textWidth(u8g2_font_helvB10_tr, l.resolution) + 10;
        b.chip(X, top + 45, w, 18, u8g2_font_helvB10_tr, l.resolution, CHIP, gray ? DARK : CHIP_TEXT);
    }
}

uint16_t severityColor(live::Severity s) {
    return s == live::Severity::Error ? BAD : s == live::Severity::Warning ? OK : BLUE;
}

// Icons with counts for each severity, then one issue's label (cycling), across the bottom.
void issuesRow(Band& b, const ScreenState& s, int16_t top) {
    const live::State& l = *s.live;
    int16_t x = 18;
    char n[6];
    const int16_t base = top + 17;
    if (l.errors) {
        errorIcon(b, x, top);
        snprintf(n, sizeof n, "%u", l.errors);
        b.text(u8g2_font_helvB14_tr, x + 25, base, n, BAD);
        x += 30 + b.textWidth(u8g2_font_helvB14_tr, n);
    }
    if (l.warnings) {
        warnIcon(b, x, top - 1, OK);
        snprintf(n, sizeof n, "%u", l.warnings);
        b.text(u8g2_font_helvB14_tr, x + 27, base, n, OK);
        x += 32 + b.textWidth(u8g2_font_helvB14_tr, n);
    }
    if (l.infos && x < 100) {
        infoIcon(b, x, top);
        snprintf(n, sizeof n, "%u", l.infos);
        b.text(u8g2_font_helvB14_tr, x + 25, base, n, BLUE);
        x += 30 + b.textWidth(u8g2_font_helvB14_tr, n);
    }
    const int shown = l.issueCount;
    if (shown == 0) return;
    const live::Issue& is = l.issues[s.issueIndex % shown];
    const uint16_t bg = severityColor(is.severity);
    char label[24];
    if (shown > 1) snprintf(label, sizeof label, "%s %d/%d", is.label, s.issueIndex % shown + 1, shown);
    else live::copyStr(label, sizeof label, is.label);
    const uint8_t* font = b.textWidth(u8g2_font_helvB10_tr, label) <= 222 - x - 14 ? u8g2_font_helvB10_tr : u8g2_font_helvB08_tr;
    b.chip(x + 4, top, 222 - x - 4, 20, font, label, bg, is.severity == live::Severity::Info ? WHITE : BLACK);
}

void drawLive(Band& b, const ScreenState& s, live::Frame f) {
    const live::State& l = *s.live;
    const bool stale = s.dataAge >= live::staleCrossAt(l);
    if (stale) {
        const LiveLayout L = layoutFor(true);
        topBar(b, s, true);
        viewerCount(b, s, L, true, true);
        graph(b, s, L, DARK, rgb(0x1A, 0x1A, 0x1A), true, true);
        frameTile(b, s, L.blockTop, true);
        statsColumn(b, l, L.blockTop, true);
        char t[24];
        snprintf(t, sizeof t, "NO NEW DATA \xC2\xB7 %lum", (unsigned long)(s.dataAge / 60));
        b.chip(18, L.blockTop + thumb::H + 7, 204, 20, u8g2_font_helvB10_tf, t, ORANGE, BLACK);
        return;
    }
    topBar(b, s, false);
    if (f == live::Frame::SignalLost) {
        noSignal(b, 120, 112, BAD);
        b.chip(52, 160, 136, 22, u8g2_font_helvB12_tr, "NO SIGNAL", BAD, BLACK);
        if (l.haveStats) {
            char v[16];
            withCommas(v, sizeof v, l.viewers);
            const int16_t tw = b.textWidth(u8g2_font_helvB18_tr, v);
            const int16_t x = 120 - (tw + 32) / 2;
            eye(b, x, 203, 24, EYE);
            b.text(u8g2_font_helvB18_tr, x + 32, 210, v, TEXT);
        }
        return;
    }
    // The graph takes the frame's colour, so the whole screen says the same thing.
    uint16_t c = GOOD, fill = dimmed(0x16, 0xC2, 0x5A, 22);
    if (f == live::Frame::Ok) { c = OK; fill = dimmed(0xFF, 0xC4, 0x00, 22); }
    else if (f == live::Frame::Bad) { c = BAD; fill = dimmed(0xFF, 0x2A, 0x2A, 22); }
    else if (f == live::Frame::NoData || f == live::Frame::Stale) { c = NODATA; fill = dimmed(0x77, 0x77, 0x77, 22); }
    const LiveLayout L = layoutFor(l.issueCount > 0);
    viewerCount(b, s, L, false, false);
    graph(b, s, L, c, fill, false, false);
    frameTile(b, s, L.blockTop, false);
    statsColumn(b, l, L.blockTop, false);
    if (L.bottomRow) issuesRow(b, s, L.blockTop + thumb::H + 7);
}

void drawPreview(Band& b, const ScreenState& s) {
    const live::State& l = *s.live;
    b.chip(16, 16, 88, 22, u8g2_font_helvB12_tr, "PREVIEW", BLUE, WHITE);
    if (l.startEpoch > 0 && s.now > l.startEpoch) {
        char up[16];
        duration(up, sizeof up, s.now - l.startEpoch);
        b.textRight(u8g2_font_helvB14_tr, 222, 33, up, MUTED);
    }
    titleLine(b, l, false);
    const char* words;
    if (!l.haveStream || !l.ingestActive) {
        noSignal(b, 120, 104, NODATA);
        words = "Waiting for signal";
    } else if (l.health == live::Health::Good) {
        checkRing(b, 120, 110, GOOD);
        words = "Signal good \xC2\xB7 not public";
    } else if (l.health == live::Health::Ok) {
        markRing(b, 120, 110, OK, false);
        words = "Warnings \xC2\xB7 not public";
    } else if (l.health == live::Health::Bad) {
        markRing(b, 120, 110, BAD, true);
        words = "Errors \xC2\xB7 not public";
    } else {
        b.ring(120, 110, 40, 7, NODATA);
        words = "Checking signal...";
    }
    b.textCentered(u8g2_font_helvB12_tf, 120, 176, words, SUBTLE);
    if (l.issueCount > 0) {
        const live::Issue& is = l.issues[s.issueIndex % l.issueCount];
        const int16_t w = b.textWidth(u8g2_font_helvB10_tr, is.label) + 20;
        b.chip(120 - w / 2, 190, w, 20, u8g2_font_helvB10_tr, is.label, severityColor(is.severity),
               is.severity == live::Severity::Info ? WHITE : BLACK);
    } else if (l.resolution[0]) {
        const int16_t w = b.textWidth(u8g2_font_helvB10_tr, l.resolution) + 12;
        b.chip(120 - w / 2, 190, w, 20, u8g2_font_helvB10_tr, l.resolution, CHIP, CHIP_TEXT);
    }
}

void clockText(char* out, size_t n, const ScreenState& s) {
    if (!s.clockValid) {
        snprintf(out, n, "--:--");
        return;
    }
    int h = s.hour;
    if (!s.use24h) {
        h %= 12;
        if (h == 0) h = 12;
    }
    snprintf(out, n, s.use24h ? "%02d:%02d" : "%d:%02d", h, s.minute);
}

void drawOffline(Band& b, const ScreenState& s) {
    const live::State& l = *s.live;
    char clock[8];
    clockText(clock, sizeof clock, s);
    b.textCentered(u8g2_font_logisoso50_tn, 120, 100, clock, rgb(0x66, 0x66, 0x66));
    if (s.dataAge >= live::staleCrossAt(l)) {
        char t[24];
        snprintf(t, sizeof t, "NO NEW DATA \xC2\xB7 %lum", (unsigned long)(s.dataAge / 60));
        b.chip(42, 112, 156, 22, u8g2_font_helvB10_tf, t, ORANGE, BLACK);
    } else {
        b.textCentered(u8g2_font_helvB10_tr, 120, 126, "OFFLINE", DARKER);
    }
    if (!l.haveLast) return;
    b.fillRect(40, 145, 160, 2, LINE);
    char d[16], p[12];
    duration(d, sizeof d, l.lastSeconds);
    // Under an hour "42:10" reads as minutes:seconds; over it, hours:minutes is enough.
    if (l.lastSeconds >= 3600) snprintf(d, sizeof d, "%ld:%02ld", (long)(l.lastSeconds / 3600), (long)(l.lastSeconds / 60 % 60));
    compact(p, sizeof p, l.lastPeak);
    const int16_t dw = b.textWidth(u8g2_font_helvB14_tr, d), pw = b.textWidth(u8g2_font_helvB14_tr, p);
    const int16_t total = 22 + 6 + dw + 22 + 26 + 6 + pw;
    int16_t x = 120 - total / 2;
    clockIcon(b, x + 9, 175, DARK);
    b.text(u8g2_font_helvB14_tr, x + 28, 181, d, DARK);
    x += 28 + dw + 22;
    eye(b, x, 175, 24, DARK);
    b.text(u8g2_font_helvB14_tr, x + 30, 181, p, DARK);
}

// The QR code, regenerated only when its text changes.
struct QrCache {
    char text[96] = "";
    uint8_t buf[211];  // qrcode_getBufferSize(6)
    QRCode qr;
    bool ok = false;
};
QrCache qrCache;

const QRCode* qrFor(const char* text) {
    if (strcmp(text, qrCache.text) != 0 || !qrCache.ok) {
        strncpy(qrCache.text, text, sizeof qrCache.text - 1);
        qrCache.text[sizeof qrCache.text - 1] = '\0';
        qrCache.ok = false;
        for (uint8_t v = 2; v <= 6 && !qrCache.ok; v++)
            qrCache.ok = qrcode_initText(&qrCache.qr, qrCache.buf, v, ECC_MEDIUM, qrCache.text) == 0;
    }
    return qrCache.ok ? &qrCache.qr : nullptr;
}

void drawSignIn(Band& b, const ScreenState& s) {
    youtubeLogo(b, 16, 14);
    b.text(u8g2_font_helvB14_tr, 54, 31, "Sign in", WHITE);
    const QRCode* qr = qrFor(s.qrText);
    if (qr) {
        const int16_t px = 116 / qr->size;
        const int16_t size = px * qr->size;
        const int16_t x0 = 22 + (116 - size) / 2, y0 = 52 + (116 - size) / 2;
        b.roundRect(x0 - 8, y0 - 8, size + 16, size + 16, 4, WHITE);
        for (uint8_t my = 0; my < qr->size; my++) {
            const int16_t yy = y0 + my * px;
            if (!b.touches(yy, yy + px)) continue;
            for (uint8_t mx = 0; mx < qr->size; mx++)
                if (qrcode_getModule(const_cast<QRCode*>(qr), mx, my)) b.fillRect(x0 + mx * px, yy, px, px, BLACK);
        }
    }
    // "google.com/device" -> "google.com" over "/device"
    char host[40] = "", path[40] = "";
    const char* slash = strchr(s.url, '/');
    if (slash) {
        snprintf(host, sizeof host, "%.*s", (int)(slash - s.url), s.url);
        snprintf(path, sizeof path, "%s", slash);
    } else {
        snprintf(host, sizeof host, "%s", s.url);
    }
    b.textCentered(u8g2_font_helvR10_tr, 186, 80, "or go to", rgb(0x88, 0x88, 0x88));
    b.textCentered(u8g2_font_helvB10_tr, 186, 98, host, CHIP_TEXT);
    b.textCentered(u8g2_font_helvB10_tr, 186, 113, path, CHIP_TEXT);
    b.textCentered(u8g2_font_helvR10_tr, 186, 136, "and enter", rgb(0x88, 0x88, 0x88));
    // Google's codes vary in length ("WXYZ-QPRT", "DCF-RZK-FMRC"): the largest font that fits.
    const uint8_t* codeFont = u8g2_font_helvB24_tr;
    if (b.textWidth(codeFont, s.userCode) > W - 40) codeFont = u8g2_font_helvB18_tr;
    if (b.textWidth(codeFont, s.userCode) > W - 40) codeFont = u8g2_font_helvB14_tr;
    b.textCentered(codeFont, 120, 208, s.userCode, OK);
}

void drawMessage(Band& b, const ScreenState& s) {
    char clock[8];
    if (s.clockValid) {
        clockText(clock, sizeof clock, s);
        b.textCentered(u8g2_font_helvB14_tr, W / 2, 26, clock, MUTED);
    }
    const uint8_t* titleFont = b.textWidth(u8g2_font_helvB18_tf, s.title) <= W - 12 ? u8g2_font_helvB18_tf
                                                                                     : u8g2_font_helvB14_tf;
    b.textCentered(titleFont, W / 2, 96, s.title, WHITE);
    b.textCentered(u8g2_font_helvR12_tf, W / 2, 134, s.line1, TEXT);
    b.textCentered(u8g2_font_helvR12_tf, W / 2, 158, s.line2, TEXT);
    b.textCentered(u8g2_font_helvB12_tf, W / 2, 190, s.line3, OK);
}

}  // namespace

void renderBand(Adafruit_GFX& gfx, U8G2_FOR_ADAFRUIT_GFX& u8, int16_t bandTop, const ScreenState& s) {
    gfx.fillScreen(BLACK);
    u8.begin(gfx);
    Band b{gfx, u8, bandTop, gfx.height()};
    switch (s.mode) {
        case ScreenMode::SignIn:
            drawSignIn(b, s);
            return;
        case ScreenMode::Monitor:
            if (s.live != nullptr) {
                const live::Frame f = live::frameFor(*s.live, s.dataAge);
                drawFrame(b, f, s.flashOn);
                if (s.live->phase == live::Phase::Offline) drawOffline(b, s);
                else if (s.live->phase == live::Phase::Testing && s.dataAge < live::staleCrossAt(*s.live)) drawPreview(b, s);
                else drawLive(b, s, f);
            }
            return;
        default:
            drawMessage(b, s);
            return;
    }
}

void renderReleaseCache() {}
