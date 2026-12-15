#include "fake_shell.h"

#ifdef MSGA_HAVE_MESSAGES
TEST("thread: drag from either side of the divider, including moves before layout") {
    Harness h;
    h.sh->openThread(h.sh->current(), h.store.conversation(h.sh->current()).messages.back().ts);
    pump();
    auto *panel = h.sh->threadPanel();
    REQUIRE(panel);
    for (int offset : {-4, 3}) {
        const auto r = panel->windowRect();
        const plat::Point p{r.x + offset, r.y + 100};
        const int dx = offset < 0 ? -48 : 24;
        h.win->handle({.type = plat::EventType::PointerDown, .pos = p, .button = plat::Button::Left});
        h.win->handle({.type = plat::EventType::PointerMove, .pos = {p.x + dx / 2, p.y}});
        h.win->handle({.type = plat::EventType::PointerMove, .pos = {p.x + dx, p.y}});
        h.win->handle({.type = plat::EventType::PointerUp, .pos = {p.x + dx, p.y},
                       .button = plat::Button::Left});
        pump();
        CHECK(panel->windowRect().x == r.x + dx);
        CHECK(h.settings.threadWidth == r.w - dx);
    }
}
#endif
