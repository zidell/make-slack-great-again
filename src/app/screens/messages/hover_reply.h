// The fork's "Reply in thread" on the hover toolbar, its first button: what
// the message menu's item does, wherever that menu offers it.
#pragma once

namespace screens {
struct Context;
// Runs after the hook already installed (installDeleteToolbar).
void installReplyToolbar(Context &ctx);
} // namespace screens
