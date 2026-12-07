// The fork's plat video on Linux (plat/video.h): the real ffmpeg decodes a
// short generated clip; the sound goes to a fake pw-cat that throws it away,
// so nothing reaches the speakers. $PLAT_AUDIO_HELPERS holds both (ffmpeg
// linked in), as for plat audio. Skipped without ffmpeg on PATH.
#include "../../../src/plat/src/video/video_probe.h"
#include "base/file.h"
#include "support/test.h"
#include "plat/plat.h"
#include "plat/video.h"

#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <unistd.h>

using plat::video::Frame;
using plat::video::Player;

namespace {

plat::App &app() {
    static std::unique_ptr<plat::App> a = plat::App::create();
    return *a;
}

bool pumpUntil(const std::function<bool()> &done, int timeoutMs) {
    for (int waited = 0; !done(); waited += 10) {
        if (waited >= timeoutMs)
            return false;
        app().pump(10);
    }
    return true;
}

std::string realFfmpeg() {
    for (const char *d : {"/usr/bin", "/usr/local/bin", "/bin"}) {
        const std::string p = std::string(d) + "/ffmpeg";
        if (::access(p.c_str(), X_OK) == 0)
            return p;
    }
    return {};
}

struct Scratch {
    std::string dir;
    explicit Scratch(bool withFfmpeg = true) {
        dir = base::test::makeTempDir("msga-video-test-");
        if (withFfmpeg && !realFfmpeg().empty())
            (void)!::symlink(realFfmpeg().c_str(), path("ffmpeg").c_str());
        // Takes the sound as fast as it comes but, like a real sink, lasts as
        // long as the clip plays (the 2 s clips here).
        file::writeAtomic(path("pw-cat"), "#!/bin/sh\ncat > /dev/null\nsleep 2\n", 0755);
        base::test::setEnv("PLAT_AUDIO_HELPERS", dir);
    }
    ~Scratch() {
        base::test::setEnv("PLAT_AUDIO_HELPERS", "/nonexistent/msga-test-video");
        std::string cmd = "rm -rf '" + dir + "'";
        (void)!std::system(cmd.c_str());
    }
    std::string path(std::string_view name) const { return file::join(dir, name); }
    // A 320×240 clip of `sec` seconds, with a tone when `sound`.
    std::string clip(const char *name, int sec, bool sound) const {
        const std::string out = path(name);
        std::string       cmd = "'" + realFfmpeg() +
                          "' -nostdin -loglevel error -f lavfi -i testsrc=size=320x240:rate=25:duration=" +
                          std::to_string(sec);
        if (sound)
            cmd += " -f lavfi -i sine=frequency=440:duration=" + std::to_string(sec) + " -shortest";
        cmd += " -pix_fmt yuv420p '" + out + "'";
        return std::system(cmd.c_str()) == 0 ? out : std::string();
    }
};

struct Loaded {
    std::unique_ptr<Player> p;
    bool                    loaded = false, ended = false, failed = false;
    plat::audio::Failure    failure;
    explicit Loaded(const std::string &file) : p(Player::create(app())) {
        p->onLoaded = [this] { loaded = true; };
        p->onEnded  = [this] { ended = true; };
        p->onFailed = [this](const plat::audio::Failure &f) {
            failed  = true;
            failure = f;
        };
        p->load(file);
    }
};

} // namespace

