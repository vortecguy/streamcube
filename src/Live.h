// What StreamCube knows about the channel's live stream, and how YouTube's answers are read into it.
// No hardware or network code here, so the host tests cover all of it.
//
// Three YouTube Data API v3 calls feed it (each 1 quota unit), all trimmed with `fields=`:
//   liveBroadcasts.list  broadcastStatus=active, broadcastType=all  -> is anything live, which stream
//   liveStreams.list     id=<boundStreamId>                         -> ingest state, health, issues
//   videos.list          id=<broadcast id>                          -> viewers, likes, views
#pragma once

#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace live {

// The frame turns to stale after this long without a successful poll, and the numbers are crossed
// out after STALE_CROSS_S. A green frame must never stay up on old data.
constexpr uint32_t STALE_FRAME_S = 60;
constexpr uint32_t STALE_CROSS_S = 180;
// With nothing live, YouTube is asked only every 2 minutes, so data that old is still current.
constexpr uint32_t OFFLINE_GRACE_S = 120;

enum class Phase : uint8_t { Offline, Testing, Live };
enum class Health : uint8_t { NoData, Good, Ok, Bad };
enum class Severity : uint8_t { Info, Warning, Error };

struct Issue {
    Severity severity = Severity::Info;
    char label[16] = "";
};
constexpr int MAX_ISSUES = 4;

// The colour around the edge of the screen.
enum class Frame : uint8_t { None, Good, Ok, Bad, SignalLost, Preview, NoData, Stale };

// Viewer counts, at most one a minute, for the last 30 minutes.
// The last few minutes, one sample a minute: for the 5-minute change beside the graph.
struct ViewerHistory {
    static constexpr int N = 8;
    int64_t t[N] = {};
    int32_t v[N] = {};
    uint8_t count = 0;
    uint8_t head = 0;  // index of the oldest sample

    void clear() { count = head = 0; }
    int32_t at(int i) const { return v[(head + i) % N]; }  // 0 = oldest
    int64_t timeAt(int i) const { return t[(head + i) % N]; }
    void add(int64_t epoch, int32_t viewers) {
        if (count > 0 && epoch / 60 == timeAt(count - 1) / 60) {  // same minute: keep the newest
            const int last = (head + count - 1) % N;
            t[last] = epoch;
            v[last] = viewers;
            return;
        }
        if (count < N) {
            const int i = (head + count) % N;
            t[i] = epoch;
            v[i] = viewers;
            count++;
        } else {
            t[head] = epoch;
            v[head] = viewers;
            head = (head + 1) % N;
        }
    }
    // Change since about 5 minutes ago; false when there is no sample that old yet.
    bool change5(int32_t& out) const {
        if (count < 2) return false;
        const int64_t latest = timeAt(count - 1);
        for (int i = count - 2; i >= 0; i--) {
            if (latest - timeAt(i) >= 300 - 30) {
                out = at(count - 1) - at(i);
                return true;
            }
        }
        return false;
    }
};

// The viewer count for the graph: over the whole stream, or the last `windowS` seconds when set.
// N buckets of bucketS seconds each hold the average of the polls that fell in them. A whole-stream
// trend that fills up merges neighbouring buckets (doubling bucketS), so it always spans the stream;
// a windowed one drops its oldest buckets instead.
struct Trend {
    static constexpr int N = 64;
    static constexpr int32_t MIN_BUCKET_S = 20;  // one live poll
    int32_t windowS = 0;
    int64_t origin = 0;  // start of bucket 0; 0 = empty
    int32_t bucketS = MIN_BUCKET_S;
    int64_t sum[N] = {};
    uint16_t cnt[N] = {};
    int count = 0;  // buckets in use, from 0 up to the newest

