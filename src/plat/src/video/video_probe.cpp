#include "video/video_probe.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

namespace plat::video {

namespace {

bool digit(char c) {
    return c >= '0' && c <= '9';
}

// The first "WxH" in `line` with at least two digits on each side (so a codec
// tag like "0x31637661" is not taken for a size).
bool findSize(std::string_view line, int *w, int *h) {
    for (size_t i = 0; i < line.size(); ++i) {
        if (!digit(line[i]) || (i > 0 && (digit(line[i - 1]) || line[i - 1] == 'x')))
            continue;
        size_t a = i;
        while (a < line.size() && digit(line[a]))
            ++a;
        if (a - i < 2 || a >= line.size() || line[a] != 'x')
            continue;
        size_t b = a + 1;
        while (b < line.size() && digit(line[b]))
            ++b;
        if (b - a - 1 < 2 || (b < line.size() && (std::isalpha(static_cast<unsigned char>(line[b])))))
            continue;
        *w = std::stoi(std::string(line.substr(i, a - i)));
        *h = std::stoi(std::string(line.substr(a + 1, b - a - 1)));
        return true;
    }
    return false;
}

std::string_view lineAt(std::string_view s, size_t at) {
    const size_t b = s.rfind('\n', at);
    const size_t e = s.find('\n', at);
    const size_t from = b == std::string_view::npos ? 0 : b + 1;
    return s.substr(from, (e == std::string_view::npos ? s.size() : e) - from);
}

} // namespace

Probe parseProbe(std::string_view s) {
    Probe p;
    if (const size_t at = s.find("Duration:"); at != std::string_view::npos) {
        int h = 0, m = 0, sec = 0, cs = 0;
        if (std::sscanf(std::string(s.substr(at + 9, 32)).c_str(), " %d:%d:%d.%d", &h, &m, &sec, &cs) == 4)
            p.durationMs = ((int64_t(h) * 60 + m) * 60 + sec) * 1000 + int64_t(cs) * 10;
    }
    p.audio = s.find("Audio:") != std::string_view::npos;
    const size_t v = s.find("Video:");
    if (v == std::string_view::npos || !findSize(lineAt(s, v), &p.w, &p.h))
        return p;
    // Side data of that stream: the lines after it, up to the next "Stream #".
    size_t end = s.find("Stream #", v);
    if (end == std::string_view::npos)
        end = s.size();
    const std::string_view after = s.substr(v, end - v);
    if (const size_t r = after.find("rotation of"); r != std::string_view::npos) {
        double deg = 0;
        if (std::sscanf(std::string(after.substr(r + 11, 16)).c_str(), " %lf", &deg) == 1) {
            const long q = std::lround(deg / 90.0);
            if (q % 2 != 0)
                std::swap(p.w, p.h);
        }
    }
    return p;
}

void fitDecodeSize(int w, int h, int maxW, int maxH, int *outW, int *outH) {
    *outW = *outH = 0;
    if (w <= 0 || h <= 0)
        return;
    const double s = std::min({1.0, double(maxW) / w, double(maxH) / h});
    *outW          = std::max(2, int(std::lround(w * s / 2)) * 2);
    *outH          = std::max(2, int(std::lround(h * s / 2)) * 2);
}

} // namespace plat::video
