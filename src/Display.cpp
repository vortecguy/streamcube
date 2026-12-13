#include "Display.h"

#include <Adafruit_ST7789.h>
#include <SPI.h>

#include "Board.h"

namespace display {
namespace {

Adafruit_ST7789* tft = nullptr;
GFXcanvas16* band = nullptr;
U8G2_FOR_ADAFRUIT_GFX u8;
uint32_t testUntil = 0;


void startPanel(const PanelConfig& c) {
    delete tft;
    tft = nullptr;
    const bool hardwareSpi = c.sclk == 14 && c.mosi == 13;  // the ESP8266's fixed hardware SPI pins
    if (hardwareSpi) {
        tft = new Adafruit_ST7789(c.cs, c.dc, c.rst);
    } else {
        SPI.end();
        tft = new Adafruit_ST7789(c.cs, c.dc, c.mosi, c.sclk, c.rst);  // bit-banged
    }
    tft->init(240, 240, c.mode == 0 ? SPI_MODE0 : SPI_MODE3);
    tft->setSPISpeed(c.hz);
    tft->invertDisplay(c.invert);
    tft->setRotation(c.rotation);
    tft->fillScreen(0);
}

}  // namespace

void begin(const PanelConfig& cfg) {
    analogWriteRange(255);
    pinMode(GTV_BACKLIGHT, OUTPUT);
    setBrightness(0);
    startPanel(cfg);
    band = new GFXcanvas16(240, GTV_BAND_ROWS);
}

void reconfigure(const PanelConfig& cfg) { startPanel(cfg); }

void releaseBuffer() {
    delete band;
    band = nullptr;
    renderReleaseCache();
}

void testPattern(const String& label, uint32_t holdMs) {
    if (tft == nullptr) return;
    testUntil = millis() + holdMs;
    tft->fillScreen(ST77XX_BLACK);
    tft->fillRect(0, 0, 80, 60, ST77XX_RED);
    tft->fillRect(80, 0, 80, 60, ST77XX_GREEN);
    tft->fillRect(160, 0, 80, 60, ST77XX_BLUE);
    tft->drawRect(0, 0, 240, 240, ST77XX_WHITE);
    tft->drawRect(1, 1, 238, 238, ST77XX_WHITE);
    tft->setTextColor(ST77XX_WHITE);
    tft->setTextSize(6);
    tft->setCursor(20, 95);
    tft->print(label);
    tft->setTextSize(2);
    tft->setCursor(20, 200);
    tft->print("R  G  B  top");
}

bool testActive() { return testUntil != 0 && (int32_t)(millis() - testUntil) < 0; }

void setBrightness(uint8_t percent) {
    if (percent > 100) percent = 100;
    uint32_t duty = (uint32_t)percent * 255 / 100;
    if (GTV_BACKLIGHT_ACTIVE_LOW) duty = 255 - duty;
    analogWrite(GTV_BACKLIGHT, duty);
}

void show(const ScreenState& s) {
    if (tft == nullptr) return;
    if (testActive()) return;
    if (band == nullptr) band = new GFXcanvas16(240, GTV_BAND_ROWS);
    if (band->getBuffer() == nullptr) {  // not enough memory right now; try again on the next draw
        delete band;
        band = nullptr;
        return;
    }
    testUntil = 0;
    for (int16_t top = 0; top < 240; top += GTV_BAND_ROWS) {
        renderBand(*band, u8, top, s);
        const int16_t rows = (240 - top) < GTV_BAND_ROWS ? (240 - top) : GTV_BAND_ROWS;
        tft->drawRGBBitmap(0, top, band->getBuffer(), 240, rows);
    }
}

}  // namespace display
