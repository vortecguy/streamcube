// Host tests for Live.h: parsing YouTube's answers, the frame colour, issue labels, viewer history.
// make -C test/host test
#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>

#include "Live.h"

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                 \
        }                                                               \
    } while (0)

static JsonDocument parse(const char* json) {
    JsonDocument d;
    if (deserializeJson(d, json)) printf("bad test JSON\n");
    return d;
}

static void testIso() {
    CHECK(live::parseIso("1970-01-01T00:00:00Z") == 0);
    CHECK(live::parseIso("2026-12-13T19:01:02Z") == 1797188462);
    CHECK(live::parseIso("2026-12-13T19:01:02.123Z") == 1797188462);
    CHECK(live::parseIso("") == 0);
    CHECK(live::parseIso("garbage") == 0);
}

static void testBroadcasts() {
    live::Broadcast b;
    CHECK(!live::parseBroadcasts(parse("{\"items\":[]}"), b));
    CHECK(!live::parseBroadcasts(parse("{}"), b));
    // A testing broadcast and a live one: the live one wins, whatever the order.
    const char* two =
        "{\"items\":[{\"id\":\"T1\",\"status\":{\"lifeCycleStatus\":\"testing\"},\"contentDetails\":{\"boundStreamId\":\"S1\"}},"
        "{\"id\":\"L1\",\"snippet\":{\"actualStartTime\":\"2026-12-13T19:01:02Z\"},\"status\":{\"lifeCycleStatus\":\"live\"},"
        "\"contentDetails\":{\"boundStreamId\":\"S2\"}}]}";
    CHECK(live::parseBroadcasts(parse(two), b));
    CHECK(!b.testing);
    CHECK(strcmp(b.id, "L1") == 0);
    CHECK(strcmp(b.streamId, "S2") == 0);
    CHECK(b.startEpoch == 1797188462);
    const char* test = "{\"items\":[{\"id\":\"T1\",\"status\":{\"lifeCycleStatus\":\"testing\"},\"contentDetails\":{}}]}";
    CHECK(live::parseBroadcasts(parse(test), b));
    CHECK(b.testing);
    CHECK(b.streamId[0] == '\0');
    // The title is kept, and a long one is cut to fit.
    CHECK(live::parseBroadcasts(parse("{\"items\":[{\"id\":\"T1\",\"snippet\":{\"title\":\"My stream\"},"
                                      "\"status\":{\"lifeCycleStatus\":\"live\"}}]}"), b));
    CHECK(strcmp(b.title, "My stream") == 0);
    {
        live::State st;
        live::applyBroadcast(b, 1000, st);
        CHECK(strcmp(st.title, "My stream") == 0);
    }
    // A finished broadcast is not shown.
    CHECK(!live::parseBroadcasts(parse("{\"items\":[{\"id\":\"C1\",\"status\":{\"lifeCycleStatus\":\"complete\"}}]}"), b));
}

static void testStream() {
    live::State s;
    const char* json =
        "{\"items\":[{\"status\":{\"streamStatus\":\"active\",\"healthStatus\":{\"status\":\"bad\",\"configurationIssues\":["
        "{\"type\":\"bitrateLow\",\"severity\":\"warning\"},"
        "{\"type\":\"audioCodec\",\"severity\":\"error\"},"
        "{\"type\":\"videoResolutionSuboptimal\",\"severity\":\"info\"},"
        "{\"type\":\"framerateMismatch\",\"severity\":\"warning\"},"
        "{\"type\":\"someNewType\",\"severity\":\"warning\"}]}},"
        "\"cdn\":{\"resolution\":\"1080p\",\"frameRate\":\"60fps\"}}]}";
    CHECK(live::parseStream(parse(json), s));
    CHECK(s.haveStream && s.ingestActive);
    CHECK(s.health == live::Health::Bad);
    CHECK(strcmp(s.resolution, "1080p60") == 0);
    CHECK(s.errors == 1 && s.warnings == 3 && s.infos == 1);
    CHECK(s.issueCount == live::MAX_ISSUES);
    CHECK(s.issues[0].severity == live::Severity::Error);  // errors sorted first
    CHECK(strcmp(s.issues[0].label, "AUDIO CODEC") == 0);
    CHECK(strcmp(s.issues[1].label, "BITRATE LOW") == 0);
    CHECK(strcmp(s.issues[2].label, "BACKUP DIFFERS") == 0);
    CHECK(strcmp(s.issues[3].label, "STREAM ISSUE") == 0);
    // A second answer replaces the issues rather than adding to them.
    CHECK(live::parseStream(parse("{\"items\":[{\"status\":{\"streamStatus\":\"inactive\",\"healthStatus\":{\"status\":\"noData\"}},"
                                  "\"cdn\":{\"resolution\":\"variable\",\"frameRate\":\"variable\"}}]}"),
                            s));
    CHECK(!s.ingestActive);
    CHECK(s.health == live::Health::NoData);
    CHECK(s.issueCount == 0 && s.errors == 0);
    CHECK(strcmp(s.resolution, "AUTO") == 0);
    CHECK(!live::parseStream(parse("{\"items\":[]}"), s));
    CHECK(!s.haveStream);
}

