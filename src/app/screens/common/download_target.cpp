#include "screens/common/download_target.h"

#include "base/file.h"

#include <set>

namespace screens {

namespace {

// Paths handed out this session: two downloads of the same name started
// before either is on disk still get different files.
std::set<std::string> &handedOut() {
    static std::set<std::string> s;
    return s;
}

} // namespace

SaveChooser &downloadChooser() {
    static SaveChooser c = [](Context &ctx, std::string name, PathDone done, std::string dir) {
        saveFile(ctx, std::move(name), std::move(done), std::move(dir));
    };
    return c;
}

DownloadFinished &downloadFinished() {
    static DownloadFinished f = nullptr;
    return f;
}

std::string downloadFileName(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (const char c : name) {
        const unsigned char u   = static_cast<unsigned char>(c);
        const bool          bad = u < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' ||
                         c == '?' || c == '"' || c == '<' || c == '>' || c == '|';
        out += bad ? '_' : c;
    }
    // Windows drops trailing dots and spaces; trim them everywhere.
    while (!out.empty() && (out.back() == ' ' || out.back() == '.'))
        out.pop_back();
    if (out.empty())
        out = "file";
    return out;
}

std::string freeDownloadPath(const std::string &dir, std::string_view name) {
    const std::string safe = downloadFileName(name);
    const size_t      dot  = safe.rfind('.');
    // "a.pdf" → "a" + ".pdf"; a dot-file (".bashrc") or no dot: all stem.
    const bool        ext  = dot != std::string::npos && dot > 0;
    const std::string stem = ext ? safe.substr(0, dot) : safe;
    const std::string tail = ext ? safe.substr(dot) : std::string();
    for (int i = 0;; ++i) {
        const std::string candidate = i == 0 ? safe : stem + " (" + std::to_string(i) + ")" + tail;
        std::string       path      = file::join(dir, candidate);
        if (!file::exists(path) && handedOut().insert(path).second)
            return path;
    }
}

void saveDownload(Context &ctx, std::string suggestedName, PathDone done, std::string startDir) {
    const std::string dir = ctx.app.platform().standardDir(plat::StandardDir::Downloads);
    if (dir.empty() || !file::makeDirs(dir)) {
        saveFile(ctx, std::move(suggestedName), std::move(done), std::move(startDir));
        return;
    }
    std::string path = freeDownloadPath(dir, suggestedName);
    // saveFile answers later, never inside the call; keep that.
    ctx.app.platform().post([done = std::move(done), path = std::move(path)]() mutable {
        done(std::move(path));
    });
}

} // namespace screens
