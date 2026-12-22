// The fork's: a Bitmap as PNG or BMP file bytes, for the clipboard. A copied
// JPEG or GIF goes there as PNG too, the one picture type every app pastes.
#pragma once

#include "gfx/gfx.h"

#include <string>

namespace gfx {

// 8-bit RGB (RGBA when any pixel is translucent), deflate-compressed; "" for
// an empty bitmap.
std::string encodePng(const Bitmap &b);
// 24-bit, bottom-up, translucent pixels over white: what Windows' CF_DIB
// readers (Paint, chat apps) take; "" for an empty bitmap.
std::string encodeBmp(const Bitmap &b);

} // namespace gfx
