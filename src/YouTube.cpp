#include "YouTube.h"

#include <ArduinoJson.h>

#include <ESP8266HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecureBearSSL.h>

#include "RootCAs.h"
#include "Settings.h"
#include "Thumb.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef YT_CLIENT_ID
#define YT_CLIENT_ID ""
#define YT_CLIENT_SECRET ""
#endif

namespace yt {
namespace {

constexpr const char* SCOPE = "https://www.googleapis.com/auth/youtube.readonly";
constexpr const char* OAUTH = "https://oauth2.googleapis.com";
constexpr const char* API = "https://youtube.googleapis.com/youtube/v3";
constexpr size_t MAX_BODY = 6144;  // every answer used is far smaller (fields= trims them)

Diag diag;
String accessToken;

// The client from the settings page, else the one built in from include/secrets.h.
String clientId() { return settings.ytClientId.length() ? settings.ytClientId : String(YT_CLIENT_ID); }
String clientSecret() { return settings.ytClientId.length() ? settings.ytClientSecret : String(YT_CLIENT_SECRET); }
uint32_t accessExpiresMs = 0;
uint32_t units = 0;
int64_t unitsDay = -1;

// One HTTPS connection, kept open across requests to the same host. Freed as a whole, so nothing is
// held between polls and the screen gets its drawing buffer back.
struct Conn {
    BearSSL::X509List* anchors;
    BearSSL::WiFiClientSecure secure;
    HTTPClient http;
    Conn() {
        diag = Diag();
        diag.heapBefore = ESP.getFreeHeap();
        diag.maxBlockBefore = ESP.getMaxFreeBlockSize();
        anchors = new BearSSL::X509List(GOOGLE_ROOT_CAS);
        secure.setTrustAnchors(anchors);
        // Google does not negotiate a smaller record size (MFLN), but measured it never sends a record
        // above ~4.2 KB here: the certificate chain is the largest (4175 bytes) and answers come in
        // ~1.4 KB records. The full 16 KB buffer left ~5 KB of heap mid-handshake and failed now and
        // then, so 6 KB it is; a failure is simply retried.
        diag.tlsBuffer = 6144 + 325;
        secure.setBufferSizes(diag.tlsBuffer, 512);
        secure.setTimeout(15);
        http.setTimeout(15000);
        http.setReuse(true);
    }
    ~Conn() {
        http.end();
        secure.stop();
        delete anchors;
    }
};

String urlEncode(const String& s) {
    static const char hex[] = "0123456789ABCDEF";
    String out;
    out.reserve(s.length() + 16);
    for (size_t i = 0; i < s.length(); i++) {
        const char c = s[i];
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += c;
        } else {
            out += '%';
            out += hex[(c >> 4) & 0xF];
            out += hex[c & 0xF];
        }
    }
    return out;
}

// One request on `c`. Fills `body` (when it is not too big) and returns the HTTP status, or <= 0.
int request(Conn& c, const char* step, const String& url, const String* form, const String& bearer, String& body) {
    diag.step = step;
    body = "";
    if (!c.http.begin(c.secure, url)) return -1;
    c.http.addHeader("Accept", "application/json");
    c.http.setUserAgent("StreamCube/" STREAMCUBE_VERSION);
    if (bearer.length()) c.http.addHeader("Authorization", String("Bearer ") + bearer);
    int status;
    if (form) {
        c.http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        status = c.http.POST(*form);
    } else {
        status = c.http.GET();
    }
    diag.heapDuring = ESP.getFreeHeap();
    diag.httpStatus = status;
    diag.sslError = c.secure.getLastSSLError();
    if (status > 0) {
        const int size = c.http.getSize();
        if (size < 0 || (size_t)size <= MAX_BODY) body = c.http.getString();
        diag.bodyBytes = body.length();
        if (body.length() > MAX_BODY) body = "";
    }
    c.http.end();  // the connection stays open for the next request (keep-alive)
    return status;
}

void countUnit(int64_t now) {
    // Google resets the quota at midnight Pacific; standard time is close enough for a counter.
    const int64_t day = now > 0 ? (now - 8 * 3600) / 86400 : 0;
    if (day != unitsDay) {
        unitsDay = day;
        units = 0;
    }
    units++;
}

// Google's OAuth errors come as {"error": "authorization_pending"}.
Result oauthError(const String& body, Result otherwise) {
    JsonDocument d;
    if (deserializeJson(d, body)) return otherwise;
    const char* e = d["error"] | "";
    if (strcmp(e, "authorization_pending") == 0) return Result::Pending;
    if (strcmp(e, "slow_down") == 0) return Result::SlowDown;
    if (strcmp(e, "access_denied") == 0) return Result::Denied;
    if (strcmp(e, "expired_token") == 0) return Result::Expired;
    if (strcmp(e, "invalid_grant") == 0) return Result::Revoked;
    if (strcmp(e, "invalid_client") == 0 || strcmp(e, "unauthorized_client") == 0) return Result::BadClient;
    return otherwise;
}

Result ensureAccess(const String& refresh) {
    if (refresh.length() == 0) return Result::Revoked;
    if (accessToken.length() && (int32_t)(accessExpiresMs - millis()) > 60000) return Result::Ok;
    accessToken = "";
    Conn c;
    const String form = String("client_id=") + urlEncode(clientId()) + "&client_secret=" + urlEncode(clientSecret()) +
                        "&refresh_token=" + urlEncode(refresh) + "&grant_type=refresh_token";
    String body;
    const int status = request(c, "refresh", String(OAUTH) + "/token", &form, "", body);
    if (status <= 0) return Result::NetworkError;
    if (status != 200) return oauthError(body, Result::ServerError);
    JsonDocument d;
    if (deserializeJson(d, body)) return Result::ServerError;
    accessToken = d["access_token"] | "";
    const uint32_t expires = d["expires_in"] | 3599;
    accessExpiresMs = millis() + expires * 1000UL;
    return accessToken.length() ? Result::Ok : Result::ServerError;
}

// A YouTube API GET; parses the answer into `doc`.
Result apiGet(Conn& c, const char* step, const String& path, int64_t now, JsonDocument& doc) {
    String body;
    const int status = request(c, step, String(API) + path, nullptr, accessToken, body);
    if (status <= 0) return Result::NetworkError;
    countUnit(now);
    if (status == 401) {
        accessToken = "";
        return Result::Unauthorized;
    }
    if (status == 403 && body.indexOf("quotaExceeded") >= 0) return Result::Quota;
    if (status != 200) return Result::ServerError;
    return deserializeJson(doc, body) ? Result::ServerError : Result::Ok;
}

}  // namespace

