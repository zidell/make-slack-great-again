#include "app/screens/messages/copy_image.h"

#include "app/screens/messages/rich.h"
#include "base/i18n.h"
#include "base/str.h"
#include "gfx/icons_generated.h"
#include "gfx/png_encode.h"
#include "ui/controls.h"

#include <string_view>
#include <utility>

namespace screens {

using i18n::tr;

namespace {

// The type the bytes say, else `named`: an unfurled picture's URL often has
// no extension, or the wrong one.
std::string pictureMime(std::string_view bytes, const std::string &named) {
    if (str::startsWith(bytes, "\x89PNG"))
        return "image/png";
    if (str::startsWith(bytes, "\xff\xd8\xff"))
        return "image/jpeg";
    if (str::startsWith(bytes, "GIF8"))
        return "image/gif";
    if (bytes.size() >= 12 && str::startsWith(bytes, "RIFF") && bytes.substr(8, 4) == "WEBP")
        return "image/webp";
    return named;
}

} // namespace

std::vector<plat::DataItem> imageClipboardItems(std::string bytes, const std::string &named) {
#ifdef _WIN32
    constexpr bool kBitmap = true;
#else
    constexpr bool kBitmap = false;
#endif
    const std::string           mime = pictureMime(bytes, named);
    const bool                  png  = mime == "image/png";
    gfx::Bitmap                 picture;
    std::vector<plat::DataItem> items;
    if ((!png || kBitmap) && gfx::decodeImage(bytes, &picture)) {
        if (!png)
            items.push_back({"image/png", gfx::encodePng(picture)});
        if (kBitmap)
            items.push_back({"image/bmp", gfx::encodeBmp(picture)});
    }
    items.insert(items.begin(), {mime, std::move(bytes)});
    return items;
}

void showCopyImageMenu(ui::Window &w, gfx::PointF at, std::function<void()> copy) {
    std::vector<ui::MenuItem> items(1);
    items[0].id    = 1;
    items[0].icon  = uint16_t(gfx::Icon::Copy);
    items[0].label = tr("Copy to clipboard");
    ui::Menu::popupAt(w, at, std::move(items), [copy = std::move(copy)](int) { copy(); });
}

std::function<void(bool)>
copyImageToast(Context &ctx, ui::View &viewer, std::weak_ptr<char> alive, gfx::PointF at) {
    return [&ctx, &viewer, alive = std::move(alive), at](bool ok) {
        if (alive.expired() || !viewer.window())
            return;
        showClickToast(
            ctx,
            *viewer.window(),
            ok ? tr("Copied") : tr("Couldn't copy the image"),
            ok ? 1400 : 3000,
            at
        );
    };
}

} // namespace screens