static void testVideo() {
    live::State s;
    CHECK(live::parseVideo(parse("{\"items\":[{\"liveStreamingDetails\":{\"concurrentViewers\":\"1284\"},"
                                 "\"statistics\":{\"viewCount\":\"9830\",\"likeCount\":\"412\"}}]}"),
                           1000, s));
    CHECK(s.viewers == 1284 && s.views == 9830 && s.likes == 412 && s.peak == 1284);
    // No viewers: YouTube leaves concurrentViewers out.
    CHECK(live::parseVideo(parse("{\"items\":[{\"liveStreamingDetails\":{},\"statistics\":{\"viewCount\":\"9831\"}}]}"), 1100, s));
    CHECK(s.viewers == 0 && s.peak == 1284 && s.likes == 0);
    CHECK(s.history.count == 2);
    CHECK(!live::parseVideo(parse("{\"items\":[]}"), 1200, s));
}

static void testTrend() {
    // Whole stream: 3 hours of polls every 20 s always fit, oldest at the left.
    live::Trend t;
    const int64_t start = 100000;
    for (int64_t s = 0; s <= 3 * 3600; s += 20) t.add(start + s, (int32_t)(s / 60), start);
    CHECK(t.origin == start);
    CHECK(t.count > live::Trend::N / 2 && t.count <= live::Trend::N);
    CHECK(t.bucketS * t.count >= 3 * 3600);
    CHECK(t.has(0) && t.value(0) < 5);
    CHECK(t.value(t.count - 1) > 170);
    // Joined mid-stream: the missed part is an empty gap, not squeezed away.
    live::Trend late;
    late.add(start + 3600, 50, start);
    CHECK(late.origin == start && !late.has(0) && late.count >= 2 && late.has(late.count - 1));
    // A 15-minute window: old buckets fall off, the span stays about 15 minutes.
    live::Trend w;
    w.setWindow(15 * 60);
    for (int64_t s = 0; s <= 3600; s += 20) w.add(start + s, (int32_t)s, start);
    CHECK(w.origin >= start + 3600 - 15 * 60 - w.bucketS);
    CHECK(w.has(w.count - 1) && w.value(w.count - 1) >= 3600 - 20);
    // A gap longer than the window empties it.
    w.add(start + 3 * 3600, 7, start);
    CHECK(w.count >= 1 && w.has(w.count - 1) && w.value(w.count - 1) == 7);
    int used = 0;
    for (int i = 0; i < w.count; i++) used += w.has(i);
    CHECK(used == 1);
    // Changing the window starts over; a new broadcast keeps the window.
    w.setWindow(0);
    CHECK(w.count == 0 && w.origin == 0);
    live::State st;
    st.trend.setWindow(600);
    live::Broadcast b;
    b.found = true;
    live::copyStr(b.id, sizeof b.id, "NEW1");
    live::applyBroadcast(b, start, st);
    CHECK(st.trend.windowS == 600);
}

