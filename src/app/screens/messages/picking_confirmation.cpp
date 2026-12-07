#include "app/screens/messages/message_list.h"
#include "app/screens/messages/delete_confirmation.h"
#include "base/i18n.h"

#include <algorithm>

namespace screens {

void MessageList::confirmDeletePicked() {
    if (!_picking || _picked.empty() || !window())
        return;
    auto dialog = ui::Dialog::confirm(
        i18n::trn("Delete %n message?", "Delete %n messages?", int64_t(_picked.size())),
        i18n::tr("This action cannot be undone."),
        i18n::tr("Delete"), ui::Button::Kind::Danger, ui::themed(ui::C::FormTextMuted)
    );
    const auto conv = _conv;
    dialog->onAccepted = [this, alive = std::weak_ptr<char>(_alive), conv, picks = _picked]() mutable {
        if (alive.expired() || _conv != conv || !_picking)
            return;
        // Confirm only this snapshot, and recheck deletability after live updates.
        std::erase_if(picks, [&](Ts ts) {
            const auto *m = _ctx.store().findMessage(conv, ts);
            return !m || !canDelete(*m);
        });
        _picked = std::move(picks);
        deletePicked();
    };
    enableDeleteConfirmationKeys(*dialog);
    auto *raw = dialog.get();
    window()->showPopup(std::move(dialog));
    raw->focusPrimary();
}

} // namespace screens
