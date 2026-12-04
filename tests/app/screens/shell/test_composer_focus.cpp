// Regression tests use direct events on a headless fake workspace only.
#include "app/fake/fake_backend.h"
#include "base/time.h"
#include "support/test.h"
#include "screens/shell/shell.h"
#include "screens/shell/sidebar.h"
#ifdef MSGA_HAVE_MESSAGES
#include "app/screens/messages/image_cache.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/common/message_rules.h"
#include "app/screens/messages/thread_panel.h"
#endif
#include <memory>
using namespace model;
namespace {
ui::App &app() {
    static std::unique_ptr<ui::App> a = [] {
        std::string err;
        auto        p = ui::App::create(&err);
        if (!p)
            std::fprintf(stderr, "ui::App::create: %s\n", err.c_str());
        return p;
    }();
    return *a;
}

void pump(int n = 10) {
    for (int i = 0; i < n; ++i)
        app().pump(2);
}

struct Harness {
    Store             store;
    fake::FakeBackend backend{store, app().platform()};
#ifdef MSGA_HAVE_MESSAGES
    screens::ImageCache images{app().platform()};
    screens::Context    ctx{app(), store, backend, images, {}, {}, {}, {}, {}};
#else
    alignas(16) char noCache[16]{};
    screens::Context ctx{
        app(), store, backend, *reinterpret_cast<screens::ImageCache *>(noCache), {}, {}, {}, {}, {}
    };
#endif
    shell::Settings               settings;
    std::unique_ptr<ui::Window>   win;
    std::unique_ptr<shell::Shell> sh;

    Harness() {
        backend.setFixture(MSGA_TEST_ASSETS, base::fromLocal(2026, 9, 21, 16, 0));
        bool done = false;
        backend.connect([&](bool ok, const std::string &) { done = ok; });
        for (int i = 0; i < 200 && !done; ++i)
            app().pump(5);
        plat::WindowDesc d;
        d.size        = {1200, 800};
        d.decorations = plat::Decorations::Custom;
        win           = std::make_unique<ui::Window>(d);
        sh            = std::make_unique<shell::Shell>(ctx, *win, settings, std::string());
        sh->open(store.findConversation("C0DESIGN"));
        pump();
        win->handle({.type = plat::EventType::FocusIn});
    }
};

void settle(Harness &h) { h.win->handle({.type = plat::EventType::StateChanged}); }
#ifdef MSGA_HAVE_MESSAGES
screens::MessageList *messages(ui::View &v) {
    if (v.role() == ui::Role::List)
        for (size_t i = 0; i < v.childCount(); ++i)
            if (v.child(i)->role() == ui::Role::List)
                return static_cast<screens::MessageList *>(&v);
    for (size_t i = 0; i < v.childCount(); ++i)
        if (auto *m = messages(*v.child(i)))
            return m;
    return nullptr;
}
model::Ts pickableTs(Harness &h, screens::MessageList &list) {
    for (const auto &m : h.store.conversation(h.sh->current()).messages)
        if (!screens::isSystem(m) && list.canDelete(m))
            return m.ts;
    return 0;
}

#endif
} // namespace

TEST("composer focus: idle scroll focus and a missing focus return to the editor") {
    Harness h;
    h.win->setFocus(nullptr);
    settle(h);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
#ifdef MSGA_HAVE_MESSAGES
    auto *m = messages(h.win->root());
    REQUIRE(m);
    h.win->setFocus(&m->list());
    settle(h);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
    // Native IME events already have an editor on their first delivery.
    plat::Event e{.type = plat::EventType::TextPreedit};
    e.text = "ㅎ";
    h.win->handle(e);
    CHECK_STR(h.sh->composer().edit().preedit(), "ㅎ");
    e.text.clear();
    h.win->handle(e);
    e.type = plat::EventType::TextInput;
    e.text = "한글";
    h.win->handle(e);
    CHECK_STR(h.sh->composer().edit().text(), "한글");
#endif
}

TEST("composer focus: a click keeps its drag focus until release") {
    Harness h;
#ifdef MSGA_HAVE_MESSAGES
    auto *m = messages(h.win->root());
    REQUIRE(m);
    const auto r = m->list().windowRect();
    const plat::Point p{r.x + 2, r.y + 2};
    h.win->handle({.type = plat::EventType::PointerDown, .pos = p,
                   .button = plat::Button::Left});
    CHECK(h.win->focusView() == &m->list());
    h.win->handle({.type = plat::EventType::PointerUp, .pos = p,
                   .button = plat::Button::Left});
    CHECK(h.win->focusView() == &h.sh->composer().edit());
#endif
}

TEST("composer focus: fields and modal UI retain focus; closing restores idle focus") {
    Harness h;
    auto *field = h.win->root().add<ui::TextEdit>();
    field->focus();
    settle(h);
    CHECK(h.win->focusView() == field);
    field->setVisible(false);
    settle(h);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
#ifdef MSGA_HAVE_MESSAGES
    auto *m = messages(h.win->root());
    REQUIRE(m);
    h.win->setFocus(&m->list()); // a menu opened over history restores this first
#endif
    auto *p = h.win->showPopup(std::make_unique<ui::Popup>());
    settle(h);
    CHECK(h.win->focusView() == p);
    p->close();
    settle(h);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
}

