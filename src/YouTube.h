// Google sign-in (OAuth device flow) and the YouTube Data API calls, over HTTPS on the ESP8266.
//
// Sign-in: startSignIn() gets a short code; the screen shows it with a QR code for google.com/device.
// pollSignIn() is called every `intervalMs` until the person approves; it then returns the refresh
// token, which is stored in the settings. Only read-only YouTube access is asked for.
#pragma once

#include <Arduino.h>

#include "Live.h"

namespace yt {

enum class Result : uint8_t {
    Ok,
    Pending,        // sign-in: not approved yet
    SlowDown,       // sign-in: poll less often
    Denied,         // sign-in: the person chose Cancel
    Expired,        // sign-in: the code ran out; get a new one
    Revoked,        // the refresh token no longer works (signed out at Google, or the app's 7-day test limit)
    Unauthorized,   // the access token was refused: it is dropped, try again
    Quota,          // the daily API quota is used up
    NoClient,       // no OAuth client: none entered on the settings page and none built in
    BadClient,      // Google refused the client ID or secret
    NetworkError,   // could not connect, or TLS failed
    ServerError,    // an unexpected answer
};

struct DeviceCode {
    String deviceCode;
    String userCode;          // "WXYZ-QPRT"
    String url;               // "https://www.google.com/device"
    uint32_t intervalMs = 5000;
    uint32_t expiresAtMs = 0;
};

// True when an OAuth client is set (settings page, or include/secrets.h).
bool haveClient();
Result startSignIn(DeviceCode& out);
Result pollSignIn(const DeviceCode& dc, String& refreshToken);
// The signed-in channel's name, for the settings page (1 quota unit).
Result fetchChannelTitle(const String& refreshToken, String& title);
// One poll of the live stream. `findBroadcast` also asks which broadcast is live (otherwise the one
// already in `state` is used). Uses one connection for all its calls.
Result poll(const String& refreshToken, bool findBroadcast, int64_t now, live::State& state);

// The broadcast's live frame (YouTube's thumbnail, refreshed while live; the set thumbnail before the
// first one exists), decoded into the file at `path` (thumb::W x thumb::H RGB565 rows). `etag` is the
// version last saved, so an unchanged frame isn't fetched again; `changed` says whether the file was
// replaced. Costs no API quota.
Result fetchThumbnail(const char* videoId, const char* path, String& etag, bool& changed);
// Forget the cached access token (after sign-out).
void forget();
const char* describe(Result r);

struct Diag {
    const char* step = "";
    int httpStatus = 0;
    int sslError = 0;
    uint32_t heapBefore = 0;
    uint32_t maxBlockBefore = 0;
    uint32_t tlsBuffer = 0;
    uint32_t heapDuring = 0;
    uint32_t bodyBytes = 0;
};
const Diag& lastDiag();
// API calls made since midnight Pacific time (when Google resets the quota); each costs 1 unit.
uint32_t unitsToday(int64_t now);

}  // namespace yt