bool haveClient() {
    const String id = clientId(), secret = clientSecret();
    return id.length() > 0 && secret.length() > 0 && id.indexOf("xxxx") < 0;
}

Result startSignIn(DeviceCode& out) {
    if (!haveClient()) return Result::NoClient;
    Conn c;
    const String form = String("client_id=") + urlEncode(clientId()) + "&scope=" + urlEncode(SCOPE);
    String body;
    const int status = request(c, "device/code", String(OAUTH) + "/device/code", &form, "", body);
    if (status <= 0) return Result::NetworkError;
    if (status != 200) return oauthError(body, Result::ServerError);
    JsonDocument d;
    if (deserializeJson(d, body)) return Result::ServerError;
    out.deviceCode = d["device_code"] | "";
    out.userCode = d["user_code"] | "";
    out.url = d["verification_url"] | (d["verification_uri"] | "https://www.google.com/device");
    out.intervalMs = (uint32_t)(d["interval"] | 5) * 1000UL;
    out.expiresAtMs = millis() + (uint32_t)(d["expires_in"] | 1800) * 1000UL;
    return out.deviceCode.length() && out.userCode.length() ? Result::Ok : Result::ServerError;
}

Result pollSignIn(const DeviceCode& dc, String& refreshToken) {
    Conn c;
    const String form = String("client_id=") + urlEncode(clientId()) + "&client_secret=" + urlEncode(clientSecret()) +
                        "&device_code=" + urlEncode(dc.deviceCode) +
                        "&grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code";
    String body;
    const int status = request(c, "token", String(OAUTH) + "/token", &form, "", body);
    if (status <= 0) return Result::NetworkError;
    if (status != 200) return oauthError(body, Result::ServerError);
    JsonDocument d;
    if (deserializeJson(d, body)) return Result::ServerError;
    refreshToken = d["refresh_token"] | "";
    accessToken = d["access_token"] | "";
    accessExpiresMs = millis() + (uint32_t)(d["expires_in"] | 3599) * 1000UL;
    return refreshToken.length() ? Result::Ok : Result::ServerError;
}

Result fetchChannelTitle(const String& refreshToken, String& title) {
    Result r = ensureAccess(refreshToken);
    if (r != Result::Ok) return r;
    Conn c;
    JsonDocument d;
    r = apiGet(c, "channels", "/channels?part=snippet&mine=true&fields=items(snippet(title))", 0, d);
    if (r == Result::Ok) title = d["items"][0]["snippet"]["title"] | "";
    return r;
}

