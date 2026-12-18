#include "Portal.h"

#include <ArduinoJson.h>
#include <DNSServer.h>

#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <Updater.h>
#include <WiFiUdp.h>
using WebServerT = ESP8266WebServer;

#include "Board.h"
#include "Display.h"
#include "PortalHtml.h"
#include "Schedule.h"
#include "Settings.h"
#include "Thumb.h"
#include "YouTube.h"

namespace portal {
namespace {

WebServerT server(80);
DNSServer dns;
bool hotspot = false;
bool restart = false;
uint32_t restartAt = 0;
bool updateOk = false;
bool panelUnsaved = false;  // a panel test changed the wiring in use without saving it
String updateError;
std::function<String()> status;
std::function<void(int)> brightnessHook;
std::function<void()> youtubeHook;

// The settings password protects everything once the device is on the home network. The setup
// hotspot is left open, as it only exists until WiFi is configured.
bool allowed() {
    if (hotspot || settings.adminPassword.length() == 0) return true;
    if (server.authenticate("admin", settings.adminPassword.c_str())) return true;
    server.requestAuthentication(BASIC_AUTH, "StreamCube");
    return false;
}

void sendSettings() {
    if (!allowed()) return;
    JsonDocument doc;
    doc["ssid"] = settings.wifiSsid;
    doc["h24"] = settings.use24h ? 1 : 0;
    doc["tz"] = settings.timezone;
    doc["bright"] = settings.brightness;
    doc["grm"] = settings.graphMinutes;
    doc["ndim"] = settings.nightDim ? 1 : 0;
    char hm[6];
    snprintf(hm, sizeof hm, "%02u:%02u", settings.nightStart / 60, settings.nightStart % 60);
    doc["nstart"] = hm;
    snprintf(hm, sizeof hm, "%02u:%02u", settings.nightEnd / 60, settings.nightEnd % 60);
    doc["nend"] = hm;
    doc["nbright"] = settings.nightBrightness;
    // Secrets never leave the device; the page only learns whether one is stored.
    doc["hasWifiPassword"] = settings.wifiPassword.length() > 0;
    doc["hasAdminPassword"] = settings.adminPassword.length() > 0;
    doc["signedIn"] = settings.signedIn();
    doc["channel"] = settings.ytChannel;
    doc["ytcid"] = settings.ytClientId;  // the ID is not secret; the secret never leaves the device
    doc["hasClientSecret"] = settings.ytClientSecret.length() > 0;
    doc["haveClient"] = yt::haveClient();
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

int intArg(const char* name, int fallback) {
    return server.hasArg(name) && server.arg(name).length() ? server.arg(name).toInt() : fallback;
}

void save() {
    if (!allowed()) return;
    Settings s = settings;
    s.wifiSsid = server.arg("ssid");
    s.wifiSsid.trim();
    if (s.wifiSsid.length() == 0 || s.wifiSsid.length() > 32) {
        server.send(400, "text/plain", "Enter the WiFi network name.");
        return;
    }
    if (server.arg("wifipw").length()) s.wifiPassword = server.arg("wifipw");
    s.use24h = intArg("h24", 0) == 1;
    if (server.arg("tz").length() && server.arg("tz").length() < 64) s.timezone = server.arg("tz");
    s.brightness = constrain(intArg("bright", s.brightness), 5, 100);
    s.graphMinutes = constrain(intArg("grm", s.graphMinutes), 0, 240);
    s.nightDim = intArg("ndim", 0) == 1;
    s.nightStart = parseClockMinutes(server.arg("nstart").c_str(), s.nightStart);
    s.nightEnd = parseClockMinutes(server.arg("nend").c_str(), s.nightEnd);
    s.nightBrightness = constrain(intArg("nbright", s.nightBrightness), 0, 100);
    if (server.arg("adminclear") == "1") {
        s.adminPassword = "";
    } else if (server.arg("adminpw").length()) {
        s.adminPassword = server.arg("adminpw");
    }
    settings = s;
    settings.save();
    server.send(200, "text/plain", "saved");
    restart = true;
    restartAt = millis() + 1500;
}

// GET /api/brightness?preview=40            -> show 40% now (not saved)
// GET /api/brightness?bright=..&ndim=..&nstart=..&nend=..&nbright=..&save=1 -> store and apply now,
// without a restart. Any subset of the fields may be sent.
void brightness() {
    if (!allowed()) return;
    if (server.hasArg("preview")) {
        const int level = constrain(server.arg("preview").toInt(), 0, 100);
        if (brightnessHook) brightnessHook(level);
        server.send(200, "text/plain", "preview");
        return;
    }
    if (server.hasArg("bright")) settings.brightness = constrain(server.arg("bright").toInt(), 5, 100);
    if (server.hasArg("ndim")) settings.nightDim = server.arg("ndim") == "1";
    if (server.hasArg("nstart")) settings.nightStart = parseClockMinutes(server.arg("nstart").c_str(), settings.nightStart);
    if (server.hasArg("nend")) settings.nightEnd = parseClockMinutes(server.arg("nend").c_str(), settings.nightEnd);
    if (server.hasArg("nbright")) settings.nightBrightness = constrain(server.arg("nbright").toInt(), 0, 100);
    if (server.arg("save") == "1") settings.save();
    if (brightnessHook) brightnessHook(-1);
    server.send(200, "text/plain", "saved");
}

void scan() {
    if (!allowed()) return;
    const int n = WiFi.scanNetworks();
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (int i = 0; i < n && i < 20; i++) {
        const String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;
        bool seen = false;
        for (JsonVariant v : arr) seen |= ssid == v.as<const char*>();
        if (!seen) arr.add(ssid);
    }
    WiFi.scanDelete();
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

// GET /api/panel                       -> the panel wiring in use
// GET /api/panel?mode=3&hz=20000000...  -> try it now and draw a numbered test pattern (label=)
//                 &save=1               -> also keep it across restarts
// Parameters: sclk mosi cs dc rst (GPIO, -1 = none), mode (0/3), hz, inv (0/1), rot (0-3), hold (ms).
void panel() {
    if (!allowed()) return;
    PanelConfig c = settings.panel;
    bool changed = false;
    auto pin = [&](const char* name, int8_t& v) {
        if (server.hasArg(name)) { v = (int8_t)server.arg(name).toInt(); changed = true; }
    };
    pin("sclk", c.sclk);
    pin("mosi", c.mosi);
    pin("cs", c.cs);
    pin("dc", c.dc);
    pin("rst", c.rst);
    if (server.hasArg("mode")) { c.mode = (uint8_t)server.arg("mode").toInt(); changed = true; }
    if (server.hasArg("hz")) { c.hz = (uint32_t)server.arg("hz").toInt(); changed = true; }
    if (server.hasArg("inv")) { c.invert = server.arg("inv") == "1"; changed = true; }
    if (server.hasArg("rot")) { c.rotation = (uint8_t)server.arg("rot").toInt(); changed = true; }
    const bool test = changed || server.hasArg("label");
    if (test && !panelConfigValid(c)) {
        server.send(400, "text/plain", "Not allowed: pins must be safe GPIOs, distinct, mode 0 or 3.");
        return;
    }
    if (test) {
        display::reconfigure(c);
        const uint32_t hold = server.hasArg("hold") ? (uint32_t)server.arg("hold").toInt() : 20000;
        display::testPattern(server.hasArg("label") ? server.arg("label") : String("TEST"), hold > 300000 ? 300000 : hold);
        settings.panel = c;  // in use until restart
        if (server.arg("save") == "1") {
            settings.save();
            panelUnsaved = false;
        } else {
            panelUnsaved = true;
        }
    }
    JsonDocument doc;
    doc["sclk"] = c.sclk;
    doc["mosi"] = c.mosi;
    doc["cs"] = c.cs;
    doc["dc"] = c.dc;
    doc["rst"] = c.rst;
    doc["mode"] = c.mode;
    doc["hz"] = c.hz;
    doc["inv"] = c.invert ? 1 : 0;
    doc["rot"] = c.rotation;
    doc["unsaved"] = panelUnsaved;  // true: in use now, but a restart goes back to the stored wiring
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

// POST /api/signout -> forget the YouTube sign-in; the device shows a new sign-in code.
void signOut() {
    if (!allowed()) return;
    settings.ytRefresh = "";
    settings.ytChannel = "";
    settings.save();
    if (youtubeHook) youtubeHook();
    server.send(200, "text/plain", "signed out");
}

// POST /api/youtube  cid=<client ID> csec=<client secret>  -> store the YouTube app (OAuth client)
// and start the sign-in with it. A changed client ends the current sign-in: Google ties each sign-in
// to the client it was made with. An empty secret keeps the stored one (for re-saving the same ID).
void youtubeClient() {
    if (!allowed()) return;
    String id = server.arg("cid"), secret = server.arg("csec");
    id.trim();
    secret.trim();
    if (!id.endsWith(".apps.googleusercontent.com") || id.length() > 120) {
        server.send(400, "text/plain", "The client ID ends in .apps.googleusercontent.com: copy it from Google Cloud.");
        return;
    }
    const bool changed = id != settings.ytClientId;
    if (secret.length() == 0 && changed) {
        server.send(400, "text/plain", "Paste the client secret too.");
        return;
    }
    if (secret.length() > 100) {
        server.send(400, "text/plain", "That client secret is too long.");
        return;
    }
    if (secret.length()) settings.ytClientSecret = secret;
    settings.ytClientId = id;
    if (changed) {
        settings.ytRefresh = "";
        settings.ytChannel = "";
    }
    settings.save();
    if (youtubeHook) youtubeHook();
    server.send(200, "text/plain", "saved");
}

// Refuses an ESP32 file before anything is written: the same check the update page makes in the
// browser. Returns why, or "" when the file looks right for this cube.
String wrongFile(const uint8_t* b, size_t n) {
    if (n < 36) return "";  // too short to tell; the updater checks it
    if (b[0] == 0x1f && b[1] == 0x8b) return "";  // gzip
    const bool full32 = b[0] == 0xff;  // a complete ESP32 image starts with blank flash
    const bool app32 = b[0] == 0xe9 && b[32] == 0x32 && b[33] == 0x54 && b[34] == 0xcd && b[35] == 0xab;
    if (full32 || app32) return "This file is for an ESP32 board, not this cube. Use streamcube-<version>.bin.gz.";
    if (b[0] == 0xe9) return "";
    return "This isn't a firmware file. Use streamcube-<version>.bin.gz.";
}

bool firstChunk = false;

// Where the update page finds the newest release: latest.json and the update file, on the project
// site (tools/make-release.sh puts them there).
#ifndef SC_FEED_URL
#define SC_FEED_URL "https://vortecguy.github.io/streamcube-site/firmware/"
#endif

void updateUpload() {
    if (!hotspot && settings.adminPassword.length() &&
        !server.authenticate("admin", settings.adminPassword.c_str())) {
        return;  // the final handler answers with the auth request
    }
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) {
        updateOk = false;
        updateError = "";
        // As in the core's own update server: stop UDP users (mDNS, NTP) so the upload has the
        // memory, and offer the whole free space; gzip-compressed images (.bin.gz) are accepted.
        WiFiUDP::stopAll();
        const bool started = Update.begin((ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000);
        if (!started) updateError = "not enough space";
        firstChunk = true;
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (firstChunk) {
            firstChunk = false;
            const String why = wrongFile(up.buf, up.currentSize);
            if (why.length()) {
                updateError = why;
                Update.end(false);
            }
        }
        if (updateError.length() == 0 && Update.isRunning()) Update.write(up.buf, up.currentSize);
    } else if (up.status == UPLOAD_FILE_END) {
        updateOk = updateError.length() == 0 && Update.end(true);
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.end(false);
    }
}

void updateDone() {
    if (!allowed()) return;
    if (updateOk) {
        server.send(200, "text/plain", "ok");
        restart = true;
        restartAt = millis() + 1500;
    } else {
        String why = updateError.length() ? updateError : Update.getErrorString();
        if (why.length() == 0) why = "upload failed";
        server.send(500, "text/plain", why);
    }
}

}  // namespace

void startHotspot() {
    if (hotspot) return;
    hotspot = true;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(SETUP_SSID);
    dns.start(53, "*", WiFi.softAPIP());
}

void stopHotspot() {
    if (!hotspot) return;
    hotspot = false;
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
}

// Safe to call again: later calls only switch the setup hotspot on.
void begin(bool setupHotspot, std::function<String()> statusJson) {
    static bool started = false;
    status = statusJson;
    if (setupHotspot) startHotspot();
    if (started) return;
    started = true;
    server.on("/", HTTP_GET, [] {
        if (allowed()) server.send_P(200, "text/html", PAGE_SETTINGS);
    });
    server.on("/update", HTTP_GET, [] {
        if (!allowed()) return;
        JsonDocument b;
        b["board"] = GTV_BOARD_NAME;
        b["version"] = STREAMCUBE_VERSION;
        b["feed"] = SC_FEED_URL;
        String info;
        serializeJson(b, info);
        server.setContentLength(CONTENT_LENGTH_UNKNOWN);
        server.send(200, "text/html", "");
        server.sendContent_P(PAGE_UPDATE_A);
        server.sendContent(info);
        server.sendContent_P(PAGE_UPDATE_B);
        server.sendContent("");
    });
    server.on("/update", HTTP_POST, updateDone, updateUpload);
    server.on("/api/settings", HTTP_GET, sendSettings);
    server.on("/api/save", HTTP_POST, save);
    server.on("/api/scan", HTTP_GET, scan);
    server.on("/api/brightness", HTTP_GET, brightness);
    server.on("/api/panel", HTTP_GET, panel);
    server.on("/api/signout", HTTP_POST, signOut);
    server.on("/api/youtube", HTTP_POST, youtubeClient);
    // The live frame the cube holds, exactly as it draws it: a 16-bit BMP any browser shows.
    server.on("/api/thumbnail.bmp", HTTP_GET, [] {
        if (!allowed()) return;
        File f = LittleFS.open("/thumb.rgb", "r");
        if (!f || f.size() != (size_t)thumb::H * thumb::ROW_BYTES) {
            server.send(404, "text/plain", "no live frame yet");
            return;
        }
        const uint32_t pixels = (uint32_t)thumb::H * thumb::ROW_BYTES, header = 14 + 40 + 12;
        uint8_t h[header] = {'B', 'M'};
        auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) h[at + i] = (uint8_t)(v >> (8 * i)); };
        put32(2, header + pixels);
        put32(10, header);
        put32(14, 40);
        put32(18, thumb::W);
        put32(22, (uint32_t)-thumb::H);  // top-down rows
        h[26] = 1;
        h[28] = 16;
        put32(30, 3);  // BI_BITFIELDS: RGB565
        put32(34, pixels);
        put32(54, 0xF800);
        put32(58, 0x07E0);
        put32(62, 0x001F);
        server.setContentLength(header + pixels);
        server.send(200, "image/bmp", "");
        server.sendContent(reinterpret_cast<const char*>(h), header);
        uint8_t row[thumb::ROW_BYTES];
        for (int16_t y = 0; y < thumb::H; y++) {
            f.read(row, sizeof row);
            server.sendContent(reinterpret_cast<const char*>(row), sizeof row);
        }
    });
    server.on("/api/status", HTTP_GET, [] {
        if (allowed()) server.send(200, "application/json", status ? status() : "{}");
    });
    // Captive portal: phones probe random URLs on a new network; send them all to the settings page.
    server.onNotFound([] {
        if (hotspot) {
            server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
            server.send(302, "text/plain", "");
        } else {
            server.send(404, "text/plain", "Not found");
        }
    });
    server.begin();
}

void loop() {
    if (hotspot) dns.processNextRequest();
    server.handleClient();
}

void setBrightnessHook(std::function<void(int)> hook) { brightnessHook = hook; }

void setYouTubeHook(std::function<void()> hook) { youtubeHook = hook; }

bool restartRequested() { return restart && (int32_t)(millis() - restartAt) >= 0; }

}  // namespace portal
