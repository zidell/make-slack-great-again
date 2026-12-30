#include "screens/common/attachment_drop.h"
#include "support/test.h"

TEST("attachment drop sorts decoded names within one batch, preserving ties") {
    plat::Event e;
    e.uris = {"file:///a/img10.png", "file:///z/Img%32.png", "https://example.org/a",
              "file:///b/img02.png", "file:///c/img1.png"};
    const std::vector<std::string> expected = {
        "/c/img1.png", "/z/Img2.png", "/b/img02.png", "/a/img10.png"
    };
    CHECK(screens::droppedAttachments(&e) == expected);
    CHECK(screens::droppedFiles(&e).front() == "/a/img10.png");
    e.uris.resize(1);
    CHECK(screens::droppedAttachments(&e) == screens::droppedFiles(&e));
    CHECK(screens::droppedAttachments(nullptr).empty());
}
