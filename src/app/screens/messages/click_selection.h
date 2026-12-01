// The fork's message selection policy; shared by all platform backends.
#pragma once

#include "app/screens/messages/rich.h"

namespace screens {

struct MessageClickRange {
    uint32_t from, to;
};

inline MessageClickRange
messageClickRange(SelectableText &label, ui::PointF local, uint32_t base, int clicks) {
    // MessageList clamps the end to the message's joined selectable text,
    // including blocks outside the viewport. Never include a neighbour.
    if (clicks >= 3)
        return {0, UINT32_MAX};
    uint32_t from = 0, to = 0;
    label.lineAt(local, &from, &to);
    return {base + from, base + to};
}

} // namespace screens
