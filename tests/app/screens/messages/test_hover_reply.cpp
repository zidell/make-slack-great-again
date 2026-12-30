// The fork's "Reply in thread" on the hover toolbar (hover_reply.h): first,
// beside Delete's hook, on a channel's messages and not inside a thread.
#include "app/fake/fake_backend.h"
#include "app/screens/messages/hover_delete.h"
#include "app/screens/messages/hover_reply.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/messages/rows.h"
#include "app/screens/messages/toolbar_size.h"
#include "base/time.h"
#include "ui/harness.h"

using namespace screens;

namespace {

struct Fixture {
    model::Store      store;
    fake::FakeBackend backend{store, uitest::app().platform()};
    ImageCache        images{uitest::app().platform()};
    Context           ctx{uitest::app(), store, backend, images};
    uitest::Win       win{500, 600};
    MessageList      *list = win.root().add<MessageList>(ctx);
    model::Ts         ts   = (base::nowSecs() - 3600) * 1000000;
    model::ConvRef    conv;

    Fixture() {
        installDeleteToolbar(ctx);
        installReplyToolbar(ctx);
        model::User user;
        user.id          = "U1";
        user.displayName = "Tester";
        store.me         = store.addUser(user);
        model::Conversation c;
        c.id            = "C1";
        c.name          = "hover-reply";
        c.hasMoreBefore = false;
        conv            = store.addConversation(std::move(c));
        std::vector<model::Message> ms(2);
        for (size_t i = 0; i < 2; ++i) {
            ms[i].ts   = ts + model::Ts(i) * 60000000;
            ms[i].user = store.me;
            ms[i].text = "Message";
        }
        store.addPage(conv, std::move(ms));
    }
    MessageRow *row(model::Ts at) {
        const auto &items = list->items();
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].ts == at && items[i].kind == MessageList::ItemKind::Message)
                return static_cast<MessageRow *>(list->list().viewFor(int(i)));
        return nullptr;
    }
    bool hover(model::Ts at) { // once its row is there (a thread loads first)
        if (!win.until([&] { return row(at) != nullptr; }, 2000))
            return false;
        win.frame(8);
        list->rowHovered(row(at), true);
        win.frame();
        return list->toolbarRow() != nullptr;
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

} // namespace

TEST("hover reply: the first button opens the hovered message's thread to type in") {
    Fixture                f;
    std::vector<model::Ts> opened;
    int                    typing = 0;
    f.list->onReply         = [&](model::ConvRef, model::Ts t) { opened.push_back(t); };
    f.list->onReplyInThread = [&] { ++typing; };
    f.list->showConversation(f.conv);
    for (const model::Ts at : {f.ts, f.ts + 60000000, f.ts}) { // rows in turn: order kept
        REQUIRE(f.hover(at));
        ui::View *b = findTip(f.list, "Reply in thread");
        REQUIRE(b != nullptr);
        REQUIRE(b->visible());
        ui::View *bar = b->parent();
        CHECK(bar->child(0) == b);
        CHECK_STR(bar->child(1)->tooltip(), "Add reaction");
        CHECK_STR(bar->child(2)->tooltip(), "Save for later");
        CHECK_STR(bar->child(3)->tooltip(), "Delete message…");
        const ui::RectF r = b->windowRect();
        f.win.click(r.x + r.w / 2, r.y + r.h / 2);
        REQUIRE(!opened.empty());
        CHECK(opened.back() == at);
    }
    CHECK(opened.size() == 3);
    CHECK(typing == 3);
}

TEST("hover reply: none inside a thread") {
    Fixture f;
    f.list->showThread(f.conv, f.ts);
    REQUIRE(f.hover(f.ts));
    ui::View *b = findTip(f.list, "Reply in thread");
    REQUIRE(b != nullptr);
    CHECK(findTip(f.list, "Add reaction")->windowRect().w > 0); // the toolbar is up
    CHECK_FALSE(b->visible());
}

TEST("hover actions follow text size and fit the available width") {
    Fixture f;
    f.list->showConversation(f.conv);
    for (float scale : {1.f, 2.f, .6f, 1.f}) {
        uitest::app().setUserTextScale(scale);
        f.win.frame(4);
        REQUIRE(f.hover(f.ts));
        auto *reply = findTip(f.list, "Reply in thread");
        REQUIRE(reply);
        const float box = scale == 2 ? 44 : scale < 1 ? 24 : 28;
        CHECK(reply->width() == box);
        CHECK(reply->height() == box);
        CHECK(findTip(f.list, "Add reaction")->width() == box);
        CHECK(actionSize().glyph == std::round(16 * scale));
        CHECK(measureActions(*reply->parent(), 150).w <= 150);
    }
}
