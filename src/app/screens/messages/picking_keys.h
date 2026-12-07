#pragma once

#include "app/screens/messages/message_list.h"

namespace screens {

inline bool handlePickingKey(MessageList &list, const ui::Event &e) {
    if (!list.picking() || (e.mods & ui::kModMask) ||
        (e.key != plat::Key::Delete && e.key != plat::Key::Backspace))
        return false;
    if (!e.repeat)
        list.confirmDeletePicked();
    return true;
}

} // namespace screens
