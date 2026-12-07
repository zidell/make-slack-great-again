// The fork's play button over a video's thumbnail (play_badge.h): a video
// gets one filling its picture, an image none.
#include "app/fake/fake_backend.h"
#include "app/screens/messages/image_cache.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/messages/play_badge.h"
#include "base/time.h"
#include "ui/harness.h"

using namespace screens;

namespace {

struct Fixture {
    model::Store      store;
    fake::FakeBackend backend{store, uitest::app().platform()};
    ImageCache        images{uitest::app().platform()};
    Context           ctx{uitest::app(), store, backend, images};
    uitest::Win       win{500, 700};
    MessageList      *list = win.root().add<MessageList>(ctx);
    model::ConvRef    conv;

    Fixture() {
        list->style().flex(1);
        model::User user;
        user.id          = "U1";
        user.displayName = "Tester";
        store.me         = store.addUser(user);
        model::Conversation c;
        c.id            = "C1";
        c.name          = "play-badge";
        c.hasMoreBefore = false;
        conv            = store.addConversation(std::move(c));
    }
    void show(model::File f) {
        model::Message m;
        m.ts   = (base::nowSecs() - 3600) * 1000000;
        m.user = store.me;
        m.extras().files.push_back(std::move(f));
        std::vector<model::Message> ms;
        ms.push_back(std::move(m));
        store.addPage(conv, std::move(ms));
        list->showConversation(conv);
        win.frame(8);
    }
};

void collect(const ui::View *v, std::vector<const ui::View *> &out) {
    if (isPlayBadge(v))
        out.push_back(v);
    for (size_t i = 0; i < v->childCount(); ++i)
        collect(v->child(i), out);
}

std::vector<const ui::View *> badges(Fixture &f) {
    std::vector<const ui::View *> out;
    collect(&f.win.root(), out);
    return out;
}

model::File makeFile(const char *mime, const char *name) {
    model::File f;
    f.id     = name;
    f.name   = name;
    f.mime   = mime;
    f.path   = std::string("https://files.test/") + name;
    f.width  = 640;
    f.height = 360;
    return f;
}

} // namespace

TEST("play badge: a video's poster gets one, filling the picture") {
    Fixture     fx;
    model::File v = makeFile("video/mp4", "clip.mp4");
    v.thumb       = "https://files.test/poster.jpg";
    fx.show(v);
    const auto b = badges(fx);
    REQUIRE(b.size() == 1);
    CHECK(b[0]->frame().w == b[0]->parent()->frame().w);
    CHECK(b[0]->frame().h == b[0]->parent()->frame().h);
    CHECK(b[0]->frame().w > 100);
}

TEST("play badge: an image gets none") {
    Fixture fx;
    fx.show(makeFile("image/png", "photo.png"));
    CHECK(badges(fx).empty());
}
