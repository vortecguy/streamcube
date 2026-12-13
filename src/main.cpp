// StreamCube: the live state of your YouTube stream on the ESP8266 "Smart Weather Clock".
//
// Start-up: no WiFi settings -> setup hotspot with the settings page. Otherwise join WiFi and set the
// clock over NTP (TLS needs it). Not signed in -> show a QR code for Google's device sign-in. Signed
// in -> ask YouTube which broadcast is live every 2 minutes, and while one is, read its health,
// issues and viewers every 20 seconds. Each call costs 1 unit of the 10,000-unit daily quota.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <time.h>

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>

#include "Board.h"
#include "Display.h"
#include "Live.h"
#include "Portal.h"
#include "Schedule.h"
#include "Settings.h"
#include "Thumb.h"
#include "YouTube.h"

namespace {

enum class Phase : uint8_t { Setup, Connecting, WaitingForClock, Running };
enum class Auth : uint8_t { NeedCode, ShowingCode, SignedIn };

constexpr uint32_t WIFI_FALLBACK_MS = 3 * 60 * 1000UL;  // still offline after this: also open the setup hotspot
constexpr uint32_t FIND_MS = 2 * 60 * 1000UL;            // which broadcast is live
constexpr uint32_t LIVE_MS = 20 * 1000UL;                // health and viewers while live
constexpr uint32_t RETRY_MS = 30 * 1000UL;
constexpr uint32_t QUOTA_RETRY_MS = 15 * 60 * 1000UL;
constexpr uint32_t ISSUE_CYCLE_MS = 3000;
constexpr uint32_t PREVIEW_MS = 15 * 1000UL;

Phase phase = Phase::Connecting;
Auth auth = Auth::NeedCode;
yt::DeviceCode code;
String codeUrl;                 // shown on screen: "google.com/device"
uint32_t nextSignInMs = 0;
live::State state;
ScreenState screen;
yt::Result lastResult = yt::Result::Ok;
bool haveResult = false;
bool everPolled = false;        // a poll has succeeded since start-up
uint32_t lastOkMs = 0;
uint32_t nextPollMs = 0;
uint32_t lastFindMs = 0;
bool findDone = false;
bool channelPending = false;    // fetch the channel name for the settings page after sign-in
String ipText;
String line1Text;
String line2Text;
uint32_t connectStartedMs = 0;
bool fallbackShown = false;
uint32_t wifiLostMs = 0;
bool lostHotspotOpen = false;
bool dirty = true;
uint32_t lastTickMs = 0;
int lastDrawnMinute = -1;
int lastAgeBucket = -1;
int appliedBrightness = -1;
uint32_t previewUntil = 0;
// The live frame beside the viewer count.
// YouTube publishes a new frame about every 5 minutes; asking each minute (a tiny "not modified"
// answer when nothing changed) shows a new one within a minute instead of up to 10.
constexpr uint32_t THUMB_MS = 60 * 1000UL;
constexpr uint32_t THUMB_RETRY_MS = 60 * 1000UL;
constexpr uint32_t THUMB_MAX_AGE_MS = 15 * 60 * 1000UL;  // older than this: not shown at all
constexpr const char* THUMB_PATH = "/thumb.rgb";
char thumbFor[sizeof state.broadcastId] = "";  // the broadcast it shows; empty when there is none
String thumbEtag;
uint32_t thumbUpdates = 0;  // new pictures saved since start-up
// Fingerprints of the middle row: as saved, and as last drawn on screen (they should match).
uint32_t thumbSavedHash = 0;
uint32_t thumbDrawnHash = 0;

uint32_t rowHash(const uint16_t* px) {
    uint32_t h = 2166136261u;  // FNV-1a
    for (int16_t i = 0; i < thumb::W; i++) h = (h ^ px[i]) * 16777619u;
    return h;
}

// The picture is read from flash a row at a time while drawing; the file stays open between frames.
class FileSource : public thumb::Source {
public:
    bool row(int16_t y, uint16_t* px) const override {
        if (!file) file = LittleFS.open(THUMB_PATH, "r");
        if (!file || file.size() != (size_t)thumb::H * thumb::ROW_BYTES) return false;
        const bool ok = file.seek((uint32_t)y * thumb::ROW_BYTES) &&
                        file.read(reinterpret_cast<uint8_t*>(px), thumb::ROW_BYTES) == thumb::ROW_BYTES;
        if (ok && y == thumb::H / 2) thumbDrawnHash = rowHash(px);
        return ok;
    }
    void close() { file.close(); }

private:
    mutable File file;
} thumbSource;
uint32_t thumbAtMs = 0;
uint32_t nextThumbMs = 0;

int64_t utcNow() { return (int64_t)time(nullptr); }
bool clockSet() { return utcNow() > 1700000000; }

// "streamcube-a1b2c3": unique per device (the chip ID), so several units each answer at <name>.local.
String deviceName() {
    char buf[24];
    snprintf(buf, sizeof buf, "streamcube-%06x", (unsigned)ESP.getChipId());
    return String(buf);
}

uint32_t dataAge() { return everPolled ? (millis() - lastOkMs) / 1000 : 0; }

const char* phaseName() {
    switch (state.phase) {
        case live::Phase::Live: return "live";
        case live::Phase::Testing: return "preview";
        default: return "offline";
    }
}

String statusJson() {
    JsonDocument doc;
    doc["version"] = STREAMCUBE_VERSION;
    doc["board"] = GTV_BOARD_NAME;
    doc["wifi"] = WiFi.status() == WL_CONNECTED ? String("on ") + WiFi.SSID() : String("not connected");
    doc["ip"] = ipText;
    doc["hostname"] = deviceName() + ".local";
    doc["rssi"] = WiFi.RSSI();
    doc["youtube"] = !yt::haveClient() ? "YouTube app not set up"
                     : !settings.signedIn() ? "not signed in"
                     : haveResult ? yt::describe(lastResult) : "starting";
    doc["channel"] = settings.ytChannel;
    // For the settings page, which offers the same sign-in as the cube's QR code.
    JsonObject si = doc["signIn"].to<JsonObject>();
    if (settings.signedIn()) {
        si["state"] = "signedIn";
    } else if (!yt::haveClient()) {
        si["state"] = "needClient";
    } else if (haveResult && lastResult == yt::Result::BadClient) {
        si["state"] = "badClient";
    } else if (auth == Auth::ShowingCode && (int32_t)(code.expiresAtMs - millis()) > 0) {
        si["state"] = "code";
        si["code"] = code.userCode;
        si["url"] = code.url;
        si["secondsLeft"] = (code.expiresAtMs - millis()) / 1000;
    } else {
        si["state"] = "starting";
    }
    doc["stream"] = phaseName();
    doc["streamTitle"] = state.title;
    if (state.phase != live::Phase::Offline) {
        static const char* const health[] = {"noData", "good", "ok", "bad"};
        doc["health"] = health[(int)state.health];
        doc["ingest"] = state.ingestActive;
        doc["viewers"] = state.viewers;
        doc["issues"] = state.issueCount;
        doc["resolution"] = state.resolution;
        doc["thumbnailAgeSeconds"] = thumbFor[0] ? (int32_t)((millis() - thumbAtMs) / 1000) : -1;
        doc["thumbnailVersion"] = thumbEtag;
        doc["thumbnailUpdates"] = thumbUpdates;
        doc["thumbnailSaved"] = thumbSavedHash;
        doc["thumbnailDrawn"] = thumbDrawnHash;
    }
    doc["dataAgeSeconds"] = everPolled ? (int32_t)dataAge() : -1;
    doc["quotaUnitsToday"] = yt::unitsToday(utcNow());
    const yt::Diag& d = yt::lastDiag();
    JsonObject dx = doc["ytLast"].to<JsonObject>();
    dx["step"] = d.step;
    dx["http"] = d.httpStatus;
    dx["sslError"] = d.sslError;
    dx["bodyBytes"] = d.bodyBytes;
    dx["tlsBuffer"] = d.tlsBuffer;
    dx["heapBefore"] = d.heapBefore;
    dx["maxBlockBefore"] = d.maxBlockBefore;
    dx["heapDuring"] = d.heapDuring;
    doc["brightnessNow"] = appliedBrightness;
    doc["freeHeap"] = ESP.getFreeHeap();
    doc["maxBlock"] = ESP.getMaxFreeBlockSize();
    doc["resetReason"] = ESP.getResetReason();
    doc["uptimeSeconds"] = millis() / 1000;
    String out;
    serializeJson(doc, out);
    return out;
}

void showMessage(const char* title, const char* l1, const char* l2, const char* l3) {
    screen.mode = ScreenMode::Message;
    screen.title = title;
    screen.line1 = l1;
    screen.line2 = l2;
    screen.line3 = l3;
    dirty = true;
}

void startSetup() {
    phase = Phase::Setup;
    portal::begin(true, statusJson);
    showMessage("Welcome to StreamCube", "On your phone, join WiFi", "\"StreamCube-Setup\" and open", "http://192.168.4.1");
}

void startWifi() {
    phase = Phase::Connecting;
    WiFi.mode(WIFI_STA);
    WiFi.hostname(deviceName());
    WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
    connectStartedMs = millis();
    line1Text = String("Joining ") + settings.wifiSsid;
    showMessage("Connecting", line1Text.c_str(), "", "");
}

// ---- sign-in ----

void needSignIn() {
    auth = Auth::NeedCode;
    nextSignInMs = millis();
    state = live::State();
    everPolled = false;
    yt::forget();
}

void signInStep() {
    if ((int32_t)(millis() - nextSignInMs) < 0) return;
    display::releaseBuffer();  // gives TLS room
    dirty = true;
    if (auth == Auth::NeedCode) {
        const yt::Result r = yt::startSignIn(code);
        lastResult = r;
        haveResult = true;
        // Both wait for the settings page: saving a YouTube app there starts the sign-in again at once.
        if (r == yt::Result::NoClient) {
            showMessage("Set up YouTube", "On a computer or phone", "on this WiFi, open", ipText.c_str());
            nextSignInMs = millis() + 10 * 60 * 1000UL;
            return;
        }
        if (r == yt::Result::BadClient) {
            showMessage("Google refused the app", "Check the client ID", "and secret at", ipText.c_str());
            nextSignInMs = millis() + 10 * 60 * 1000UL;
            return;
        }
        if (r != yt::Result::Ok) {
            showMessage("Can't reach Google", yt::describe(r), "Retrying in 30 s", ipText.c_str());
            nextSignInMs = millis() + RETRY_MS;
            return;
        }
        codeUrl = code.url;
        codeUrl.replace("https://", "");
        codeUrl.replace("http://", "");
        codeUrl.replace("www.", "");
        screen.mode = ScreenMode::SignIn;
        screen.qrText = code.url.c_str();
        screen.url = codeUrl.c_str();
        screen.userCode = code.userCode.c_str();
        auth = Auth::ShowingCode;
        nextSignInMs = millis() + code.intervalMs;
        return;
    }
    // Showing the code: ask whether it has been approved.
    if ((int32_t)(millis() - code.expiresAtMs) >= 0) {
        auth = Auth::NeedCode;
        nextSignInMs = millis();
        return;
    }
    String refresh;
    const yt::Result r = yt::pollSignIn(code, refresh);
    lastResult = r;
    haveResult = true;
    switch (r) {
        case yt::Result::Ok:
            settings.ytRefresh = refresh;
            settings.ytChannel = "";
            settings.save();
            auth = Auth::SignedIn;
            channelPending = true;
            nextPollMs = millis();
            findDone = false;
            showMessage("Signed in", "Checking your channel", "for a live stream...", "");
            break;
        case yt::Result::SlowDown:
            code.intervalMs += 5000;
            nextSignInMs = millis() + code.intervalMs;
            break;
        case yt::Result::Denied:
        case yt::Result::Expired:
            auth = Auth::NeedCode;
            nextSignInMs = millis() + 5000;
            break;
        default:  // pending, or a network hiccup: keep the code up and ask again
            nextSignInMs = millis() + code.intervalMs;
            break;
    }
}

// ---- polling ----

// True when it polled (so nothing else goes on the network in the same pass).
bool pollIfDue() {
    if ((int32_t)(millis() - nextPollMs) < 0) return false;
    const bool find = !findDone || state.phase == live::Phase::Offline || millis() - lastFindMs >= FIND_MS;
    const live::Phase before = state.phase;
    display::releaseBuffer();  // gives TLS room to work
    dirty = true;
    state.trend.setWindow((int32_t)settings.graphMinutes * 60);  // a change starts the graph over
    const yt::Result r = yt::poll(settings.ytRefresh, find, utcNow(), state);
    lastResult = r;
    haveResult = true;
    switch (r) {
        case yt::Result::Ok:
            if (find) {
                findDone = true;
                lastFindMs = millis();
            }
            everPolled = true;
            lastOkMs = millis();
            screen.mode = ScreenMode::Monitor;
            nextPollMs = millis() + (state.phase == live::Phase::Offline ? FIND_MS : LIVE_MS);
            if (state.phase != before) screen.issueIndex = 0;
            if (channelPending) {
                String title;
                if (yt::fetchChannelTitle(settings.ytRefresh, title) == yt::Result::Ok) {
                    channelPending = false;
                    settings.ytChannel = title;
                    settings.save();
                }
            }
            break;
        case yt::Result::Revoked:
            // Signed out at Google (or the OAuth app is still in "Testing", which ends sign-ins after 7 days).
            settings.ytRefresh = "";
            settings.ytChannel = "";
            settings.save();
            needSignIn();
            break;
        case yt::Result::Unauthorized:
            nextPollMs = millis() + 2000;  // the access token was dropped; get a new one
            break;
        case yt::Result::Quota:
            nextPollMs = millis() + QUOTA_RETRY_MS;
            break;
        default:
            nextPollMs = millis() + RETRY_MS;
            break;
    }
    // Nothing shown yet: say what is happening instead of a blank screen.
    if (!everPolled && r != yt::Result::Revoked) {
        line1Text = yt::describe(r);
        showMessage("Checking YouTube", line1Text.c_str(), "Retrying soon", ipText.c_str());
    }
    return true;
}

// The live frame: fetched soon after a stream is found, then every few minutes while it is live.
void thumbIfDue() {
    if (state.phase != live::Phase::Live || !state.broadcastId[0] || dataAge() >= live::STALE_FRAME_S) return;
    if (strcmp(thumbFor, state.broadcastId) != 0 && thumbFor[0]) {
        thumbFor[0] = '\0';  // another stream: the old picture goes
        thumbEtag = "";
        nextThumbMs = millis();
    }
    if ((int32_t)(millis() - nextThumbMs) < 0) return;
    display::releaseBuffer();
    thumbSource.close();  // the file may be replaced
    dirty = true;
    bool changed = false;
    if (yt::fetchThumbnail(state.broadcastId, THUMB_PATH, thumbEtag, changed) == yt::Result::Ok) {
        if (changed) {
            thumbUpdates++;
            uint16_t row[thumb::W];
            File f = LittleFS.open(THUMB_PATH, "r");
            if (f && f.seek((uint32_t)(thumb::H / 2) * thumb::ROW_BYTES) && f.read(reinterpret_cast<uint8_t*>(row), sizeof row) == sizeof row)
                thumbSavedHash = rowHash(row);
        }
        live::copyStr(thumbFor, sizeof thumbFor, state.broadcastId);
        thumbAtMs = millis();
        nextThumbMs = millis() + THUMB_MS;
    } else {
        nextThumbMs = millis() + THUMB_RETRY_MS;
    }
}

// ---- WiFi ----

bool watchWifi() {
    if (WiFi.status() == WL_CONNECTED) {
        if (wifiLostMs != 0) {
            wifiLostMs = 0;
            ipText = String("http://") + WiFi.localIP().toString();
            if (lostHotspotOpen) {
                lostHotspotOpen = false;
                portal::stopHotspot();
                if (everPolled) screen.mode = ScreenMode::Monitor;
                dirty = true;
                nextPollMs = millis();
            }
        }
        return true;
    }
    if (wifiLostMs == 0) wifiLostMs = millis() | 1;
    if (!lostHotspotOpen && millis() - wifiLostMs > WIFI_FALLBACK_MS) {
        lostHotspotOpen = true;
        portal::begin(true, statusJson);
        line1Text = String("Lost ") + settings.wifiSsid;
        showMessage("WiFi lost", line1Text.c_str(), "Fix it: join \"StreamCube-Setup\"", "http://192.168.4.1");
    }
    return false;
}

void onConnected() {
    portal::stopHotspot();
    ipText = String("http://") + WiFi.localIP().toString();
    MDNS.begin(deviceName().c_str());
    MDNS.addService("http", "tcp", 80);
    portal::begin(false, statusJson);
    configTime(settings.timezone.c_str(), "pool.ntp.org", "time.nist.gov");
    phase = Phase::WaitingForClock;
    line1Text = String("Connected to ") + settings.wifiSsid;
    showMessage("Setting the clock", line1Text.c_str(), "Settings at", ipText.c_str());
}

// ---- screen ----

void updateClockFields() {
    screen.now = utcNow();
    screen.clockValid = clockSet();
    if (screen.clockValid) {
        time_t t = (time_t)screen.now;
        struct tm local;
        localtime_r(&t, &local);
        screen.hour = local.tm_hour;
        screen.minute = local.tm_min;
    }
    screen.dataAge = dataAge();
}

uint8_t scheduledBrightness() {
    if (settings.nightDim && screen.clockValid &&
        inDailyWindow(screen.hour * 60 + screen.minute, settings.nightStart, settings.nightEnd)) {
        return settings.nightBrightness;
    }
    return settings.brightness;
}

void applyBrightnessSchedule() {
    if (previewUntil != 0) {
        if ((int32_t)(millis() - previewUntil) < 0) return;
        previewUntil = 0;
        appliedBrightness = -1;
    }
    const int target = scheduledBrightness();
    if (target != appliedBrightness) {
        appliedBrightness = target;
        display::setBrightness((uint8_t)target);
    }
}

void onBrightnessChanged(int previewLevel) {
    if (previewLevel >= 0) {
        display::setBrightness((uint8_t)previewLevel);
        previewUntil = millis() + PREVIEW_MS;
    } else {
        previewUntil = 0;
        appliedBrightness = -1;
        applyBrightnessSchedule();
    }
}

// What changes on screen by itself: the uptime and blinking frame each second while a stream is on,
// the issue label every few seconds, the clock each minute, and the stale marks as data ages.
void tick() {
    const uint32_t now = millis();
    const thumb::Source* t = state.phase == live::Phase::Live && thumbFor[0] && strcmp(thumbFor, state.broadcastId) == 0 &&
                                now - thumbAtMs < THUMB_MAX_AGE_MS
                            ? &thumbSource
                            : nullptr;
    if (t != screen.thumb) {
        screen.thumb = t;
        dirty = true;
    }
    if (screen.mode == ScreenMode::Monitor) {
        const int bucket = screen.dataAge >= live::staleCrossAt(state) ? 2 : screen.dataAge >= live::staleFrameAt(state) ? 1 : 0;
        if (bucket != lastAgeBucket) {
            lastAgeBucket = bucket;
            dirty = true;
        }
        if (state.phase != live::Phase::Offline && now - lastTickMs >= 1000) {
            lastTickMs = now;
            screen.flashOn = (now / 1000) % 2 == 0;
            if (state.issueCount > 1) screen.issueIndex = (uint8_t)((now / ISSUE_CYCLE_MS) % state.issueCount);
            dirty = true;
        }
    }
    if (screen.clockValid && screen.minute != lastDrawnMinute) {
        lastDrawnMinute = screen.minute;
        dirty = true;
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    settings.load();
    display::begin(settings.panel);
    screen.live = &state;
    screen.use24h = settings.use24h;
    updateClockFields();
    applyBrightnessSchedule();
    portal::setBrightnessHook(onBrightnessChanged);
    portal::setYouTubeHook([] {  // signed out, or a new YouTube app saved: sign in again now
        needSignIn();
        haveResult = false;
        dirty = true;
    });
    auth = settings.signedIn() ? Auth::SignedIn : Auth::NeedCode;
    channelPending = settings.signedIn() && settings.ytChannel.length() == 0;  // an earlier try failed
    if (!settings.hasWifi()) startSetup();
    else startWifi();
    display::show(screen);
}

void loop() {
    portal::loop();
    if (portal::restartRequested()) {
        delay(200);
        ESP.restart();
    }

    switch (phase) {
        case Phase::Setup:
            break;
        case Phase::Connecting:
            if (WiFi.status() == WL_CONNECTED) {
                onConnected();
            } else if (!fallbackShown && millis() - connectStartedMs > WIFI_FALLBACK_MS) {
                fallbackShown = true;
                portal::begin(true, statusJson);
                showMessage("Can't join WiFi", line1Text.c_str(), "Fix it: join \"StreamCube-Setup\"", "http://192.168.4.1");
            }
            break;
        case Phase::WaitingForClock:
            if (!watchWifi()) break;
            if (clockSet()) {
                phase = Phase::Running;
                nextPollMs = millis();
                nextSignInMs = millis();
                if (auth == Auth::SignedIn) showMessage("Checking YouTube", line1Text.c_str(), "Settings at", ipText.c_str());
            }
            break;
        case Phase::Running:
            if (!watchWifi()) break;  // no requests while offline: they would only time out
            if (auth == Auth::SignedIn) {
                if (!pollIfDue()) thumbIfDue();
            }
            else signInStep();
            break;
    }
    MDNS.update();

    static bool testWasActive = false;
    const bool testNow = display::testActive();
    if (testWasActive && !testNow) dirty = true;
    testWasActive = testNow;

    updateClockFields();
    applyBrightnessSchedule();
    tick();
    if (dirty) {
        dirty = false;
        display::show(screen);
    }
    delay(5);
}
