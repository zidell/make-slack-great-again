// The fork's video mini player (video_window.h): which files it takes, its
// time and error wording, and on Linux a real clip played to its end in it
// (ffmpeg on PATH; the sound into a fake pw-cat, never the speakers).
#include "app/fake/fake_backend.h"
#include "app/screens/messages/image_cache.h"
#include "app/screens/messages/video_window.h"
#include "base/file.h"
#include "plat/audio.h"
#include "ui/harness.h"

#include <cstdlib>
#include <unistd.h>

using namespace screens;

namespace {

struct Fixture {
    model::Store      store;
    fake::FakeBackend backend{store, uitest::app().platform()};
    ImageCache        images{uitest::app().platform()};
    Context           ctx{uitest::app(), store, backend, images};
    uitest::Win       win{400, 300};
    Fixture() { ctx.window = win.w.get(); }
    ~Fixture() { closeVideoWindow(true); }
};

bool pumpUntil(const std::function<bool()> &done, int timeoutMs) {
    for (int waited = 0; !done(); waited += 10) {
        if (waited >= timeoutMs)
            return false;
        uitest::app().pump(10);
    }
    return true;
}

} // namespace

TEST("video window: times and failures in words") {
    CHECK_STR(videoTime(0), "0:00");
    CHECK_STR(videoTime(65 * 1000 + 999), "1:05");
    CHECK_STR(videoTime((3600 + 2 * 60 + 3) * 1000), "1:02:03");
    CHECK_STR(
        videoErrorText({plat::audio::Error::NeedsFfmpeg, {}}),
        "Video playback needs ffmpeg installed"
    );
    CHECK_STR(
        videoErrorText({plat::audio::Error::Unsupported, "moov atom not found"}),
        "This video can't be played here\nmoov atom not found"
    );
}

TEST("video window: only a video opens it") {
    Fixture     fx;
    model::File f;
    f.name = "photo.png";
    f.mime = "image/png";
    CHECK_FALSE(showVideoWindow(fx.ctx, f));
    CHECK_FALSE(videoWindowInfo().open);
}

#if defined(__linux__)
TEST("video window: a local clip loads, plays with its time shown, and closes") {
    const char *ff = "/usr/bin/ffmpeg";
    if (::access(ff, X_OK) != 0)
        return;
    const std::string dir = base::test::makeTempDir("msga-video-window-");
    (void)!::symlink(ff, file::join(dir, "ffmpeg").c_str());
    file::writeAtomic(file::join(dir, "pw-cat"), "#!/bin/sh\ncat > /dev/null\nsleep 1\n", 0755);
    base::test::setEnv("PLAT_AUDIO_HELPERS", dir);
    const std::string clip = file::join(dir, "clip.mp4");
    const std::string cmd  = std::string(ff) +
                            " -nostdin -loglevel error -f lavfi -i testsrc=size=160x90:rate=25:duration=1"
                            " -f lavfi -i sine=duration=1 -shortest -pix_fmt yuv420p '" + clip + "'";
    REQUIRE(std::system(cmd.c_str()) == 0);
    {
        Fixture     fx;
        model::File f;
        f.name   = "clip.mp4";
        f.mime   = "video/mp4";
        f.path   = clip;
        f.width  = 160;
        f.height = 90;
        REQUIRE(showVideoWindow(fx.ctx, f));
        REQUIRE(pumpUntil([] { return videoWindowInfo().loaded; }, 8000));
        CHECK(videoWindowInfo().status.empty());
        REQUIRE(pumpUntil([] { return videoWindowInfo().picture; }, 5000));
        CHECK(videoWindowInfo().playing);
        CHECK(videoWindowInfo().time.find(" / 0:01") != std::string::npos);
        REQUIRE(pumpUntil([] { return !videoWindowInfo().playing; }, 6000)); // played out
        // Another video replaces it, and it loads in turn.
        REQUIRE(showVideoWindow(fx.ctx, f));
        CHECK_FALSE(videoWindowInfo().loaded);
        REQUIRE(pumpUntil([] { return videoWindowInfo().loaded; }, 8000));
        closeVideoWindow();
        REQUIRE(pumpUntil([] { return !videoWindowInfo().open; }, 1000));
    }
    base::test::setEnv("PLAT_AUDIO_HELPERS", "/nonexistent/msga-test-video");
    (void)!std::system(("rm -rf '" + dir + "'").c_str());
}
#endif
