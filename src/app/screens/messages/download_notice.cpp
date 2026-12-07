#include "app/screens/messages/download_notice.h"

#include "base/file.h"
#include "base/i18n.h"
#include "text/text.h"
#include "ui/controls.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace screens {

using i18n::arg;
using i18n::tr;
using ui::C;

namespace {

// The click toast's chip (rich.h showClickToast): near-black, medium white
// text, 10/5 padding, radius 6, the arrow at the point.
class Chip final : public ui::Popup {
public:
    explicit Chip(std::string text) : _text(std::move(text)) {
        setModal(false);
        setCard(false);
        setPaintOutset(6);
    }
    ui::View *hitTest(ui::PointF) override { return nullptr; }
    ui::SizeF measureContent(float, float) override {
        if (!_l) {
            text::Style st = ui::font(ui::Font::Body);
            st.weight      = text::Weight::Medium;
            st.color       = ui::color(C::TooltipText);
            _l             = text::layoutPlain(_text, st, windowScale());
        }
        return {std::ceil(_l->width()) + 20, std::ceil(_l->height()) + 10 + 6};
    }
    void paint(gfx::Painter &p) override {
        if (!_l)
            measureContent(0, 0);
        const ui::RectF  w     = windowRect();
        const bool       below = w.y > anchor().y;
        const ui::RectF  body{0, below ? 6.f : 0.f, width(), height() - 6};
        const gfx::Color bg = ui::color(C::TooltipBg);
        p.dropShadow(body, 6, 5, {0, 1}, 0x30000000U);
        p.fillRoundRect(body, 6, bg);
        const float cx = std::clamp(anchor().x + anchor().w / 2 - w.x, 7.f, width() - 7);
        gfx::Path   a;
        if (below) {
            a.moveTo(cx - 7, body.y + 3);
            a.lineTo(cx + 7, body.y + 3);
            a.lineTo(cx, 0);
        } else {
            a.moveTo(cx - 7, body.bottom() - 3);
            a.lineTo(cx + 7, body.bottom() - 3);
            a.lineTo(cx, body.bottom() + 6);
        }
        a.close();
        p.fillPath(a, bg);
        _l->paint(p, snapPx({std::floor((width() - _l->width()) / 2), body.y + 5}));
    }

private:
    std::string                   _text;
    std::unique_ptr<text::Layout> _l;
};

// One download's chip: shown at `at` in the main window, replaced by the
// result's chip at the same point.
struct Notice {
    Context              *ctx = nullptr;
    ui::Window           *win = nullptr;
    ui::PointF            at;
    ui::Popup            *chip = nullptr;
    std::shared_ptr<bool> gone; // the chip closed (by us or the window)
    std::string           text;
};

std::map<std::string, Notice> &notices() {
    static std::map<std::string, Notice> m;
    return m;
}

// The result each finished path last showed (tests read it back).
std::map<std::string, std::string> &results() {
    static std::map<std::string, std::string> m;
    return m;
}

// Shows `text` at n.at, closing the chip shown before; closes it after ms
// (0: stays until replaced).
void show(Notice &n, std::string text, int ms) {
    if (n.chip && n.gone && !*n.gone)
        n.chip->close();
    n.text = std::move(text);
    n.chip = nullptr;
    if (!n.win)
        return;
    auto *c = new Chip(n.text);
    c->setAnchor({n.at.x, n.at.y - 2, 1, 4}, ui::Popup::Place::Tip);
    ui::Popup *raw  = n.win->showPopup(std::unique_ptr<ui::Popup>(c));
    auto       gone = std::make_shared<bool>(false);
    raw->onClosed   = [gone] { *gone = true; };
    n.chip          = raw;
    n.gone          = gone;
    if (ms > 0)
        n.ctx->app.addTimer(ms, false, [raw, gone] {
            if (!*gone)
                raw->close();
        });
}

} // namespace

PathDone noticing(Context &ctx, PathDone done) {
    Context *c = &ctx; // outlives every download (owned by main)
    return [c, done = std::move(done)](std::string path) {
        if (!path.empty()) {
            Notice &n = notices()[path];
            n.ctx     = c;
            n.win     = c->window;
            n.at      = c->window ? c->window->pointerPos() : ui::PointF{};
            show(n, arg(tr("Downloading %1"), std::string(file::baseName(path))), 0);
        }
        done(std::move(path));
    };
}

void saveDownloadWithNotice(
    Context &ctx, std::string suggestedName, PathDone done, std::string startDir
) {
    saveDownload(ctx, std::move(suggestedName), noticing(ctx, std::move(done)), std::move(startDir));
}

void noticeDownloadFinished(const std::string &to, bool ok) {
    auto it = notices().find(to);
    if (it == notices().end())
        return;
    Notice           n    = std::move(it->second);
    const std::string name = std::string(file::baseName(to));
    notices().erase(it);
    // The result outlives the map entry: its own timer closes it.
    show(n, ok ? arg(tr("Downloaded %1"), name) : arg(tr("Couldn't download %1"), name), ok ? 3000 : 5000);
    results()[to] = n.text;
}

std::string downloadNoticeText(const std::string &to) {
    if (auto it = notices().find(to); it != notices().end())
        return it->second.text;
    if (auto it = results().find(to); it != results().end())
        return it->second;
    return {};
}

} // namespace screens