Result poll(const String& refreshToken, bool findBroadcast, int64_t now, live::State& state) {
    Result r = ensureAccess(refreshToken);
    if (r != Result::Ok) return r;
    Conn c;
    JsonDocument d;
    if (findBroadcast || state.phase == live::Phase::Offline) {
        // broadcastType=all: the default ("event") would miss the channel's "Stream now" broadcast.
        r = apiGet(c, "liveBroadcasts",
                   String("/liveBroadcasts?part=id,snippet,status,contentDetails&broadcastStatus=active"
                          "&broadcastType=all&maxResults=10&fields=") + live::BROADCAST_FIELDS,
                   now, d);
        if (r != Result::Ok) return r;
        live::Broadcast b;
        live::parseBroadcasts(d, b);
        live::applyBroadcast(b, now, state);
        if (!b.found) return Result::Ok;
    }
    if (state.streamId[0]) {
        d.clear();
        r = apiGet(c, "liveStreams",
                   String("/liveStreams?part=status,cdn&id=") + state.streamId + "&fields=" + live::STREAM_FIELDS, now, d);
        if (r != Result::Ok) return r;
        live::parseStream(d, state);
    } else {
        state.haveStream = false;
    }
    d.clear();
    r = apiGet(c, "videos",
               String("/videos?part=liveStreamingDetails,statistics&id=") + state.broadcastId + "&fields=" + live::VIDEO_FIELDS,
               now, d);
    if (r != Result::Ok) return r;
    live::parseVideo(d, now, state);
    return Result::Ok;
}

namespace {

// The JPEG straight from the connection, never more than the response's length.
struct BodyReader {
    Stream* s;
    int32_t left;
};

size_t readBody(void* ctx, uint8_t* buf, size_t n) {
    BodyReader* r = static_cast<BodyReader*>(ctx);
    if (r->left <= 0) return 0;
    if ((int32_t)n > r->left) n = r->left;
    size_t got = 0;
    if (buf) {
        got = r->s->readBytes(buf, n);
    } else {
        uint8_t skip[64];
        while (got < n) {
            const size_t step = n - got < sizeof skip ? n - got : sizeof skip;
            const size_t k = r->s->readBytes(skip, step);
            if (k == 0) break;
            got += k;
        }
    }
    r->left -= got;
    return got;
}

}  // namespace

namespace {

bool writeRow(void* ctx, int16_t y, const uint16_t* px) {
    File* f = static_cast<File*>(ctx);
    return f->seek((uint32_t)y * thumb::ROW_BYTES) && f->write(reinterpret_cast<const uint8_t*>(px), thumb::ROW_BYTES) == thumb::ROW_BYTES;
}

}  // namespace

Result fetchThumbnail(const char* videoId, const char* path, String& etag, bool& changed) {
    changed = false;
    if (!videoId[0]) return Result::ServerError;
    Conn c;
    static const char* const names[] = {"mqdefault_live.jpg", "mqdefault.jpg"};
    static const char* keep[] = {"ETag"};
    for (const char* name : names) {
        diag.step = "thumbnail";
        if (!c.http.begin(c.secure, String("https://i.ytimg.com/vi/") + videoId + "/" + name)) return Result::NetworkError;
        c.http.setUserAgent("StreamCube/" STREAMCUBE_VERSION);
        c.http.collectHeaders(keep, 1);
        if (etag.length()) c.http.addHeader("If-None-Match", etag);
        const int status = c.http.GET();
        diag.heapDuring = ESP.getFreeHeap();
        diag.httpStatus = status;
        diag.sslError = c.secure.getLastSSLError();
        if (status <= 0) return Result::NetworkError;
        if (status == 304) return Result::Ok;  // the same frame as last time
        if (status == 404) {
            c.http.getString();  // a small error page: read it so the connection can be reused
            c.http.end();
            continue;  // no live frame yet: the set thumbnail instead
        }
        const int size = c.http.getSize();
        if (status != 200 || size <= 0 || size > 64 * 1024) return Result::ServerError;
        diag.bodyBytes = size;
        // Written to a new file first, so a broken download never replaces a good picture.
        const String tmp = String(path) + ".new";
        File f = LittleFS.open(tmp, "w");
        if (!f) return Result::ServerError;
        BodyReader r{c.http.getStreamPtr(), size};
        const bool ok = thumb::decode(readBody, &r, writeRow, &f);
        f.close();
        if (!ok) {
            LittleFS.remove(tmp);
            return Result::ServerError;
        }
        LittleFS.remove(path);
        if (!LittleFS.rename(tmp, path)) return Result::ServerError;
        etag = c.http.header("ETag");
        changed = true;
        return Result::Ok;
    }
    return Result::ServerError;
}

void forget() {
    accessToken = "";
    accessExpiresMs = 0;
}

const char* describe(Result r) {
    switch (r) {
        case Result::Ok: return "connected";
        case Result::Pending: return "waiting for approval";
        case Result::SlowDown: return "polling too fast";
        case Result::Denied: return "sign-in cancelled";
        case Result::Expired: return "sign-in code expired";
        case Result::Revoked: return "sign-in no longer valid";
        case Result::Unauthorized: return "access token refused";
        case Result::Quota: return "daily YouTube quota used up";
        case Result::NoClient: return "YouTube app not set up yet";
        case Result::BadClient: return "Google rejected the client ID or secret";
        case Result::NetworkError: return "cannot reach Google";
        default: return "unexpected answer from Google";
    }
}

const Diag& lastDiag() { return diag; }

uint32_t unitsToday(int64_t now) {
    const int64_t day = now > 0 ? (now - 8 * 3600) / 86400 : 0;
    return day == unitsDay ? units : 0;
}

}  // namespace yt
