#include "fake_shell.h"
#include "base/file.h"

#ifdef MSGA_HAVE_MESSAGES
namespace {
std::vector<std::string> pictures() {
    std::vector<std::string> paths;
    for (auto name : {"alex", "jonas", "lena", "mira", "sam", "priya", "ravi", "yuki"})
        paths.push_back(std::string(MSGA_TEST_ASSETS) + "/avatars/" + name + ".png");
    return paths;
}

void key(Harness &h, plat::Key k) {
    h.win->handle({.type = plat::EventType::KeyDown, .key = k});
    h.win->handle({.type = plat::EventType::KeyUp, .key = k});
    pump(2);
}

void clickEdge(Harness &h, bool left) {
    const auto size = h.win->size();
    const plat::Point p{left ? 36.f : size.w - 36.f, size.h / 2};
    h.win->handle({.type = plat::EventType::PointerMove, .pos = p});
    h.win->handle({.type = plat::EventType::PointerDown, .pos = p});
    h.win->handle({.type = plat::EventType::PointerUp, .pos = p});
    pump(4);
}

ui::View *findRow(ui::View *v, size_t count, float height) {
    if (v->childCount() == count && v->child(0)->height() == height)
        return v;
    for (size_t i = 0; i < v->childCount(); ++i)
        if (auto *row = findRow(v->child(i), count, height))
            return row;
    return nullptr;
}
} // namespace

TEST("preview arrows follow hover and repeated clicks stop at the ends") {
    Harness h;
    auto &c = h.sh->composer();
    auto paths = pictures();
    paths.resize(3);
    REQUIRE(c.addAttachments(paths) == 3);
    c.attachmentStrip()->child(0)->accessibleClick();
    pump();
    auto *v = h.win->topPopup();
    REQUIRE(v);
    h.win->handle({.type = plat::EventType::PointerMove, .pos = {600, 400}});
    pump();
    auto *next = v->hitTest({v->width() - 36, v->height() / 2});
    REQUIRE(next && next->accessibleClickable());
    CHECK(next->tooltip().find("jonas.png") != std::string::npos);
    h.win->handle({.type = plat::EventType::PointerLeave});
    CHECK(!next->visible());
    clickEdge(h, true);
    REQUIRE(h.win->topPopup() == v);
    clickEdge(h, false);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "jonas.png");
    clickEdge(h, false);
    clickEdge(h, false);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "lena.png");
    clickEdge(h, true);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "jonas.png");
    key(h, plat::Key::Escape);
    c.clearAttachments();
    REQUIRE(c.addAttachments({paths.front()}) == 1);
    c.attachmentStrip()->child(0)->accessibleClick();
    pump();
    clickEdge(h, false);
    CHECK(!h.win->topPopup());
}

TEST("draft attachment strip scrolls and previews without changing the draft") {
    Harness h;
    auto &c = h.sh->composer();
    const auto paths = pictures();
    REQUIRE(c.addAttachments(paths) == paths.size());
    pump();
    auto *row = c.attachmentStrip();
    REQUIRE(row->childCount() == paths.size());
    CHECK(row->child(0)->frame().y == row->child(7)->frame().y);
    ui::Event wheel{ui::EventType::Scroll};
    wheel.dy = 12;
    CHECK(row->parent()->onEvent(wheel));
    CHECK(row->frame().x < 0);
    row->child(6)->accessibleClick();
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "ravi.png");
    key(h, plat::Key::Down);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "yuki.png");
    key(h, plat::Key::Right);
    CHECK_STR(h.win->topPopup()->accessibleName(), "yuki.png");
    key(h, plat::Key::Left);
    CHECK_STR(h.win->topPopup()->accessibleName(), "ravi.png");
    key(h, plat::Key::Escape);
    CHECK(!h.win->topPopup());
    CHECK(c.attachments() == paths);
}

TEST("wide message rows and preview navigation across pictures and documents") {
    Harness h;
    auto *list = h.win->root().add<screens::MessageList>(h.ctx);
    list->style().size(1100, 700).noShrink();
    model::Conversation conv;
    conv.id = "CATTACH";
    conv.hasMoreBefore = false;
    auto ref = h.store.addConversation(std::move(conv));
    model::Message m;
    const auto ts = m.ts = base::nowSecs() * 1000000;
    m.user = h.store.me;
    auto paths = pictures();
    for (size_t i = 0; i < 4; ++i) {
        model::File f;
        f.path = paths[i];
        f.name = file::baseName(f.path);
        f.width = f.height = 200;
        f.mime = "image/png";
        m.extras().files.push_back(f);
    }
    for (auto name : {"skip.zip", "readme.txt"}) {
        model::File f;
        f.name = name;
        f.path = std::string(MSGA_TEST_ASSETS) + "/" + name;
        m.extras().files.push_back(f);
    }
    std::vector<model::Message> page;
    page.push_back(std::move(m));
    h.store.addPage(ref, std::move(page));
    list->showConversation(ref);
    pump();
    for (auto [n, height] : {std::pair{4, 180}, std::pair{2, 60}}) {
        auto *row = findRow(list, n, height);
        REQUIRE(row);
        CHECK(row->child(n - 1)->frame().y == row->child(0)->frame().y);
        CHECK(row->child(n - 1)->frame().x > row->child(0)->frame().x);
    }
    list->openFileViewer(ts, paths[3]);
    REQUIRE(h.win->topPopup());
    key(h, plat::Key::Right);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "readme.txt");
    clickEdge(h, true);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "mira.png");
    clickEdge(h, false);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "readme.txt");
    key(h, plat::Key::Up);
    REQUIRE(h.win->topPopup());
    CHECK_STR(h.win->topPopup()->accessibleName(), "mira.png");
    key(h, plat::Key::Escape);
    CHECK(!h.win->topPopup());
}
#endif
