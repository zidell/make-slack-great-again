// The fork's "Copy to clipboard" (copy_image.h): the file viewer's button and
// the viewers' right-click menu put the picture on the clipboard, as PNG too
// when the file is another type; and the PNG / BMP encoders behind it.
#include "app/fake/fake_backend.h"
#include "app/screens/messages/copy_image.h"
#include "app/screens/messages/image_cache.h"
#include "app/screens/messages/message_list.h"
#include "base/file.h"
#include "base/time.h"
#include "gfx/png_encode.h"
#include "ui/harness.h"
#include "ui/widgets.h"

#include <cstring>
#include <optional>

using namespace screens;

namespace {

const std::string kPng = std::string(MSGA_TEST_ASSETS) + "/images/palette-v3.png";
const std::string kGif = std::string(MSGA_TEST_ASSETS) + "/gifs/big-check.gif";

struct Fixture {
    model::Store      store;
    fake::FakeBackend backend{store, uitest::app().platform()};
    ImageCache        images{uitest::app().platform()};
    Context           ctx{uitest::app(), store, backend, images};
    uitest::Win       win{900, 700};
    MessageList      *list = win.root().add<MessageList>(ctx);
    model::Ts         ts   = (base::nowSecs() - 3600) * 1000000;

    Fixture() {
        ctx.window = win.w.get();
        list->style().flex(1);
        uitest::app().platform().setClipboardText("before");
    }
    ~Fixture() { win.w->closeAllPopups(); }
    void open(const std::string &path, const std::string &mime) {
        model::User user;
        user.id  = "U1";
        store.me = store.addUser(user);
        model::Conversation c;
        c.id                     = "C1";
        c.hasMoreBefore          = false;
        const model::ConvRef conv = store.addConversation(std::move(c));
        model::File          f;
        f.id     = "F1";
        f.name   = std::string(file::baseName(path));
        f.mime   = mime;
        f.path   = path;
        f.width  = 400;
        f.height = 300;
        model::Message m;
        m.ts   = ts;
        m.user = store.me;
        m.extras().files.push_back(std::move(f));
        std::vector<model::Message> ms;
        ms.push_back(std::move(m));
        store.addPage(conv, std::move(ms));
        list->showConversation(conv);
        win.frame(8);
        list->openFileViewer(ts, path);
        win.frame(4);
    }
    ui::Menu *menu() { return dynamicMenu(win.w->topPopup()); }
    // The tests build without RTTI: a popup on top of the viewer is the menu.
    ui::Popup        *viewer = nullptr;
    ui::Menu         *dynamicMenu(ui::Popup *p) {
        return p && p != viewer ? static_cast<ui::Menu *>(p) : nullptr;
    }
    bool copied() {
        return win.until([] { return clip("text/plain;charset=utf-8").value_or("") != "before"; }, 4000);
    }
    static std::optional<std::string> clip(const char *mime) {
        std::optional<std::string> out;
        bool                       done = false;
        uitest::app().platform().requestClipboard(mime, [&](std::optional<std::string> s) {
            out  = std::move(s);
            done = true;
        });
        for (int i = 0; i < 1000 && !done; ++i)
            uitest::app().pump(1);
        return out;
    }
};

ui::View *findTip(ui::View *v, const std::string &tip) {
    if (v->tooltip() == tip)
        return v;
    for (size_t i = 0; i < v->childCount(); ++i)
        if (ui::View *f = findTip(v->child(i), tip))
            return f;
    return nullptr;
}

std::string read(const std::string &path) {
    std::string s;
    file::readAll(path, &s);
    return s;
}

bool same(const gfx::Bitmap &a, const gfx::Bitmap &b) {
    return a.width() == b.width() && a.height() == b.height() &&
           !std::memcmp(a.pixels(), b.pixels(), size_t(a.width()) * size_t(a.height()) * 4);
}

} // namespace

