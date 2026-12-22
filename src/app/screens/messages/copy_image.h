// The fork's "Copy to clipboard" in the picture viewers: the button on the
// file viewer's bar and the right-click menu. MessageList::copyImage fetches
// the original; this is what goes on the clipboard and what the user sees.
#pragma once

#include "app/screens/messages/context_fwd.h"
#include "gfx/gfx.h"
#include "plat/plat.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ui {
class View;
class Window;
} // namespace ui

namespace screens {

// A picture file's bytes as clipboard items: as they are, and as PNG when
// they are another type (most apps paste no JPEG or GIF); on Windows also as
// a bitmap, for apps that read only CF_DIB. Decodes and encodes: call it on a
// worker. `mime` counts only when the bytes don't tell. Bytes this build can't decode go as they are alone.
std::vector<plat::DataItem> imageClipboardItems(std::string bytes, const std::string &mime);

// The viewers' context menu at a window point: its one item runs `copy`.
void showCopyImageMenu(ui::Window &w, gfx::PointF at, std::function<void()> copy);

// For copyImage's `done`: "Copied" (or that it failed) by the window point
// `at`, as long as `viewer` is open (`alive` lasts).
std::function<void(bool)>
copyImageToast(Context &ctx, ui::View &viewer, std::weak_ptr<char> alive, gfx::PointF at);

} // namespace screens
