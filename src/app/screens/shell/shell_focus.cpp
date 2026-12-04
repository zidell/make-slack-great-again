// An idle conversation always owns text input. Click-focus on a scroll
// view is temporary; real text fields, selections, modal UI and explicit
// keyboard navigation keep the keyboard until that task is finished.
#include "screens/shell/shell.h"
#include "screens/shell/message_search.h"
#ifdef MSGA_HAVE_MESSAGES
#include "app/screens/messages/message_list.h"
#include "app/screens/messages/thread_panel.h"
#endif

namespace shell {
namespace {
bool shown(const ui::View *v) {
    for (; v; v = v->parent())
        if (!v->visible())
            return false;
    return true;
}
} // namespace

void Shell::restoreComposerFocus() {
    if (!_signedIn || _current == model::kNoConv || !_win.isActive() ||
        _settingsDlg || _search->visible() ||
        _win.topPopup([](const ui::Popup &p) { return p.modal(); }))
        return;
    ui::View *f = _win.focusView();
    if (f && (f->role() == ui::Role::TextInput || _win.focusVisible()))
        return;
#ifdef MSGA_HAVE_MESSAGES
    // Copy/Escape and bulk-selection commands belong to the selected list.
    for (ui::View *v = f; v; v = v->parent()) {
        if (v == _messages) {
            auto *list = static_cast<screens::MessageList *>(_messages);
            if (list->hasSelection() || list->picking())
                return;
        }
    }
    auto *panel = static_cast<screens::ThreadPanel *>(threadPanel());
    if (threadOpen() && panel && f && panel->isAncestorOf(f)) {
        if (panel->list().hasSelection() || panel->list().picking())
            return;
        if (auto *c = threadComposer(); c && shown(c) && c->edit().enabled()) {
            c->edit().focus();
            return;
        }
    }
#endif
    if (shown(_composer) && _composer->edit().enabled())
        _composer->edit().focus();
}
} // namespace shell
