#include "Settings.h"

#include "Board.h"

Settings settings;

namespace {

PanelConfig boardPanel();

void sanitize(Settings& s) {
    if (s.brightness < 5) s.brightness = 5;
    if (s.brightness > 100) s.brightness = 100;
    if (s.graphMinutes > 240) s.graphMinutes = 240;
    if (s.timezone.length() == 0) s.timezone = "UTC0";
    if (s.nightStart >= 24 * 60) s.nightStart = 22 * 60;
    if (s.nightEnd >= 24 * 60) s.nightEnd = 6 * 60;
    if (s.nightBrightness > 100) s.nightBrightness = 100;
    if (!panelConfigValid(s.panel)) s.panel = boardPanel();
}

PanelConfig boardPanel() {
    PanelConfig c;
    c.sclk = GTV_TFT_SCLK;
    c.mosi = GTV_TFT_MOSI;
    c.cs = GTV_TFT_CS;
    c.dc = GTV_TFT_DC;
    c.rst = GTV_TFT_RST;
    c.mode = GTV_SPI_MODE;
    c.hz = GTV_SPI_HZ;
    c.invert = GTV_TFT_INVERT;
    c.rotation = GTV_TFT_ROTATION;
    return c;
}

}  // namespace

bool panelConfigValid(const PanelConfig& c) {
    static const int8_t ok[] = {0, 2, 4, 12, 13, 14, 15, 16};
    auto allowed = [](int8_t pin, bool optional) {
        if (pin < 0) return optional;
        if (pin == GTV_BACKLIGHT) return false;
        for (int8_t o : ok)
            if (o == pin) return true;
        return false;
    };
    if (!allowed(c.sclk, false) || !allowed(c.mosi, false) || !allowed(c.dc, false) || !allowed(c.cs, true) ||
        !allowed(c.rst, true))
        return false;
    const int8_t pins[] = {c.sclk, c.mosi, c.cs, c.dc, c.rst};
    for (int i = 0; i < 5; i++)
        for (int j = i + 1; j < 5; j++)
            if (pins[i] >= 0 && pins[i] == pins[j]) return false;
    return (c.mode == 0 || c.mode == 3) && c.hz >= 1000000 && c.hz <= 80000000 && c.rotation < 4;
}

#include <ArduinoJson.h>
#include <LittleFS.h>

static const char* SETTINGS_FILE = "/settings.json";

void Settings::load() {
    panel = boardPanel();
    if (!LittleFS.begin()) return;
    File f = LittleFS.open(SETTINGS_FILE, "r");
    if (!f) return;
    JsonDocument doc;
    if (deserializeJson(doc, f) == DeserializationError::Ok) {
        wifiSsid = doc["ssid"] | "";
        wifiPassword = doc["wifipw"] | "";
        ytRefresh = doc["ytrt"] | "";
        ytChannel = doc["ytch"] | "";
        ytClientId = doc["ytcid"] | "";
        ytClientSecret = doc["ytcsec"] | "";
        use24h = doc["h24"] | false;
        timezone = doc["tz"] | timezone.c_str();
        brightness = doc["bright"] | 80;
        graphMinutes = doc["grm"] | 0;
        adminPassword = doc["adminpw"] | "";
        nightDim = doc["ndim"] | false;
        nightStart = doc["nstart"] | 22 * 60;
        nightEnd = doc["nend"] | 6 * 60;
        nightBrightness = doc["nbright"] | 10;
        JsonObject pc = doc["panel"];
        if (!pc.isNull()) {
            panel.sclk = pc["sclk"] | panel.sclk;
            panel.mosi = pc["mosi"] | panel.mosi;
            panel.cs = pc["cs"] | panel.cs;
            panel.dc = pc["dc"] | panel.dc;
            panel.rst = pc["rst"] | panel.rst;
            panel.mode = pc["mode"] | panel.mode;
            panel.hz = pc["hz"] | panel.hz;
            panel.invert = pc["inv"] | panel.invert;
            panel.rotation = pc["rot"] | panel.rotation;
        }
    }
    f.close();
    sanitize(*this);
}

void Settings::save() const {
    // Start from the stored file, so keys StreamCube does not use (for example a GlucoCube's Gluroo
    // settings, when this firmware replaced it) survive for a later reinstall of that firmware.
    JsonDocument doc;
    {
        File old = LittleFS.open(SETTINGS_FILE, "r");
        if (old) {
            if (deserializeJson(doc, old) != DeserializationError::Ok || !doc.is<JsonObject>()) doc.clear();
            old.close();
        }
    }
    doc["ssid"] = wifiSsid;
    doc["wifipw"] = wifiPassword;
    doc["ytrt"] = ytRefresh;
    doc["ytch"] = ytChannel;
    doc["ytcid"] = ytClientId;
    doc["ytcsec"] = ytClientSecret;
    doc["h24"] = use24h;
    doc["tz"] = timezone;
    doc["bright"] = brightness;
    doc["grm"] = graphMinutes;
    doc["adminpw"] = adminPassword;
    doc["ndim"] = nightDim;
    doc["nstart"] = nightStart;
    doc["nend"] = nightEnd;
    doc["nbright"] = nightBrightness;
    JsonObject pc = doc["panel"].to<JsonObject>();
    pc["sclk"] = panel.sclk;
    pc["mosi"] = panel.mosi;
    pc["cs"] = panel.cs;
    pc["dc"] = panel.dc;
    pc["rst"] = panel.rst;
    pc["mode"] = panel.mode;
    pc["hz"] = panel.hz;
    pc["inv"] = panel.invert;
    pc["rot"] = panel.rotation;
    File f = LittleFS.open(SETTINGS_FILE, "w");
    if (!f) return;
    serializeJson(doc, f);
    f.close();
}

void Settings::clear() {
    LittleFS.remove(SETTINGS_FILE);
    *this = Settings();
    panel = boardPanel();
}
