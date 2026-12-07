// The fork's video playback in the file viewer (video_stage.h): the viewer a
// picture gets, with the video playing where the picture would be, larger
// than its poster; on Linux a real clip played to its end in it (ffmpeg on
// PATH; the sound into a fake pw-cat, never the speakers).
#include "app/fake/fake_backend.h"
#include "app/screens/messages/image_cache.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/messages/video_stage.h"
#include "base/file.h"
#include "base/time.h"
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
    uitest::Win       win{900, 700};
    MessageList      *list = win.root().add<MessageList>(ctx);
    model::ConvRef    conv;
    model::Ts         ts = (base::nowSecs() - 3600) * 1000000;

    Fixture() {
        ctx.window = win.w.get();
        list->style().flex(1);
        model::User user;
        user.id          = "U1";
        user.displayName = "Tester";
        store.me         = store.addUser(user);
        model::Conversation c;
        c.id            = "C1";
        c.name          = "video";
        c.hasMoreBefore = false;
        conv            = store.addConversation(std::move(c));
    }
    ~Fixture() { win.w->closeAllPopups(); }
    void show(model::File f) {
        model::Message m;
        m.ts   = ts;
        m.user = store.me;
        m.extras().files.push_back(std::move(f));
        std::vector<model::Message> ms;
        ms.push_back(std::move(m));
        store.addPage(conv, std::move(ms));
        list->showConversation(conv);
        win.frame(8);
    }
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

TEST("video stage: times and failures in words") {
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

TEST("video stage: a picture's viewer has none") {
    Fixture     fx;
    model::File f;
    f.id     = "F1";
    f.name   = "photo.png";
    f.mime   = "image/png";
    f.path   = "https://files.test/photo.png";
    f.width  = 640;
    f.height = 360;
    fx.show(f);
    fx.list->openFileViewer(fx.ts, f.path);
    fx.win.frame();
    CHECK(fx.win.w->topPopup() != nullptr);
    CHECK(VideoStage::live() == nullptr);
}

#if defined(__linux__)
TEST("video stage: the viewer plays a clip large, with its time, to the end; closing ends it") {
    const char *ff = "/usr/bin/ffmpeg";
    if (::access(ff, X_OK) != 0)
        return;
    const std::string dir = base::test::makeTempDir("msga-video-stage-");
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
        f.id     = "FV";
        f.name   = "clip.mp4";
        f.mime   = "video/mp4";
        f.path   = clip;
        f.thumb  = clip + ".jpg"; // a poster that never loads
        f.width  = 160;
        f.height = 90;
        fx.show(f);
        fx.list->openFileViewer(fx.ts, f.path);
        fx.win.frame();
        VideoStage *s = VideoStage::live();
        REQUIRE(s != nullptr);
        // Far larger than the 160×90 clip: the viewer's width, aspect kept.
        CHECK(s->width() > 600);
        CHECK(std::abs(s->width() / (s->height() - 44) - 160.f / 90.f) < 0.05f);
        REQUIRE(pumpUntil([&] { return s->info().loaded; }, 8000));
        CHECK(s->info().status.empty());
        REQUIRE(pumpUntil([&] { return s->info().picture; }, 5000));
        CHECK(s->info().playing);
        CHECK(s->info().time.find(" / 0:01") != std::string::npos);
        REQUIRE(pumpUntil([&] { return !s->info().playing; }, 6000)); // played out
        fx.win.w->closeAllPopups();
        fx.win.frame();
        CHECK(VideoStage::live() == nullptr);
    }
    base::test::setEnv("PLAT_AUDIO_HELPERS", "/nonexistent/msga-test-video");
    (void)!std::system(("rm -rf '" + dir + "'").c_str());
}
#endif