    int32_t baseBucket() const {
        const int32_t b = windowS > 0 ? (windowS + N - 1) / N : MIN_BUCKET_S;
        return b < MIN_BUCKET_S ? MIN_BUCKET_S : b;
    }
    void clear() {
        origin = 0;
        count = 0;
        bucketS = baseBucket();
        memset(sum, 0, sizeof sum);
        memset(cnt, 0, sizeof cnt);
    }
    // Minutes of window, 0 for the whole stream. A change starts the graph over.
    void setWindow(int32_t seconds) {
        if (seconds == windowS) return;
        windowS = seconds;
        clear();
    }
    // Buckets in use at most: all N for the whole stream, just enough to span a window.
    int cap() const {
        if (windowS <= 0) return N;
        const int c = (int)((windowS + bucketS - 1) / bucketS);
        return c < 2 ? 2 : c > N ? N : c;
    }
    bool has(int i) const { return cnt[i] > 0; }
    float value(int i) const { return cnt[i] ? (float)sum[i] / cnt[i] : 0; }
    // `start`: when the stream began, if known. A whole-stream graph starts there, so one that
    // begins mid-stream (the cube restarted) shows the time it missed as a gap.
    void add(int64_t t, int32_t v, int64_t start = 0) {
        if (origin == 0) {
            bucketS = baseBucket();
            origin = windowS == 0 && start > 0 && start < t ? start : t;
        }
        if (t < origin) return;
        int64_t idx = (t - origin) / bucketS;
        while (idx >= cap()) {
            if (windowS > 0) {
                shift((int)(idx - cap() + 1));
            } else {
                merge();
            }
            idx = (t - origin) / bucketS;
        }
        sum[idx] += v;
        cnt[idx]++;
        if (idx + 1 > count) count = (int)idx + 1;
    }

private:
    void merge() {
        for (int i = 0; i < N / 2; i++) {
            sum[i] = sum[2 * i] + sum[2 * i + 1];
            cnt[i] = (uint16_t)(cnt[2 * i] + cnt[2 * i + 1]);
        }
        for (int i = N / 2; i < N; i++) {
            sum[i] = 0;
            cnt[i] = 0;
        }
        bucketS *= 2;
        count = (count + 1) / 2;
    }
    void shift(int k) {
        if (k >= N) {
            const int64_t o = origin + (int64_t)k * bucketS;
            clear();
            origin = o;
            return;
        }
        memmove(sum, sum + k, sizeof(sum[0]) * (N - k));
        memmove(cnt, cnt + k, sizeof(cnt[0]) * (N - k));
        for (int i = N - k; i < N; i++) {
            sum[i] = 0;
            cnt[i] = 0;
        }
        origin += (int64_t)k * bucketS;
        count = count > k ? count - k : 0;
    }
};

struct Broadcast {
    bool found = false;
    bool testing = false;
    char id[16] = "";
    char streamId[64] = "";
    char title[104] = "";    // snippet.title (YouTube allows 100 characters)
    int64_t startEpoch = 0;  // actualStartTime; 0 while testing
};

struct State {
    Phase phase = Phase::Offline;
    char broadcastId[16] = "";
    char streamId[64] = "";
    char title[104] = "";
    int64_t startEpoch = 0;
    // From liveStreams.
    bool haveStream = false;
    bool ingestActive = false;  // streamStatus "active": YouTube is receiving the encoder
    Health health = Health::NoData;
    char resolution[12] = "";   // "1080p60"
    Issue issues[MAX_ISSUES];
    uint8_t issueCount = 0;
    uint8_t errors = 0, warnings = 0, infos = 0;
    // From videos.
    bool haveStats = false;
    int32_t viewers = 0;
    int32_t likes = 0;
    int64_t views = 0;
    int32_t peak = 0;
    ViewerHistory history;  // recent minutes, for the 5-minute change
    Trend trend;            // the graph
    // The last stream that ended (kept in RAM only).
    bool haveLast = false;
    int32_t lastSeconds = 0;
    int32_t lastPeak = 0;
};

// ---- helpers ----

inline void copyStr(char* dst, size_t n, const char* src) {
    if (n == 0) return;
    if (src == nullptr) src = "";
    strncpy(dst, src, n - 1);
    dst[n - 1] = '\0';
}

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
inline int64_t daysFromCivil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

// "2026-12-13T19:01:02Z" or "2026-12-13T19:01:02.123Z" -> UTC seconds; 0 when malformed.
inline int64_t parseIso(const char* s) {
    if (s == nullptr) return 0;
    int y, mo, d, h, mi, se;
    if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) != 6) return 0;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 60) return 0;
    return daysFromCivil(y, (unsigned)mo, (unsigned)d) * 86400 + h * 3600 + mi * 60 + se;
}

// API numbers in JSON strings ("1284").
inline int64_t numberOf(JsonVariantConst v) {
    if (v.is<const char*>()) return atoll(v.as<const char*>());
    return v | (int64_t)0;
}