static void testHistory() {
    live::ViewerHistory h;
    int32_t d;
    CHECK(!h.change5(d));
    h.add(60 * 100, 10);
    h.add(60 * 100 + 20, 12);  // same minute: replaces
    CHECK(h.count == 1 && h.at(0) == 12);
    for (int m = 1; m <= 40; m++) h.add(60 * (100 + m), 12 + m);
    CHECK(h.count == live::ViewerHistory::N);
    CHECK(h.at(h.count - 1) == 52);
    CHECK(h.at(0) == 52 - (live::ViewerHistory::N - 1));
    CHECK(h.change5(d) && d == 5);
}

static void testFrame() {
    live::State s;
    CHECK(live::frameFor(s, 0) == live::Frame::None);
    CHECK(live::frameFor(s, 100) == live::Frame::None);  // offline polls are 2 minutes apart: not stale yet
    CHECK(live::frameFor(s, live::STALE_FRAME_S + live::OFFLINE_GRACE_S) == live::Frame::Stale);
    s.phase = live::Phase::Live;
    CHECK(live::frameFor(s, 0) == live::Frame::NoData);
    s.haveStream = true;
    CHECK(live::frameFor(s, 0) == live::Frame::SignalLost);
    s.ingestActive = true;
    s.health = live::Health::Good;
    CHECK(live::frameFor(s, 0) == live::Frame::Good);
    s.health = live::Health::Ok;
    CHECK(live::frameFor(s, 0) == live::Frame::Ok);
    s.health = live::Health::Bad;
    CHECK(live::frameFor(s, 0) == live::Frame::Bad);
    // Never green on old data.
    s.health = live::Health::Good;
    CHECK(live::frameFor(s, live::STALE_FRAME_S) == live::Frame::Stale);
    s.phase = live::Phase::Testing;
    CHECK(live::frameFor(s, 0) == live::Frame::Preview);
}

static void testApplyBroadcast() {
    live::State s;
    live::Broadcast b;
    b.found = true;
    live::copyStr(b.id, sizeof b.id, "L1");
    live::copyStr(b.streamId, sizeof b.streamId, "S1");
    b.startEpoch = 1000;
    live::applyBroadcast(b, 1100, s);
    CHECK(s.phase == live::Phase::Live && strcmp(s.broadcastId, "L1") == 0);
    s.peak = 77;
    s.history.add(1100, 77);
    live::applyBroadcast(b, 1200, s);  // same broadcast: history kept
    CHECK(s.history.count == 1 && s.peak == 77);
    live::Broadcast none;
    live::applyBroadcast(none, 1000 + 2 * 3600, s);  // ended: summary kept
    CHECK(s.phase == live::Phase::Offline);
    CHECK(s.haveLast && s.lastSeconds == 2 * 3600 && s.lastPeak == 77);
    CHECK(s.history.count == 0 && s.broadcastId[0] == '\0');
    live::copyStr(b.id, sizeof b.id, "L2");
    live::applyBroadcast(b, 9000, s);  // a new one starts fresh, but remembers the last summary
    CHECK(s.phase == live::Phase::Live && s.peak == 0 && s.haveLast);
}

static void testLabels() {
    CHECK(strcmp(live::issueLabel("openGop"), "OPEN GOP") == 0);
    CHECK(strcmp(live::issueLabel("gopSizeOver"), "KEYFRAMES LONG") == 0);
    CHECK(strcmp(live::issueLabel("audioStereoMismatch"), "BACKUP DIFFERS") == 0);
    CHECK(strcmp(live::issueLabel(nullptr), "STREAM ISSUE") == 0);
    for (const char* t : {"audioTooManyChannels", "videoIngestionFasterThanRealtime", "videoResolutionUnsupported",
                          "keyframesShortWhatever"})
        CHECK(strlen(live::issueLabel(t)) < sizeof(live::Issue::label));
}

int main() {
    testIso();
    testBroadcasts();
    testStream();
    testVideo();
    testHistory();
    testTrend();
    testFrame();
    testApplyBroadcast();
    testLabels();
    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
