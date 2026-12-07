#pragma once

#include "ui/controls.h"

namespace screens {

// A second delete press confirms; holding the opener down must not confirm.
inline void enableDeleteConfirmationKeys(ui::Dialog &dialog) {
    dialog.keyFilter = [&dialog](const ui::Event &e) {
        if ((e.key != plat::Key::Delete && e.key != plat::Key::Backspace) ||
            (e.mods & ui::kModMask))
            return false;
        if (!e.repeat)
            dialog.accept();
        return true;
    };
}

} // namespace screens