// A short label for each configuration issue type (docs: liveStreams/health_status_messages).
inline const char* issueLabel(const char* type) {
    static const char* const map[][2] = {
        {"bitrateLow", "BITRATE LOW"},       {"bitrateHigh", "BITRATE HIGH"},
        {"audioBitrateLow", "AUDIO LOW"},    {"audioBitrateHigh", "AUDIO HIGH"},
        {"audioCodec", "AUDIO CODEC"},       {"audioSampleRate", "SAMPLE RATE"},
        {"audioTooManyChannels", "AUDIO CHANNELS"},
        {"badContainer", "CONTAINER"},       {"frameRateHigh", "FPS TOO HIGH"},
        {"gopSizeLong", "KEYFRAMES LONG"},   {"gopSizeOver", "KEYFRAMES LONG"},
        {"gopSizeShort", "KEYFRAMES SHORT"}, {"openGop", "OPEN GOP"},
        {"multipleAudioStreams", "2+ AUDIO"}, {"multipleVideoStreams", "2+ VIDEO"},
        {"noAudioStream", "NO AUDIO"},       {"noVideoStream", "NO VIDEO"},
        {"videoCodec", "VIDEO CODEC"},       {"interlacedVideo", "INTERLACED"},
        {"videoIngestionStarved", "VIDEO STARVED"},
        {"videoIngestionFasterThanRealtime", "TOO FAST"},
        {"videoResolutionSuboptimal", "RESOLUTION"},
        {"videoResolutionUnsupported", "BAD RESOLUTION"},
    };
    if (type == nullptr) return "STREAM ISSUE";
    for (const auto& m : map)
        if (strcmp(type, m[0]) == 0) return m[1];
    const size_t n = strlen(type);
    if (n > 8 && strcmp(type + n - 8, "Mismatch") == 0) return "BACKUP DIFFERS";
    return "STREAM ISSUE";
}

inline Severity severityOf(const char* s) {
    if (s && strcmp(s, "error") == 0) return Severity::Error;
    if (s && strcmp(s, "warning") == 0) return Severity::Warning;
    return Severity::Info;
}

inline Health healthOf(const char* s) {
    if (s && strcmp(s, "good") == 0) return Health::Good;
    if (s && strcmp(s, "ok") == 0) return Health::Ok;
    if (s && strcmp(s, "bad") == 0) return Health::Bad;
    return Health::NoData;
}

// "1080p" + "60fps" -> "1080p60"; "variable" -> "".
inline void resolutionLabel(char* out, size_t n, const char* res, const char* fps) {
    out[0] = '\0';
    if (res == nullptr || res[0] == '\0') return;
    // A stream key set to "variable" takes any resolution, and the API never says which one arrives.
    if (strcmp(res, "variable") == 0) {
        copyStr(out, n, "AUTO");
        return;
    }
    char rate[4] = "";
    if (fps && strncmp(fps, "60", 2) == 0) copyStr(rate, sizeof rate, "60");
    else if (fps && strncmp(fps, "30", 2) == 0) copyStr(rate, sizeof rate, "30");
    snprintf(out, n, "%s%s", res, rate);
}

// ---- fields= values and parse filters ----

constexpr const char* BROADCAST_FIELDS =
    "items(id,snippet(title,actualStartTime),status(lifeCycleStatus),contentDetails(boundStreamId))";
constexpr const char* STREAM_FIELDS =
    "items(status(streamStatus,healthStatus(status,configurationIssues(type,severity))),cdn(resolution,frameRate))";
constexpr const char* VIDEO_FIELDS = "items(liveStreamingDetails(concurrentViewers),statistics(viewCount,likeCount))";

// Picks the broadcast to show from a liveBroadcasts.list answer: a live one first, else one in testing.
inline bool parseBroadcasts(JsonVariantConst doc, Broadcast& out) {
    out = Broadcast();
    int best = 0;  // 2 live, 1 testing
    for (JsonVariantConst item : doc["items"].as<JsonArrayConst>()) {
        const char* life = item["status"]["lifeCycleStatus"] | "";
        int rank = 0;
        if (strcmp(life, "live") == 0 || strcmp(life, "liveStarting") == 0) rank = 2;
        else if (strcmp(life, "testing") == 0 || strcmp(life, "testStarting") == 0) rank = 1;
        if (rank <= best) continue;
        best = rank;
        out.found = true;
        out.testing = rank == 1;
        copyStr(out.id, sizeof out.id, item["id"] | "");
        copyStr(out.streamId, sizeof out.streamId, item["contentDetails"]["boundStreamId"] | "");
        copyStr(out.title, sizeof out.title, item["snippet"]["title"] | "");
        out.startEpoch = parseIso(item["snippet"]["actualStartTime"] | "");
    }
    return out.found;
}

