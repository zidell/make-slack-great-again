#include "app/fake/fake_backend.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/messages/rows.h"
#include "app/screens/messages/table_view.h"
#include "base/time.h"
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
        c.name = "selection";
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
    void click(SelectableText &label, int count, float y = 2) {
        const auto p = label.textView().mapToWindow({2, y});
        win.clickN(p.x, p.y, count);
    }
};
}

TEST("message clicks: double selects a visual line; triple selects every body block") {
    Fixture f;
    model::Message m;
    m.text = "First line with several words\nSecond line\n```code block\nnext code line```\nLast paragraph";
    f.show(std::move(m));
    auto *row = f.row();
    REQUIRE(row != nullptr);
    const auto &labels = row->selectionLabels();
    REQUIRE(labels.size() >= 3);
    f.click(*labels.front(), 2);
    CHECK_STR(f.list->selectedText(), "First line with several words");
    f.click(*labels[1], 2);
    CHECK_STR(f.list->selectedText(), "code block");
    f.click(*labels[1], 3);
    CHECK_STR(f.list->selectedText(), "First line with several words\nSecond line\ncode block\nnext code line\nLast paragraph");
    f.win.chord(plat::primaryMod(), plat::Key::C);
    std::string copied;
    bool done = false;
    uitest::app().platform().requestClipboard("text/plain;charset=utf-8", [&](std::optional<std::string> text) {
        copied = text.value_or("");
        done = true;
    });
    REQUIRE(f.win.until([&] { return done; }));
    CHECK_STR(copied, f.list->selectedText());
    f.win.key(plat::Key::Escape);
    CHECK_FALSE(f.list->hasSelection());
}

TEST("message clicks: a wrapped line stays within its visual boundaries") {
    Fixture f;
    model::Message m;
    for (int i = 0; i < 24; ++i)
        m.text += "word ";
    const auto full = m.text;
    f.show(std::move(m));
    auto *row = f.row();
    REQUIRE(row != nullptr);
    auto &label = *row->selectionLabels().front();
    f.click(label, 2);
    const auto line = f.list->selectedText();
    CHECK(!line.empty());
    CHECK(line.size() < full.size());
    CHECK(full.substr(0, line.size()) == line);
    f.click(label, 3);
    CHECK_STR(f.list->selectedText(), full);
}

TEST("message clicks: double selects a table row; triple includes surrounding blocks") {
    Fixture f;
    model::Message m;
    model::Block intro;
    intro.kind = model::Block::Kind::Text;
    intro.text = "Introduction";
    m.extras().blocks.push_back(intro);
    model::Block table;
    table.kind = model::Block::Kind::Table;
    table.rows = {{"Name", "Score"}, {"Ann", "12"}};
    m.extras().blocks.push_back(table);
    f.show(std::move(m));
    auto *row = f.row();
    REQUIRE(row != nullptr);
    REQUIRE(row->selectionLabels().size() == 2);
    auto &label = *row->selectionLabels()[1];
    f.click(label, 2, 14);
    CHECK_STR(f.list->selectedText(), "Name\tScore");
    f.click(label, 3, 14);
    CHECK_STR(f.list->selectedText(), "Introduction\nName\tScore\nAnn\t12");
}
