#include "app/fake/fake_backend.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/messages/rows.h"
#include "app/screens/messages/hover_delete.h"
#include "app/screens/common/icon_button.h"
#include "base/time.h"
#include "base/i18n.h"
#include "ui/controls.h"
#include "gfx/icons_generated.h"
#include "ui/harness.h"
using namespace screens;
namespace {
struct Fixture {
    model::Store store;
    fake::FakeBackend backend{store, uitest::app().platform()};
    ImageCache images{uitest::app().platform()};
    Context ctx{uitest::app(), store, backend, images};
    uitest::Win win{400, 600};
    MessageList *list = win.root().add<MessageList>(ctx);
    model::Ts ts = (base::nowSecs() - 3600) * 1000000;
    model::ConvRef conv;

    Fixture() {
        model::User user;
        user.id = "U1";
        user.displayName = "Tester";
        store.me = store.addUser(user);
        model::Conversation c;
        c.id = "C1";
        c.name = "empty-picking";
        c.hasMoreBefore = false;
        conv = store.addConversation(std::move(c));
    }
    void show(model::Message m) {
        m.ts = ts;
        m.user = store.me;
        model::Message next;
        next.ts = ts + 60000000;
        next.user = store.me;
        next.text = "Neighbour must stay unselected";
        std::vector<model::Message> messages;
        messages.push_back(std::move(m));
        messages.push_back(std::move(next));
        store.addPage(conv, std::move(messages));
        list->showConversation(conv);
        win.frame(8);
    }
    MessageRow *row() {
        const auto &items = list->items();
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].ts == ts && items[i].kind == MessageList::ItemKind::Message)
                return static_cast<MessageRow *>(list->list().viewFor(int(i)));
        return nullptr;
    }
};
}

TEST("empty picking: the last deselection exits and the next selection starts fresh") {
    Fixture f;
    model::Message m;
    m.text = "Pick this message";
    f.show(std::move(m));
    f.list->startPicking(f.ts);
    REQUIRE(f.list->picking());
    auto *row = f.row();
    REQUIRE(row);
    const auto p = row->mapToWindow({row->width() / 2, row->height() / 2});
    f.win.click(p.x, p.y);
    CHECK_FALSE(f.list->picking());
    CHECK(f.list->pickedMessages().empty());
    // With the mode closed another ordinary click cannot start picking.
    f.list->pickClicked(f.ts + 60000000, true);
    CHECK_FALSE(f.list->picking());
    f.list->startPicking(f.ts + 60000000);
    CHECK(f.list->picking());
    CHECK(f.list->pickedMessages() == std::vector<model::Ts>{f.ts + 60000000});
}

TEST("empty picking: removing some picks keeps the mode; removing all ends it") {
    Fixture f;
    model::Message m;
    m.text = "First";
    f.show(std::move(m));
    f.list->startPicking(f.ts);
    f.list->pickClicked(f.ts + 60000000, false);
    REQUIRE(f.list->pickedMessages().size() == 2);
    f.list->pickClicked(f.ts, false);
    CHECK(f.list->picking());
    CHECK(f.list->pickedMessages().size() == 1);
    f.list->pickClicked(f.ts + 60000000, false);
    CHECK_FALSE(f.list->picking());
}

TEST("empty picking: external deletion prunes picks and ends the last selection") {
    Fixture f;
    model::Message m;
    m.text = "First";
    f.show(std::move(m));
    f.list->startPicking(f.ts);
    f.list->pickClicked(f.ts + 60000000, false);
    f.store.removeMessage(f.conv, f.ts);
    REQUIRE(f.list->picking());
    CHECK(f.list->pickedMessages() == std::vector<model::Ts>{f.ts + 60000000});
    f.store.removeMessage(f.conv, f.ts + 60000000);
    CHECK_FALSE(f.list->picking());
    CHECK(f.list->pickedMessages().empty());
}

TEST("empty picking: an unpickable initial message does not open an empty mode") {
    Fixture f;
    model::Message m;
    m.text = "Pending message";
    m.pending = true;
    f.show(std::move(m));
    auto *before = f.win.w->focusView();
    f.list->startPicking(f.ts);
    CHECK_FALSE(f.list->picking());
    CHECK(f.list->pickedMessages().empty());
    CHECK(f.win.w->focusView() == before);
}

