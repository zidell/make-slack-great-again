// The fork's manual check of plat video on the real backend (not a ctest
// test: it opens a window on the desktop). Plays the file given, prints
// what happens, exits at the end or after 20 s. Use a silent clip.
//
//   msga_video_try <video file>
#include "plat/plat.h"
#include "plat/video.h"

#include <cstdio>
#include <memory>

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: msga_video_try <video file>\n");
        return 2;
    }
    std::string err;
    auto        app = plat::App::create(&err);
    if (!app) {
        std::fprintf(stderr, "no app: %s\n", err.c_str());
        return 1;
    }
    plat::WindowDesc d;
    d.title = "msga video try";
    d.size  = {480, 360};
    auto win = app->createWindow(d);
    auto p   = plat::video::Player::create(*app);
    if (!p) {
        std::printf("no video player on this system\n");
        return 1;
    }
    int rc = 1;
    p->onLoaded = [&] {
        std::printf(
            "loaded: %dx%d, %lld ms, paints itself: %d\n", p->videoSize().w, p->videoSize().h,
            (long long)p->durationMs(), int(p->paintsItself())
        );
        p->play();
    };
    p->onEnded = [&] {
        std::printf("ended at %lld ms\n", (long long)p->positionMs());
        rc = 0;
        app->quit();
    };
    p->onFailed = [&](const plat::audio::Failure &f) {
        std::printf("failed: code %d %s\n", int(f.code), f.detail.c_str());
        app->quit();
    };
    p->setVideoRect(*win, {0, 0, 480, 360});
    p->load(argv[1]);
    int frames = 0;
    app->addTimer(15, true, [&] {
        plat::video::Frame f;
        if (p->takeFrame(&f))
            ++frames;
    });
    app->addTimer(500, true, [&] {
        std::printf(
            "  at %lld / %lld ms, playing %d, frames taken %d\n", (long long)p->positionMs(),
            (long long)p->durationMs(), int(p->playing()), frames
        );
        std::fflush(stdout);
    });
    app->addTimer(20000, false, [&] {
        std::printf("timed out\n");
        app->quit();
    });
    app->run();
    p.reset();
    win.reset();
    std::fflush(stdout);
    return rc;
}