// Reads a liveStreams.list answer into `s`. False when the stream was not in the answer.
inline bool parseStream(JsonVariantConst doc, State& s) {
    JsonVariantConst item = doc["items"][0];
    if (item.isNull()) {
        s.haveStream = false;
        return false;
    }
    s.haveStream = true;
    JsonVariantConst st = item["status"];
    const char* status = st["streamStatus"] | "";
    s.ingestActive = strcmp(status, "active") == 0;
    s.health = healthOf(st["healthStatus"]["status"] | "");
    resolutionLabel(s.resolution, sizeof s.resolution, item["cdn"]["resolution"] | "", item["cdn"]["frameRate"] | "");
    s.issueCount = s.errors = s.warnings = s.infos = 0;
    // Errors first, then warnings, then info, so the most important ones are kept and cycled first.
    for (int pass = 2; pass >= 0; pass--) {
        for (JsonVariantConst ci : st["healthStatus"]["configurationIssues"].as<JsonArrayConst>()) {
            const Severity sev = severityOf(ci["severity"] | "");
            if ((int)sev != pass) continue;
            if (sev == Severity::Error) s.errors++;
            else if (sev == Severity::Warning) s.warnings++;
            else s.infos++;
            if (s.issueCount < MAX_ISSUES) {
                Issue& is = s.issues[s.issueCount++];
                is.severity = sev;
                copyStr(is.label, sizeof is.label, issueLabel(ci["type"] | ""));
            }
        }
    }
    return true;
}

// Reads a videos.list answer into `s` and adds the viewer count to the history.
inline bool parseVideo(JsonVariantConst doc, int64_t now, State& s) {
    JsonVariantConst item = doc["items"][0];
    if (item.isNull()) return false;
    JsonVariantConst cv = item["liveStreamingDetails"]["concurrentViewers"];
    s.haveStats = true;
    s.viewers = cv.isNull() ? 0 : (int32_t)numberOf(cv);  // absent when nobody is watching
    s.views = numberOf(item["statistics"]["viewCount"]);
    s.likes = (int32_t)numberOf(item["statistics"]["likeCount"]);
    if (s.viewers > s.peak) s.peak = s.viewers;
    if (now > 0) {
        s.history.add(now, s.viewers);
        s.trend.add(now, s.viewers, s.startEpoch);
    }
    return true;
}

// Takes a new broadcast answer. A different broadcast starts a fresh state; an ended one keeps a summary.
inline void applyBroadcast(const Broadcast& b, int64_t now, State& s) {
    if (!b.found) {
        if (s.phase == Phase::Live && s.startEpoch > 0 && now > s.startEpoch) {
            s.haveLast = true;
            s.lastSeconds = (int32_t)(now - s.startEpoch);
            s.lastPeak = s.peak;
        }
        State keep;
        keep.haveLast = s.haveLast;
        keep.lastSeconds = s.lastSeconds;
        keep.lastPeak = s.lastPeak;
        keep.trend.setWindow(s.trend.windowS);
        s = keep;
        return;
    }
    if (strcmp(b.id, s.broadcastId) != 0) {
        State fresh;
        fresh.haveLast = s.haveLast;
        fresh.lastSeconds = s.lastSeconds;
        fresh.lastPeak = s.lastPeak;
        fresh.trend.setWindow(s.trend.windowS);
        s = fresh;
        copyStr(s.broadcastId, sizeof s.broadcastId, b.id);
    }
    s.phase = b.testing ? Phase::Testing : Phase::Live;
    copyStr(s.streamId, sizeof s.streamId, b.streamId);
    copyStr(s.title, sizeof s.title, b.title);  // it can be renamed mid-stream
    s.startEpoch = b.startEpoch;
}

// When data of this age counts as old (dashed frame) and as too old to show (crossed out).
inline uint32_t staleFrameAt(const State& s) { return STALE_FRAME_S + (s.phase == Phase::Offline ? OFFLINE_GRACE_S : 0); }
inline uint32_t staleCrossAt(const State& s) { return STALE_CROSS_S + (s.phase == Phase::Offline ? OFFLINE_GRACE_S : 0); }

// `dataAge`: seconds since the last successful poll.
inline Frame frameFor(const State& s, uint32_t dataAge) {
    if (dataAge >= staleFrameAt(s)) return Frame::Stale;
    if (s.phase == Phase::Offline) return Frame::None;
    if (s.phase == Phase::Testing) return Frame::Preview;
    if (!s.haveStream) return Frame::NoData;
    if (!s.ingestActive) return Frame::SignalLost;
    switch (s.health) {
        case Health::Good: return Frame::Good;
        case Health::Ok: return Frame::Ok;
        case Health::Bad: return Frame::Bad;
        default: return Frame::NoData;
    }
}

}  // namespace live
