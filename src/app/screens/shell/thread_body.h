#pragma once

#include "ui/view.h"
#include <algorithm>

namespace shell {

// Keep the one-pixel separator and its shadow, but let either edge grab it.
class ThreadBody final : public ui::View {
public:
    ui::View *divider = nullptr;
    ui::View *panel = nullptr;

    ui::View *hitTest(ui::PointF p) override {
        if (divider && divider->visible()) {
            const auto &r = divider->frame();
            if (p.x >= r.x - 4 && p.x < r.x + r.w + 4 && p.y >= r.y && p.y < r.y + r.h)
                return divider;
        }
        return View::hitTest(p);
    }

    float panelWidth(float requested) const {
        return std::clamp(requested, 100.f, std::max(100.f, width() - 200 - divider->currentStyle().w));
    }

    void layout() override {
        if (panel && panel->visible()) {
            const float w = panelWidth(panel->currentStyle().w);
            if (w != panel->currentStyle().w)
                panel->style().width(w);
        }
        View::layout();
    }
};

} // namespace shell
