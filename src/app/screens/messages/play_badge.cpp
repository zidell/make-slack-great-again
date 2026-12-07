#include "app/screens/messages/play_badge.h"

#include "base/i18n.h"
#include "base/str.h"
#include "gfx/gfx.h"
#include "gfx/icons_generated.h"

#include <algorithm>
#include <cmath>

namespace screens {

namespace {

class PlayBadge final : public ui::View {
public:
    PlayBadge() { style().flex(1).alignSelf(ui::Align::Stretch); }
    ui::View   *hitTest(ui::PointF) override { return nullptr; }
    std::string accessibleName() const override { return i18n::tr("Play video"); }
    void        paint(gfx::Painter &p) override {
        const ui::RectF b = bounds();
        // 48 px, smaller on a small tile (never past 40 % of its short side).
        const float d = std::floor(std::min(48.f, std::min(b.w, b.h) * 0.4f));
        if (d < 16)
            return;
        const ui::PointF c{std::floor(b.x + b.w / 2), std::floor(b.y + b.h / 2)};
        p.fillCircle(c, d / 2, 0x99000000U);
        const float g = std::floor(d * 0.5f);
        // The triangle's weight sits left of its box: nudge it right.
        gfx::drawIcon(
            p, gfx::Icon::Play, {std::floor(c.x - g / 2 + d * 0.04f), std::floor(c.y - g / 2), g, g},
            0xffffffffU
        );
    }
};

} // namespace

bool isPlayBadge(const ui::View *v) {
    return v && v->childCount() == 0 && v->accessibleName() == i18n::tr("Play video");
}

bool isVideoFile(const model::File &f) {
    return str::startsWith(f.mime, "video/");
}

void addPlayBadge(ui::View *thumb, const model::File &f) {
    if (thumb && isVideoFile(f))
        thumb->add<PlayBadge>();
}

} // namespace screens
