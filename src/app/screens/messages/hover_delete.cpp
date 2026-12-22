#include "app/screens/messages/hover_delete.h"
#include "app/screens/messages/message_list.h"
#include "app/screens/common/icon_button.h"
#include "base/i18n.h"
#include "gfx/icons_generated.h"

namespace screens {

void installDeleteToolbar(Context &ctx) {
    ctx.styleMessageToolbar = [](MessageList &list, const model::Message &m) {
        list.useDeleteToolbar(m);
    };
}

void MessageList::useDeleteToolbar(const model::Message &m) {
    // Reuse Forward's existing action button and move it after Save.
    auto *button = static_cast<IconButton *>(_tbForward);
    button->setIcon(gfx::Icon::Trash2);
    button->setTooltip(i18n::tr("Delete message…"));
    button->setVisible(canDelete(m));
    const auto conv = _conv;
    const auto ts = m.ts;
    button->onClick = [this, conv, ts] {
        if (_conv != conv)
            return;
        if (const auto *msg = message(ts); msg && canDelete(*msg))
            runMenuAction(ts, kDelete);
    };
    const int at = _toolbar->child(0) == _tbReply ? 3 : 2; // hover_reply.h puts one first
    if (_toolbar->child(size_t(at)) != button)
        _toolbar->adopt(_toolbar->remove(button), at);
}

} // namespace screens
