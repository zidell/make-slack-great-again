#include "app/screens/messages/hover_reply.h"

#include "app/screens/messages/message_list.h"
#include "base/i18n.h"
#include "gfx/icons_generated.h"

#include <algorithm>
#include <utility>

namespace screens {

void installReplyToolbar(Context &ctx) {
    ctx.styleMessageToolbar = [before = std::move(ctx.styleMessageToolbar)](
                                  MessageList &list, const model::Message &m
                              ) {
        if (before)
            before(list, m);
        list.useReplyToolbar(m);
    };
}

void MessageList::useReplyToolbar(const model::Message &m) {
    if (!_tbReply)
        _tbReply = addToolbarButton(gfx::Icon::MessageSquareReply, i18n::tr("Reply in thread"));
    const std::vector<ui::MenuItem> items = menuItems(m.ts);
    _tbReply->setVisible(std::any_of(items.begin(), items.end(), [](const ui::MenuItem &i) {
        return i.id == kReply && !i.separator;
    }));
    _tbReply->onClick = [this, conv = _conv, ts = m.ts] {
        if (_conv == conv)
            runMenuAction(ts, kReply);
    };
    // First: the toolbar is right-aligned, so the other buttons stay in place.
    if (_toolbar->child(0) != _tbReply)
        _toolbar->adopt(_toolbar->remove(_tbReply), 0);
}

} // namespace screens