TEST("composer focus: selections and bulk picking keep their commands until finished") {
    Harness h;
#ifdef MSGA_HAVE_MESSAGES
    auto *m = messages(h.win->root());
    REQUIRE(m);
    const auto ts = pickableTs(h, *m);
    REQUIRE(ts);
    m->select({ts, 0}, {ts, 2});
    h.win->setFocus(&m->list());
    settle(h);
    CHECK(h.win->focusView() == &m->list());
    h.win->handle({.type = plat::EventType::KeyDown, .key = plat::Key::Escape});
    CHECK_FALSE(m->hasSelection());
    CHECK(h.win->focusView() == &h.sh->composer().edit());
    m->startPicking(ts);
    REQUIRE(m->picking());
    settle(h);
    CHECK(h.win->focusView() == &m->list());
    h.win->handle({.type = plat::EventType::KeyDown, .key = plat::Key::Escape});
    CHECK_FALSE(m->picking());
    CHECK(h.win->focusView() == &h.sh->composer().edit());
#endif
}

TEST("composer focus: thread clicks return to the thread editor; closing returns to channel") {
    Harness h;
#ifdef MSGA_HAVE_MESSAGES
    const auto ts = h.store.conversation(h.sh->current()).messages.back().ts;
    h.sh->openThread(h.sh->current(), ts);
    auto *panel = static_cast<screens::ThreadPanel *>(h.sh->threadPanel());
    REQUIRE(panel);
    h.win->setFocus(&panel->list().list());
    settle(h);
    CHECK(h.win->focusView() == &h.sh->threadComposer()->edit());
    h.sh->closeThread();
    settle(h);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
#endif
}

TEST("composer focus: keyboard traversal, inactive windows and hidden composers are respected") {
    Harness h;
    h.win->focusNext(false);
    auto *f = h.win->focusView();
    REQUIRE(h.win->focusVisible());
    settle(h);
    CHECK(h.win->focusView() == f);
    h.win->handle({.type = plat::EventType::FocusOut});
    h.win->setFocus(nullptr);
    settle(h);
    CHECK(h.win->focusView() == nullptr);
    h.win->handle({.type = plat::EventType::FocusIn});
    CHECK(h.win->focusView() == &h.sh->composer().edit());
    h.sh->showCanvas(true);
    h.win->setFocus(nullptr);
    settle(h);
    CHECK(h.win->focusView() == nullptr);
}

TEST("composer focus: sidebar blank clicks return to typing and search keeps its field") {
    Harness h;
    // Sidebar's first child is its click-focus scroll view.
    auto *scroll = h.sh->sidebar().child(0);
    REQUIRE(scroll);
    h.win->setFocus(scroll);
    settle(h);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
    h.sh->openSearch();
    settle(h);
    auto *searchField = h.win->focusView();
    REQUIRE(searchField);
    CHECK(searchField != &h.sh->composer().edit());
    CHECK(searchField->role() == ui::Role::TextInput);
    h.win->handle({.type = plat::EventType::KeyDown, .key = plat::Key::Escape});
    const auto deadline = base::monotonicMs() + 2000;
    while (h.win->focusView() != &h.sh->composer().edit() && base::monotonicMs() < deadline)
        app().pump(5);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
    h.sh->leaveWorkspace();
    h.win->setFocus(nullptr);
    settle(h);
    CHECK(h.win->focusView() == nullptr);
}

TEST("composer focus: a mouse click ends Tab navigation even on the same button") {
    Harness h;
    auto *b = h.win->root().add<ui::Button>("Test action");
    b->setFrame({20, 20, 120, 32});
    bool clicked = false;
    b->onClick = [&] { clicked = true; };
    for (int i = 0; i < 200 && h.win->focusView() != b; ++i)
        h.win->focusNext(false);
    REQUIRE(h.win->focusView() == b);
    REQUIRE(h.win->focusVisible());
    h.win->handle({.type = plat::EventType::PointerDown, .pos = {30, 30},
                   .button = plat::Button::Left});
    CHECK_FALSE(h.win->focusVisible());
    h.win->handle({.type = plat::EventType::PointerUp, .pos = {30, 30},
                   .button = plat::Button::Left});
    CHECK(clicked);
    CHECK(h.win->focusView() == &h.sh->composer().edit());
}

TEST("composer focus: the last multi-selection releases the channel and thread editors") {
    Harness h;
#ifdef MSGA_HAVE_MESSAGES
    auto *m = messages(h.win->root());
    REQUIRE(m);
    const auto ts = pickableTs(h, *m);
    REQUIRE(ts);
    m->startPicking(ts);
    REQUIRE(m->picking());
    m->pickClicked(ts, false);
    settle(h);
    CHECK_FALSE(m->picking());
    CHECK(h.win->focusView() == &h.sh->composer().edit());
    h.sh->openThread(h.sh->current(), ts);
    pump();
    auto *panel = static_cast<screens::ThreadPanel *>(h.sh->threadPanel());
    REQUIRE(panel);
    const auto deadline = base::monotonicMs() + 2000;
    while (panel->list().items().empty() && base::monotonicMs() < deadline)
        app().pump(5);
    REQUIRE(!panel->list().items().empty());
    panel->list().startPicking(ts);
    REQUIRE(panel->list().picking());
    panel->list().pickClicked(ts, false);
    settle(h);
    CHECK_FALSE(panel->list().picking());
    CHECK(h.win->focusView() == &h.sh->threadComposer()->edit());
#endif
}
