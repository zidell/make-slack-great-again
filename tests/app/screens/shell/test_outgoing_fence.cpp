#include "fake_shell.h"
#include "screens/shell/outgoing_fence.h"
#include "app/mrkdwn/markdown.h"

TEST("outgoing fence: thread send keeps the remainder literal") {
    Harness h;
    const auto c = h.sh->current();
    const Ts root = h.backend.findTs(c, "Proposal B");
    REQUIRE(root != 0);
    h.sh->openThread(c, root);
    auto *reply = h.sh->threadComposer();
    reply->edit().insertText("로그\n```\n  **raw**\n- item");
    REQUIRE(reply->send());
    CHECK_STR(h.store.replies(c, root)->back().text, "로그\n```\n  **raw**\n- item\n```");
}

TEST("outgoing fence: explicit closes, lone words and rich text") {
    using shell::closeOutgoingFence;
    CHECK_STR(closeOutgoingFence("a `b`"), "a `b`");
    CHECK_STR(closeOutgoingFence("```a```\nend"), "```a```\nend");
    CHECK_STR(closeOutgoingFence("앞 ```hello"), "앞 \n```hello```");
    CHECK_STR(mrkdwn::compose(closeOutgoingFence("```hello\n")).mrkdwn, "```\nhello\n```");
    const auto c = mrkdwn::compose(closeOutgoingFence("- one\n```py\nprint(1)\n"));
    CHECK_STR(c.mrkdwn, "• one\n```\nprint(1)\n```");
    CHECK(c.blocks.find("rich_text_preformatted") != std::string::npos);
    CHECK(c.blocks.find("print(1)") != std::string::npos);
}
