// Just enough of the Arduino core for Adafruit_GFX and U8g2_for_Adafruit_GFX to build on a desktop,
// so the firmware's drawing code can render previews and run in tests.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef ARDUINO
#define ARDUINO 100
#endif
#define PROGMEM
#define F(s) (s)
#define radians(deg) ((deg) * M_PI / 180.0)
#define degrees(rad) ((rad) * 180.0 / M_PI)
typedef bool boolean;
typedef uint8_t byte;
class __FlashStringHelper;

class String {
public:
    String(const char* s = "") : s_(s ? s : "") {}
    const char* c_str() const { return s_.c_str(); }
    unsigned int length() const { return (unsigned int)s_.size(); }
private:
    std::string s_;
};

#include "Print.h"
