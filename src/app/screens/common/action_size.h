#pragma once

#include "ui/view.h"

#include <algorithm>
#include <cmath>

namespace screens {

// Keep the padding around a glyph usable even at the smallest text size.
struct ActionSize {
    float glyph, box;
};

inline ActionSize actionSize(float icon = 16, float box = 28, float limit = ui::kInf) {
    const float scale = ui::app() ? ui::app()->userTextScale() : 1.f;
    const float glyph = std::min(std::round(icon * scale), limit - 4);
    return {glyph, std::min(limit, std::max(24.f, box + glyph - icon))};
}

} // namespace screens