TEST("video probe: size, rotation, duration and sound from ffmpeg's banner") {
    const char *banner = R"(Input #0, mov,mp4,m4a,3gp,3g2,mj2, from 'clip.mp4':
  Duration: 00:01:02.50, start: 0.000000, bitrate: 1200 kb/s
  Stream #0:0[0x1](und): Video: h264 (High) (avc1 / 0x31637661), yuv420p(tv, bt709), 1920x1080 [SAR 1:1 DAR 16:9], 1000 kb/s, 30 fps
      Side data:
        displaymatrix: rotation of -90.00 degrees
  Stream #0:1[0x2](und): Audio: aac (LC) (mp4a / 0x6134706D), 48000 Hz, stereo
)";
    const plat::video::Probe p = plat::video::parseProbe(banner);
    CHECK(p.w == 1080);
    CHECK(p.h == 1920);
    CHECK(p.durationMs == 62500);
    CHECK(p.audio);
    const plat::video::Probe q = plat::video::parseProbe(
        "  Duration: N/A\n  Stream #0:0: Video: vp9, yuv420p, 640x360, 25 fps\n"
    );
    CHECK(q.w == 640 && q.h == 360);
    CHECK(q.durationMs == 0);
    CHECK_FALSE(q.audio);
    CHECK(plat::video::parseProbe("  Stream #0:0: Audio: mp3, 44100 Hz\n").w == 0);
    int w = 0, h = 0;
    plat::video::fitDecodeSize(1920, 1080, 960, 960, &w, &h);
    CHECK(w == 960 && h == 540);
    plat::video::fitDecodeSize(1081, 1921, 960, 960, &w, &h);
    CHECK(w % 2 == 0 && h % 2 == 0 && h <= 960);
}

TEST("video: no ffmpeg is a NeedsFfmpeg failure") {
    Scratch s(false);
    Loaded  v(s.path("missing.mp4"));
    REQUIRE(pumpUntil([&] { return v.failed; }, 5000));
    CHECK(v.failure.code == plat::audio::Error::NeedsFfmpeg);
}

TEST("video: loads, shows its first picture paused, plays on the sound's clock to the end") {
    if (realFfmpeg().empty())
        return;
    Scratch           s;
    const std::string clip = s.clip("tone.mp4", 2, true);
    REQUIRE(!clip.empty());
    Loaded v(clip);
    REQUIRE(pumpUntil([&] { return v.loaded || v.failed; }, 8000));
    REQUIRE(v.loaded);
    CHECK(v.p->videoSize().w == 320);
    CHECK(v.p->videoSize().h == 240);
    CHECK(v.p->durationMs() >= 1900 && v.p->durationMs() <= 2200);
    CHECK_FALSE(v.p->paintsItself());
    Frame f;
    REQUIRE(pumpUntil([&] { return v.p->takeFrame(&f); }, 5000));
    CHECK(f.w == 320 && f.h == 240);
    CHECK(f.ms == 0);
    CHECK(f.px.size() == size_t(320 * 240));
    CHECK((f.px[0] >> 24) == 0xff);
    v.p->play();
    CHECK(v.p->playing());
    int frames = 0;
    REQUIRE(pumpUntil(
        [&] {
            if (v.p->takeFrame(&f))
                ++frames;
            return v.ended || v.failed;
        },
        8000
    ));
    CHECK(v.ended);
    CHECK_FALSE(v.p->playing());
    std::fprintf(stderr, "  frames shown: %d\n", frames);
    CHECK(frames >= 20); // ~60 at 30 fps; a busy machine skips some
}

TEST("video: a seek shows the picture there; a silent clip plays on the wall clock") {
    if (realFfmpeg().empty())
        return;
    Scratch           s;
    const std::string clip = s.clip("silent.mp4", 2, false);
    REQUIRE(!clip.empty());
    Loaded v(clip);
    REQUIRE(pumpUntil([&] { return v.loaded || v.failed; }, 8000));
    REQUIRE(v.loaded);
    Frame f;
    REQUIRE(pumpUntil([&] { return v.p->takeFrame(&f); }, 5000));
    v.p->seek(1000);
    CHECK(v.p->positionMs() == 1000);
    REQUIRE(pumpUntil([&] { return v.p->takeFrame(&f); }, 5000));
    CHECK(f.ms == 1000);
    v.p->play();
    REQUIRE(pumpUntil(
        [&] {
            v.p->takeFrame(&f);
            return v.ended || v.failed;
        },
        6000
    ));
    CHECK(v.ended);
    CHECK(f.ms >= 1800);
}
