// The fork's Download feedback. With no save dialog any more, a click gave
// no sign it was taken (only the footer cog, on hover): now a slightly
// see-through chip at the top centre of the window says "Downloading <name>"
// until the bytes are on disk, then "Downloaded <name>" (3 s) or
// "Couldn't download <name>" (5 s).
#pragma once

#include "screens/common/download_target.h"

#include <string>

namespace screens {

// downloadChooser() for main: saveDownload, plus the chip once the path is
// known.
void saveDownloadWithNotice(
    Context &ctx, std::string suggestedName, PathDone done, std::string startDir
);
// `done`, after showing the chip for a non-empty path.
PathDone noticing(Context &ctx, PathDone done);
// downloadFinished() for main: the chip for `to` turns into the result.
void noticeDownloadFinished(const std::string &to, bool ok);

// What the chip for `to` says, or last said once finished (tests).
std::string downloadNoticeText(const std::string &to);

} // namespace screens
