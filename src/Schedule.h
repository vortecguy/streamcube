// Night dimming window. Times are minutes after local midnight; the window may wrap past midnight.
#pragma once

inline bool inDailyWindow(int minute, int start, int end) {
    if (start == end) return false;  // an empty window, not "all day"
    return start < end ? (minute >= start && minute < end) : (minute >= start || minute < end);
}

// "22:30" -> 1350; anything malformed -> fallback.
inline int parseClockMinutes(const char* s, int fallback) {
    if (s == nullptr) return fallback;
    int h = 0, m = 0, i = 0, digits = 0;
    while (s[i] >= '0' && s[i] <= '9' && digits < 2) { h = h * 10 + (s[i++] - '0'); digits++; }
    if (digits == 0 || s[i] != ':') return fallback;
    i++;
    digits = 0;
    while (s[i] >= '0' && s[i] <= '9' && digits < 2) { m = m * 10 + (s[i++] - '0'); digits++; }
    if (digits != 2 || s[i] != '\0' || h > 23 || m > 59) return fallback;
    return h * 60 + m;
}
