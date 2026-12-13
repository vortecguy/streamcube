// The 240x240 panel and its backlight. Screens are drawn band by band into a small canvas and pushed.
#pragma once

#include "Render.h"
#include "Settings.h"

namespace display {

void begin(const PanelConfig& cfg);
// Re-creates the panel driver with new wiring or SPI settings (for clones that differ).
void reconfigure(const PanelConfig& cfg);
// Draws colour bars, a border and `label` in large text, and keeps normal screens off it for
// `holdMs`, so a person looking at the device can say which configuration produced a picture.
void testPattern(const String& label, uint32_t holdMs);
bool testActive();
// Frees the drawing buffer (9.6 KB on the ESP8266) so a TLS connection has the memory; show()
// takes it back when it next draws.
void releaseBuffer();
void setBrightness(uint8_t percent);
void show(const ScreenState& s);

}  // namespace display