TEST("empty picking: Delete and Backspace delete only picked messages from the focused list") {
    for (const auto key : {plat::Key::Delete, plat::Key::Backspace}) {
      for (const auto confirm : {plat::Key::Enter, plat::Key::KpEnter,
                                plat::Key::Delete, plat::Key::Backspace}) {
        Fixture f;
        model::Message m;
        m.text = "First selected message";
        f.show(std::move(m));
        const auto second = f.ts + 60000000;
        const auto unselected = f.ts + 120000000;
        model::Message keep;
        keep.ts = unselected;
        keep.user = f.store.me;
        keep.text = "Keep this message";
        std::vector<model::Message> page;
        page.push_back(std::move(keep));
        f.store.addPage(f.conv, std::move(page));
        f.win.frame();
        f.list->startPicking(f.ts);
        // Select the second row with an actual click, preserving list focus.
        const auto &items = f.list->items();
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].ts != second || items[i].kind != MessageList::ItemKind::Message)
                continue;
            auto *row = f.list->list().viewFor(int(i));
            REQUIRE(row);
            const auto p = row->mapToWindow({8, row->height() / 2});
            f.win.click(p.x, p.y);
            break;
        }
        REQUIRE(f.list->pickedMessages().size() == 2);
        for (const auto mod : {plat::ModShift, plat::ModCtrl, plat::ModAlt, plat::ModSuper}) {
            f.win.chord(mod, key);
            CHECK(f.list->picking());
            CHECK(f.store.findMessage(f.conv, f.ts));
            CHECK(f.store.findMessage(f.conv, second));
        }
        ui::Event repeat{ui::EventType::KeyDown};
        repeat.key = key;
        repeat.repeat = true;
        ui::View *view = f.list;
        CHECK(view->onEvent(repeat));
        CHECK(f.list->pickedMessages().size() == 2);
        f.win.key(key);
        REQUIRE(f.win.w->topPopup());
        CHECK(f.list->picking());
        CHECK(f.store.findMessage(f.conv, f.ts));
        CHECK(f.store.findMessage(f.conv, second));
        f.win.key(plat::Key::Escape); // cancel keeps both picks
        CHECK(f.win.w->topPopup() == nullptr);
        CHECK(f.list->pickedMessages().size() == 2);
        f.win.key(key);
        REQUIRE(f.win.w->topPopup());
        f.win.key(confirm);
        CHECK_FALSE(f.list->picking());
        CHECK(f.list->pickedMessages().empty());
        CHECK(f.store.findMessage(f.conv, f.ts) == nullptr);
        CHECK(f.store.findMessage(f.conv, second) == nullptr);
        CHECK(f.store.findMessage(f.conv, unselected));
        CHECK(f.win.w->topPopup() == nullptr);
        f.win.key(key); // an idle list cannot delete the next message
        CHECK(f.store.findMessage(f.conv, unselected));
      }
    }
}

TEST("empty picking: Escape cancels picks and Delete leaves text-only selection intact") {
    Fixture f;
    model::Message m;
    m.text = "Keep this message";
    f.show(std::move(m));
    f.list->startPicking(f.ts);
    f.win.key(plat::Key::Escape);
    CHECK_FALSE(f.list->picking());
    CHECK(f.store.findMessage(f.conv, f.ts));
    f.list->select({f.ts, 0}, {f.ts, 4});
    for (const auto key : {plat::Key::Delete, plat::Key::Backspace}) {
        f.win.key(key);
        CHECK(f.list->hasSelection());
        CHECK(f.store.findMessage(f.conv, f.ts));
    }
}

