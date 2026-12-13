// Draws every screen. It only talks to Adafruit_GFX, so the same code renders on the device and in the
// host preview. The screen is drawn in horizontal bands: each call draws the part of the screen that
// falls inside a band canvas whose top edge is at `bandTop`.
#pragma once

#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

#include "Live.h"
#include "Thumb.h"

enum class ScreenMode : uint8_t {
    Message,  // setup, connecting, errors: a title and up to three lines
    SignIn,   // QR code and code for google.com/device
    Monitor,  // the stream: live, preview, or offline
};

struct ScreenState {
    ScreenMode mode = ScreenMode::Message;
    const live::State* live = nullptr;
    uint32_t dataAge = 0;       // seconds since the last successful poll
    bool flashOn = true;        // the "signal lost" frame blinks: drawn when true
    uint8_t issueIndex = 0;     // which issue label is showing (cycles)
    int64_t now = 0;            // UTC seconds; 0 when the clock is not set yet
    bool clockValid = false;
    int hour = 0;               // local time
    int minute = 0;
    bool use24h = false;
    // The stream's live frame, or null when there is none to show.
    const thumb::Source* thumb = nullptr;
    // Sign-in.
    const char* qrText = "";    // what the QR code holds (the verification URL)
    const char* userCode = "";
    const char* url = "";       // shown under "or go to", without https://
    // Message.
    const char* title = "";
    const char* line1 = "";
    const char* line2 = "";
    const char* line3 = "";
};

void renderBand(Adafruit_GFX& gfx, U8G2_FOR_ADAFRUIT_GFX& u8, int16_t bandTop, const ScreenState& s);
// Kept for the display code's interface; StreamCube's screens hold no cache between frames except the QR code.
void renderReleaseCache();
