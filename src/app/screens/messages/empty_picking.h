// Empty multi-selection is idle conversation UI, including when the last
// selected message disappears through an external update.
#pragma once
#include "app/screens/messages/message_list.h"

namespace screens {
inline bool finishEmptyPicking(MessageList &list) {
    if (!list.picking() || !list.pickedMessages().empty())
        return false;
    list.stopPicking();
    return true;
}
} // namespace screens
