// What `ffmpeg -i <file>` prints about a video (its banner on stderr), and
// the size the Linux player decodes it at. Pure functions, every OS (tests).
#pragma once

#include <cstdint>
#include <string_view>

namespace plat::video {

struct Probe {
    int     w = 0, h = 0;     // the picture as shown (rotation applied); 0 = no video
    int64_t durationMs = 0;   // 0 = unknown
    bool    audio      = false;
};

// Reads "Duration: 00:01:02.50", the first "Video: …, 1920x1080 …" stream
// (a ±90° "rotation of" in its side data swaps w and h, as ffmpeg's
// autorotation does when decoding) and whether any "Audio:" stream exists.
Probe parseProbe(std::string_view banner);

// The decode size: w×h scaled down (aspect kept) to fit maxW×maxH, both
// even (yuv sources need it); 0×0 when w or h is 0.
void fitDecodeSize(int w, int h, int maxW, int maxH, int *outW, int *outH);

} // namespace plat::video