TEST("copy image: a bitmap survives PNG, opaque and translucent, any size") {
    for (const auto &[w, h] : {std::pair{1, 1}, {3, 2}, {257, 31}, {700, 500}}) {
        for (const bool opaque : {true, false}) {
            gfx::Bitmap b(w, h);
            uint32_t    seed = 7;
            for (int i = 0; i < w * h; ++i) {
                seed = seed * 1664525u + 1013904223u;
                // Noise in one half, flat runs in the other.
                const uint32_t v = i % w < w / 2 ? seed >> 8 : 0x336699u;
                b.pixels()[i]    = opaque || i % 3 ? 0xff000000u | (v & 0xffffffu) : 0;
            }
            gfx::Bitmap back;
            REQUIRE(gfx::decodeImage(gfx::encodePng(b), &back));
            CHECK(same(b, back));
        }
    }
    CHECK(gfx::encodePng({}).empty());
}

TEST("copy image: a bitmap as BMP is bottom-up BGR, translucent over white") {
    gfx::Bitmap b(1, 2);
    b.pixels()[0]         = 0xff112233u;
    b.pixels()[1]         = 0;
    const std::string bmp = gfx::encodeBmp(b);
    REQUIRE(bmp.size() == 54 + 8);
    CHECK(bmp.substr(0, 2) == "BM");
    CHECK(bmp.substr(54, 3) == "\xff\xff\xff");
    CHECK(bmp.substr(58, 3) == "\x33\x22\x11");
}

TEST("copy image: the bytes as they are, their type from the bytes, and a PNG") {
    const std::string gif   = read(kGif);
    const auto        items = imageClipboardItems(gif, "image/png"); // misnamed
    REQUIRE(items.size() >= 2);
    CHECK_STR(items[0].mime, "image/gif");
    CHECK(items[0].data == gif);
    CHECK_STR(items[1].mime, "image/png");
    gfx::Bitmap a, b;
    REQUIRE(gfx::decodeImage(gif, &a));
    REQUIRE(gfx::decodeImage(items[1].data, &b));
    CHECK(same(a, b));
    const auto junk = imageClipboardItems("junk", "image/x-odd");
    REQUIRE(junk.size() == 1);
    CHECK_STR(junk[0].mime, "image/x-odd");
}

TEST("copy image: the file viewer's bar button copies and leaves the viewer open") {
    Fixture fx;
    fx.open(kPng, "image/png");
    ui::Popup *viewer = fx.win.w->topPopup();
    REQUIRE(viewer != nullptr);
    ui::View *b = findTip(viewer, "Copy to clipboard");
    REQUIRE(b != nullptr);
    REQUIRE(b->visible());
    const ui::RectF r = b->windowRect();
    fx.win.click(r.x + r.w / 2, r.y + r.h / 2);
    REQUIRE(fx.copied());
    CHECK(Fixture::clip("image/png").value_or("") == read(kPng));
    CHECK(findTip(viewer, "Copy to clipboard") == b); // still there
}

TEST("copy image: a right click in the file viewer offers it; a GIF pastes as PNG") {
    Fixture fx;
    fx.open(kGif, "image/gif");
    fx.viewer = fx.win.w->topPopup();
    REQUIRE(fx.viewer != nullptr);
    fx.win.click(450, 380, plat::Button::Right);
    fx.win.frame(4);
    ui::Menu *m = fx.menu();
    REQUIRE(m != nullptr);
    REQUIRE(m->items().size() == 1);
    CHECK_STR(m->items()[0].label, "Copy to clipboard");
    const ui::RectF r = m->windowRect();
    fx.win.click(r.x + r.w / 2, r.y + r.h / 2);
    REQUIRE(fx.copied());
    CHECK(Fixture::clip("image/gif").value_or("") == read(kGif));
    gfx::Bitmap b;
    CHECK(gfx::decodeImage(Fixture::clip("image/png").value_or(""), &b));
}

TEST("copy image: a right click in a posted picture's viewer offers it, not closing") {
    Fixture fx;
    fx.list->openImage(kPng, 400, 300);
    fx.win.frame(4);
    fx.viewer = fx.win.w->topPopup();
    REQUIRE(fx.viewer != nullptr);
    fx.win.click(450, 350, plat::Button::Right);
    fx.win.frame(4);
    ui::Menu *m = fx.menu();
    REQUIRE(m != nullptr);
    const ui::RectF r = m->windowRect();
    fx.win.click(r.x + r.w / 2, r.y + r.h / 2);
    REQUIRE(fx.copied());
    CHECK(Fixture::clip("image/png").value_or("") == read(kPng));
}
