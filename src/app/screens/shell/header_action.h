#pragma once

#include "app/screens/common/action_size.h"
#include "screens/shell/nav_chrome.h"

namespace shell {

class HeaderAction : public GlyphButton {
public:
    HeaderAction(gfx::Icon icon, float box, float glyph, ui::C tint, std::string tip = {})
        : GlyphButton(icon, box, glyph, tint, std::move(tip)), _box(box), _glyph(glyph) {
        styleChanged();
    }
    void styleChanged() override {
        const auto size = screens::actionSize(_glyph, _box, 48);
        style().size(size.box, size.box);
        setGlyphSize(size.glyph);
    }

private:
    const float _box, _glyph;
};

} // namespace shell
