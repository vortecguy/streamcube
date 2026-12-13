// Renders every screen with the firmware's own drawing code into PPM images: make -C test/host preview
// The screen is drawn in bands, exactly as on the device, so band seams would show up here too.
// All data is made up.
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "Render.h"
#include "Thumb.h"

static const int BAND_H = 20;  // the firmware's band height (GTV_BAND_ROWS)
static const int64_t NOW = 1797000000;

static void writePpm(const char* path, const std::vector<uint16_t>& px) {
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6\n240 240\n255\n");
    for (uint16_t c : px) {
        const uint8_t rgb[3] = {(uint8_t)(((c >> 11) & 0x1F) * 255 / 31), (uint8_t)(((c >> 5) & 0x3F) * 255 / 63),
                                (uint8_t)((c & 0x1F) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void render(const char* name, const ScreenState& s) {
    std::vector<uint16_t> screen(240 * 240);
    GFXcanvas16 band(240, BAND_H);
    U8G2_FOR_ADAFRUIT_GFX u8;
    for (int top = 0; top < 240; top += BAND_H) {
        renderBand(band, u8, top, s);
        for (int y = 0; y < BAND_H && top + y < 240; y++)
            for (int x = 0; x < 240; x++) screen[(top + y) * 240 + x] = band.getBuffer()[y * 240 + x];
    }
    char path[128];
    snprintf(path, sizeof path, "build/%s.ppm", name);
    writePpm(path, screen);
    printf("wrote %s\n", path);
}

// A healthy 1080p60 stream, live for 1:42:13: a 30-minute viewer trend ending at `last`, `change` in 5 min.
static live::State liveState(int32_t last = 1284, int32_t change = 37) {
    live::State l;
    l.phase = live::Phase::Live;
    live::copyStr(l.broadcastId, sizeof l.broadcastId, "abc123");
    live::copyStr(l.title, sizeof l.title, "Friday night build stream \xE2\x80\x93 cube firmware Q&A");
    l.startEpoch = NOW - (1 * 3600 + 42 * 60 + 13);
    l.haveStream = true;
    l.ingestActive = true;
    l.health = live::Health::Good;
    live::copyStr(l.resolution, sizeof l.resolution, "1080p60");
    l.haveStats = true;
    // A poll every 20 s since the start: a quick climb, a dip mid-stream, `change` in the last 5 minutes.
    const int64_t len = NOW - l.startEpoch;
    for (int64_t at = l.startEpoch + 20; at <= NOW; at += 20) {
        const double t = (double)(at - l.startEpoch) / len, left = (double)(NOW - at);
        double v = (last - change) * (1 - std::exp(-t * 5)) * (1 - 0.18 * std::exp(-std::pow((t - 0.55) / 0.08, 2))) +
                   15 * std::sin(at / 170.0);
        if (left <= 300) v = last - change * left / 300.0;
        if (left == 0) v = last;
        l.trend.add(at, (int32_t)v, l.startEpoch);
        if (left <= 8 * 60) l.history.add(at, (int32_t)v);
    }
    l.viewers = last;
    l.peak = last + 40;
    l.likes = 412;
    l.views = 9830;
    return l;
}

static void issue(live::State& l, live::Severity sev, const char* type) {
    live::Issue& is = l.issues[l.issueCount++];
    is.severity = sev;
    live::copyStr(is.label, sizeof is.label, live::issueLabel(type));
    if (sev == live::Severity::Error) l.errors++;
    else if (sev == live::Severity::Warning) l.warnings++;
    else l.infos++;
}

// The live frame, decoded from a JPEG fixture by the firmware's own decoder.
static uint16_t thumbPx[thumb::W * thumb::H];
static bool haveThumb = false;

static size_t readFile(void* ctx, uint8_t* buf, size_t n) {
    FILE* f = static_cast<FILE*>(ctx);
    if (buf) return fread(buf, 1, n, f);
    return fseek(f, (long)n, SEEK_CUR) == 0 ? n : 0;
}

static bool takeRow(void*, int16_t y, const uint16_t* px) {
    memcpy(thumbPx + y * thumb::W, px, thumb::ROW_BYTES);
    return true;
}

struct MemSource : thumb::Source {
    bool row(int16_t y, uint16_t* px) const override {
        memcpy(px, thumbPx + y * thumb::W, thumb::ROW_BYTES);
        return true;
    }
} memSource;

static ScreenState monitor(const live::State* l, uint32_t age = 8) {
    ScreenState s;
    s.thumb = haveThumb && l->phase == live::Phase::Live ? &memSource : nullptr;
    s.mode = ScreenMode::Monitor;
    s.live = l;
    s.dataAge = age;
    s.now = NOW;
    s.clockValid = true;
    s.hour = 20;
    s.minute = 41;
    return s;
}

int main() {
    // THUMB=/path/to/frame.jpg previews a real stream's frame instead of the fixture.
    const char* thumbPath = getenv("THUMB") ? getenv("THUMB") : "fixtures/thumb-320x180.jpg";
    if (FILE* f = fopen(thumbPath, "rb")) {
        haveThumb = thumb::decode(readFile, f, takeRow, nullptr);
        fclose(f);
    }
    if (!haveThumb) fprintf(stderr, "thumbnail fixture did not decode\n");
    live::State good = liveState();
    render("01-live-good", monitor(&good));
    {
        ScreenState noThumb = monitor(&good);
        noThumb.thumb = nullptr;
        render("01b-live-no-thumbnail", noThumb);
        live::State mid = liveState(12345, 210);
        render("01c-live-five-digits", monitor(&mid));
    }

    live::State warn = liveState();
    warn.health = live::Health::Ok;
    issue(warn, live::Severity::Warning, "bitrateLow");
    issue(warn, live::Severity::Warning, "gopSizeLong");
    render("02-live-warnings", monitor(&warn));
    ScreenState s = monitor(&warn);
    s.issueIndex = 1;
    render("02b-live-warnings-next", s);

    live::State lost = liveState(1276);
    lost.ingestActive = false;
    lost.health = live::Health::NoData;
    render("03-signal-lost", monitor(&lost));
    s = monitor(&lost);
    s.flashOn = false;
    render("03b-signal-lost-flash-off", s);

    live::State err = liveState(1190, -94);
    err.health = live::Health::Bad;
    issue(err, live::Severity::Error, "audioCodec");
    issue(err, live::Severity::Warning, "bitrateLow");
    render("04-errors", monitor(&err));

    live::State prev;
    prev.phase = live::Phase::Testing;
    prev.haveStream = true;
    prev.ingestActive = true;
    prev.health = live::Health::Good;
    live::copyStr(prev.resolution, sizeof prev.resolution, "1080p60");
    render("05-preview", monitor(&prev));
    live::State prevWait = prev;
    prevWait.ingestActive = false;
    prevWait.health = live::Health::NoData;
    render("05b-preview-waiting", monitor(&prevWait));

    live::State off;
    off.haveLast = true;
    off.lastSeconds = 2 * 3600 + 10 * 60;
    off.lastPeak = 1412;
    render("06-offline", monitor(&off));
    live::State offFresh;
    render("06b-offline-no-history", monitor(&offFresh));

    render("07-stale-1min", monitor(&good, 75));
    render("07b-stale-4min", monitor(&good, 4 * 60 + 10));
    render("07c-offline-stale", monitor(&off, 6 * 60));

    s = ScreenState();
    s.mode = ScreenMode::SignIn;
    s.qrText = "https://www.google.com/device";
    s.url = "google.com/device";
    s.userCode = "WXYZ-QPRT";
    render("08-sign-in", s);
    s.userCode = "DCF-RZK-FMRC";  // Google's newer, longer format
    render("08b-sign-in-long-code", s);

    live::State big = liveState(123456);
    big.likes = 15200;
    big.views = 2400000;
    render("09-live-big-numbers", monitor(&big));

    live::State young = liveState();
    young.history.clear();
    young.history.add(NOW, 3);
    young.trend.clear();
    young.trend.add(NOW - 20, 2, NOW - 40);
    young.trend.add(NOW, 3, NOW - 40);
    young.viewers = 3;
    young.likes = 0;
    young.views = 3;
    young.startEpoch = NOW - 40;
    live::copyStr(young.resolution, sizeof young.resolution, "AUTO");  // a "variable" stream key
    render("10-just-started", monitor(&young));

    s = ScreenState();
    s.mode = ScreenMode::Message;
    s.title = "Welcome to StreamCube";
    s.line1 = "On your phone, join WiFi";
    s.line2 = "\"StreamCube-Setup\" and open";
    s.line3 = "http://192.168.4.1";
    render("11-setup", s);
    return 0;
}