TEST("empty picking: the bulk button confirms, Cancel keeps picks, and Backspace reopens") {
    Fixture f;
    model::Message m;
    m.text = "First message";
    f.show(std::move(m));
    f.list->startPicking(f.ts);
    f.list->pickClicked(f.ts + 60000000, false);
    f.win.frame();
    auto find = [&](auto &self, ui::View *v, const std::string &name) -> ui::View * {
        if (v->accessibleName() == name && v->role() == ui::Role::Button)
            return v;
        for (size_t i = 0; i < v->childCount(); ++i)
            if (auto *found = self(self, v->child(i), name))
                return found;
        return nullptr;
    };
    auto *button = find(find, f.list, i18n::arg(i18n::tr("Delete %1"), "2"));
    REQUIRE(button);
    const auto p = button->mapToWindow({button->width() / 2, button->height() / 2});
    f.win.click(p.x, p.y);
    REQUIRE(f.win.w->topPopup());
    CHECK(f.win.w->focusView()->accessibleName() == i18n::tr("Delete"));
    f.win.key(plat::Key::Tab);
    CHECK(f.win.w->focusView()->accessibleName() == i18n::tr("Cancel"));
    f.win.key(plat::Key::Enter);
    CHECK(f.win.w->topPopup() == nullptr);
    CHECK(f.list->pickedMessages().size() == 2);
    CHECK(f.store.findMessage(f.conv, f.ts));
    CHECK(f.store.findMessage(f.conv, f.ts + 60000000));
    f.win.key(plat::Key::Backspace);
    REQUIRE(f.win.w->topPopup());
    // A live deletion while confirming must not invalidate the remaining snapshot.
    f.store.removeMessage(f.conv, f.ts);
    f.win.key(plat::Key::Delete);
    CHECK(f.win.w->topPopup() == nullptr);
    CHECK_FALSE(f.list->picking());
    CHECK(f.store.findMessage(f.conv, f.ts + 60000000) == nullptr);
}

TEST("empty picking: a stale confirmation cannot delete from a changed or destroyed list") {
    for (const bool destroy : {false, true}) {
        Fixture f;
        model::Message m;
        m.text = "Keep this message";
        f.show(std::move(m));
        f.list->startPicking(f.ts);
        f.win.key(plat::Key::Delete);
        REQUIRE(f.win.w->topPopup());
        if (destroy) {
            auto removed = f.win.root().remove(f.list);
            removed.reset();
        } else {
            f.list->clear();
        }
        f.win.key(plat::Key::Enter);
        CHECK(f.win.w->topPopup() == nullptr);
        CHECK(f.store.findMessage(f.conv, f.ts));
    }
}

TEST("empty picking: hover Delete replaces Forward, follows Save, and requires confirmation") {
    Fixture f;
    installDeleteToolbar(f.ctx);
    model::Message m;
    m.text = "Delete from hover";
    f.show(std::move(m));
    auto *row = f.row();
    REQUIRE(row);
    f.list->rowHovered(row, true);
    f.win.frame();
    auto find = [&](auto &self, ui::View *v, const std::string &tooltip) -> ui::View * {
        if (v->tooltip() == tooltip)
            return v;
        for (size_t i = 0; i < v->childCount(); ++i)
            if (auto *found = self(self, v->child(i), tooltip))
                return found;
        return nullptr;
    };
    auto *button = find(find, f.list, i18n::tr("Delete message…"));
    REQUIRE(button);
    CHECK(find(find, f.list, i18n::tr("Forward message")) == nullptr);
    auto *toolbar = button->parent();
    CHECK(toolbar->child(2) == button);
    CHECK(toolbar->child(1)->tooltip() == i18n::tr("Save for later"));
    CHECK(static_cast<IconButton *>(button)->icon() == gfx::Icon::Trash2);
    CHECK(button->visible());
    const auto p = button->mapToWindow({button->width() / 2, button->height() / 2});
    f.win.click(p.x, p.y);
    REQUIRE(f.win.w->topPopup());
    CHECK(f.store.findMessage(f.conv, f.ts));
    f.win.key(plat::Key::Escape);
    CHECK(f.store.findMessage(f.conv, f.ts));
    f.list->useDeleteToolbar(*f.store.findMessage(f.conv, f.ts));
    static_cast<ui::Clickable *>(button)->activate();
    REQUIRE(f.win.w->topPopup());
    f.win.key(plat::Key::Backspace);
    CHECK(f.store.findMessage(f.conv, f.ts) == nullptr);
    CHECK(f.store.findMessage(f.conv, f.ts + 60000000));
    // Deletion is unavailable after ownership/permissions change.
    f.store.me = model::kNoUser;
    f.list->useDeleteToolbar(*f.store.findMessage(f.conv, f.ts + 60000000));
    CHECK_FALSE(button->visible());
    static_cast<ui::Clickable *>(button)->activate();
    CHECK(f.win.w->topPopup() == nullptr);
    CHECK(f.store.findMessage(f.conv, f.ts + 60000000));
}
