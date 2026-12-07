// The fork's dialog-free Download (download_target.h): safe names, and a
// taken name gets " (n)" before its extension.
#include "app/screens/common/download_target.h"
#include "base/file.h"
#include "support/test.h"

#include <cstdlib>
#include <string>

using namespace screens;

namespace {

std::string scratchDir(const char *leaf) {
    const char       *t   = std::getenv("TMPDIR");
    const std::string dir = file::join(t && *t ? t : "/tmp", std::string("msga-dl-test-") + leaf);
    file::removeTree(dir);
    file::makeDirs(dir);
    return dir;
}

} // namespace

TEST("download target: names are made safe as one file") {
    CHECK_STR(downloadFileName("report.pdf"), "report.pdf");
    CHECK_STR(downloadFileName("a/b\\c:d.txt"), "a_b_c_d.txt");
    CHECK_STR(downloadFileName(""), "file");
    CHECK_STR(downloadFileName(".."), "file");
    CHECK_STR(downloadFileName("notes. "), "notes");
    CHECK_STR(downloadFileName("회의록.hwp"), "회의록.hwp");
}

TEST("download target: a taken name gets a number before the extension") {
    const std::string dir = scratchDir("taken");
    CHECK_STR(freeDownloadPath(dir, "a.pdf"), file::join(dir, "a.pdf"));
    // Handed out but not yet on disk: still taken.
    CHECK_STR(freeDownloadPath(dir, "a.pdf"), file::join(dir, "a (1).pdf"));
    file::writeAtomic(file::join(dir, "a (2).pdf"), "x");
    CHECK_STR(freeDownloadPath(dir, "a.pdf"), file::join(dir, "a (3).pdf"));
    CHECK_STR(freeDownloadPath(dir, ".bashrc"), file::join(dir, ".bashrc"));
    CHECK_STR(freeDownloadPath(dir, ".bashrc"), file::join(dir, ".bashrc (1)"));
    CHECK_STR(freeDownloadPath(dir, "README"), file::join(dir, "README"));
    CHECK_STR(freeDownloadPath(dir, "README"), file::join(dir, "README (1)"));
    file::removeTree(dir);
}

TEST("download target: Download asks the dialog until main installs saveDownload") {
    CHECK(downloadChooser() != &saveDownload);
    const SaveChooser before = downloadChooser();
    downloadChooser()        = saveDownload;
    CHECK(downloadChooser() == &saveDownload);
    downloadChooser() = before;
}
