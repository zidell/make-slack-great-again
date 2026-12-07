#include "app/fake/fake_backend.h"
#include "base/i18n.h"
#include "app/screens/messages/image_cache.h"
#include "app/screens/messages/message_dialogs.h"
#include "base/time.h"
#include "ui/controls.h"
#include "ui/harness.h"

using namespace screens;

TEST("delete focus: Enter deletes; Tab then Enter and Escape cancel and restore focus") {
    for (const auto key : {plat::Key::Enter, plat::Key::KpEnter, plat::Key::Tab, plat::Key::Escape}) {
        uitest::Win win(800, 600);
        model::Store store;
        fake::FakeBackend backend(store, uitest::app().platform());
        ImageCache images(uitest::app().platform());
        Context ctx{uitest::app(), store, backend, images};
        model::User user;
        user.id = "U1";
        user.displayName = "Tester";
        store.me = store.addUser(user);
        model::Conversation channel;
        channel.id = "C1";
        channel.name = "delete-focus";
        const auto conv = store.addConversation(std::move(channel));
        model::Message message;
        message.ts = (base::nowSecs() - 3600) * 1000000;
        message.user = store.me;
        message.text = "Only the fake backend may delete this";
        const auto ts = message.ts;
        std::vector<model::Message> messages;
        messages.push_back(std::move(message));
        store.addPage(conv, std::move(messages));
        auto *previous = win.root().add<ui::Button>("Previous");
        previous->focus();
        auto *dialog = showDeleteMessageDialog(ctx, *win.w, conv, ts);
        REQUIRE(dialog);
        win.frame();
        auto *focus = win.w->focusView();
        REQUIRE(focus);
        CHECK(focus->role() == ui::Role::Button);
        CHECK(dialog->isAncestorOf(focus));
        CHECK(focus->accessibleName() == i18n::tr("Delete"));
        win.key(key);
        if (key == plat::Key::Tab) {
            REQUIRE(win.w->topPopup() == dialog);
            CHECK(win.w->focusView()->accessibleName() == i18n::tr("Cancel"));
            win.key(plat::Key::Enter);
        }
        CHECK(win.w->topPopup() == nullptr);
        CHECK(win.w->focusView() == previous);
        const bool deleted = key == plat::Key::Enter || key == plat::Key::KpEnter;
        CHECK((store.findMessage(conv, ts) == nullptr) == deleted);
    }
}
