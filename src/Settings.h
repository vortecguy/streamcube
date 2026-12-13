// User settings, kept in a LittleFS file in flash.
#pragma once

#include <Arduino.h>

// How the panel is wired. Defaults come from Board.h; the display test API can change them at run
// time (and save them) for clones that are wired differently. -1 = not connected.
struct PanelConfig {
    int8_t sclk = -1, mosi = -1, cs = -1, dc = -1, rst = -1;
    uint8_t mode = 3;         // SPI mode 0 or 3
    uint32_t hz = 40000000;   // SPI clock (hardware SPI only)
    bool invert = true;       // IPS panels need colour inversion on
    uint8_t rotation = 0;     // 0-3
};

struct Settings {
    String wifiSsid;
    String wifiPassword;
    // The YouTube sign-in: Google's refresh token (from the QR-code sign-in), and the channel's
    // name for the settings page. Cleared by "Sign out".
    String ytRefresh;
    String ytChannel;
    // The Google OAuth client ("TVs and Limited Input devices") the sign-in runs under, entered on the
    // settings page. Empty: the one built in from include/secrets.h, if any.
    String ytClientId;
    String ytClientSecret;
    bool use24h = false;
    // POSIX TZ string; the settings page offers a list. Default: US Central.
    String timezone = "CST6CDT,M3.2.0,M11.1.0";
    // The viewer graph: 0 spans the whole stream; otherwise the last this many minutes.
    uint16_t graphMinutes = 0;
    uint8_t brightness = 80;  // percent, daytime (or all day when night dimming is off)
    // Night dimming: between nightStart and nightEnd (minutes after local midnight) the screen uses
    // nightBrightness instead. 0 turns the backlight off.
    bool nightDim = false;
    uint16_t nightStart = 22 * 60;
    uint16_t nightEnd = 6 * 60;
    uint8_t nightBrightness = 10;
    // Optional password for the settings and update pages once the device is on your WiFi.
    String adminPassword;
    PanelConfig panel;        // filled from Board.h in load() unless saved

    bool hasWifi() const { return wifiSsid.length() > 0; }
    bool signedIn() const { return ytRefresh.length() > 0; }

    void load();
    void save() const;
    void clear();
};

extern Settings settings;

// True when every pin is one the board can safely drive for the panel (never flash, UART or the
// backlight pin) and no pin is used twice. A wrong but valid choice only leaves the screen dark.
bool panelConfigValid(const PanelConfig& c);
