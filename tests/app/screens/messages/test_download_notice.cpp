// The fork's Download feedback (download_notice.h): a chip says the
// download is running from the moment the path is known, then its result.
#include "app/fake/fake_backend.h"
#include "app/screens/messages/download_notice.h"
#include "app/screens/messages/image_cache.h"
#include "ui/harness.h"

using namespace screens;

namespace {
struct Fixture {
    model::Store      store;
    fake::FakeBackend backend{store, uitest::app().platform()};
    ImageCache        images{uitest::app().platform()};
    Context           ctx{uitest::app(), store, backend, images};
    uitest::Win       win{400, 300};
    Fixture() { ctx.window = win.w.get(); }
};
} // namespace

TEST("download notice: running from the path, then downloaded or failed") {
    Fixture     f;
    std::string got;
    PathDone    done = noticing(f.ctx, [&](std::string p) { got = std::move(p); });
    done("/somewhere/report (1).pdf");
    CHECK_STR(got, "/somewhere/report (1).pdf");
    CHECK_STR(downloadNoticeText("/somewhere/report (1).pdf"), "Downloading report (1).pdf");
    f.win.frame();
    noticeDownloadFinished("/somewhere/report (1).pdf", true);
    CHECK_STR(downloadNoticeText("/somewhere/report (1).pdf"), "Downloaded report (1).pdf");

    PathDone again = noticing(f.ctx, [](std::string) {});
    again("/somewhere/broken.zip");
    noticeDownloadFinished("/somewhere/broken.zip", false);
    CHECK_STR(downloadNoticeText("/somewhere/broken.zip"), "Couldn't download broken.zip");
    f.win.frame();
}

TEST("download notice: a cancelled choice shows nothing") {
    Fixture  f;
    bool     called = false;
    PathDone done   = noticing(f.ctx, [&](std::string p) { called = p.empty(); });
    done("");
    CHECK(called);
    CHECK_STR(downloadNoticeText(""), "");
}
