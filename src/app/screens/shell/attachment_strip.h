#pragma once

#include "ui/view.h"
#include <algorithm>

namespace shell {

// Keep every chip reachable without growing the composer over the conversation.
class AttachmentStrip final : public ui::View {
public:
    AttachmentStrip(float chipWidth, float gap) : _step(chipWidth + gap), _gap(gap) {}
    void layout() override {
        auto *row = child(0);
        const float extent = 16 + row->childCount() * _step - _gap;
        _limit = std::max(0.f, extent - width());
        _offset = std::min(_limit, _offset);
        row->setFrame({-_offset, 0, width() + _limit, height()});
    }
    bool onEvent(ui::Event &e) override {
        if (e.type != ui::EventType::Scroll || !_limit)
            return false;
        const float delta = std::abs(e.dx) > std::abs(e.dy) ? e.dx : e.dy;
        return move(delta * (e.precise ? 1.f : _step));
    }
    void revealFocus(const ui::View *v) override {
        const float x = v->mapToWindow({0, 0}).x - mapToWindow({0, 0}).x;
        move(x < 0 ? x : std::max(0.f, x + v->width() - width()));
    }

private:
    bool move(float delta) {
        const float next = std::clamp(_offset + delta, 0.f, _limit);
        if (next == _offset)
            return false;
        _offset = next;
        layout();
        return true;
    }
    float _step, _gap, _limit = 0, _offset = 0;
};
} // namespace shell
