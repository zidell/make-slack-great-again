// The fork's Download without a dialog: a message's file goes straight into
// the OS Downloads folder, as a browser does, under a free name
// ("report (1).pdf" when "report.pdf" is taken). The file bar's Download
// asks downloadChooser() where to save: saveFile (the original's dialog)
// until main installs saveDownload, so the original's tests keep the dialog.
// saveDownload falls back to the dialog when there is no Downloads folder.
#pragma once

#include "screens/common/file_dialogs.h"

#include <string>
#include <string_view>

namespace screens {

// `name` made safe as one file name in a folder: separators and characters
// a file system refuses become '_', "" / "." / ".." become "file".
std::string downloadFileName(std::string_view name);

// A path in `dir` for `name` (made safe) that neither exists nor was handed
// out earlier this session: "a.pdf", then "a (1).pdf", "a (2).pdf", …
std::string freeDownloadPath(const std::string &dir, std::string_view name);

// Calls done with freeDownloadPath(Downloads, suggestedName) on the next UI
// turn; startDir is only for the fallback dialog.
void saveDownload(Context &ctx, std::string suggestedName, PathDone done, std::string startDir = {});

using SaveChooser = void (*)(Context &, std::string suggestedName, PathDone, std::string startDir);
// Where Download asks for its path; saveFile unless replaced.
SaveChooser &downloadChooser();

// Download's bytes are done with `to`: written (ok) or not. Null until main
// installs one (the fork's notice, screens/messages/download_notice.h).
using DownloadFinished = void (*)(const std::string &to, bool ok);
DownloadFinished &downloadFinished();

} // namespace screens
