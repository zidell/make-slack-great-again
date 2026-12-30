#pragma once

#include "app/screens/common/action_size.h"
#include "app/screens/common/icon_button.h"

#include <utility>

namespace screens {

// Both hover cards contain only IconButtons. Count after the per-message
// actions have been added and hidden. Reserve the card padding and gaps.
inline ui::SizeF measureActions(ui::View &bar, float available) {
    int count = 0;
    for (size_t i = 0; i < bar.childCount(); ++i)
        count += bar.child(i)->visible();
    const float limit = std::floor((available - 16 - 4 * (count - 1)) / std::max(1, count));
    const auto size = actionSize(16, 28, std::max(12.f, limit));
    for (size_t i = 0; i < bar.childCount(); ++i) {
        auto &button = *static_cast<IconButton *>(bar.child(i));
        if (!button.visible())
            continue;
        if (std::as_const(button).style().w != size.box)
            button.style().size(size.box, size.box);
        button.setGlyphSize(size.glyph);
    }
    return bar.measure(ui::kInf, ui::kInf);
}

} // namespace screens
