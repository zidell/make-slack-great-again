#pragma once

#include "app/screens/messages/context_fwd.h"
#include "ui/widgets.h"

namespace screens {
class MessageList;

// A snapshot keeps the order stable if Slack replaces a pending message.
class AttachmentViewer : public ui::Popup {
public:
    static void open(Context &ctx, ui::Window &w, MessageList *list, Ts ts,
                     const std::vector<model::File> &files, const std::string &path);
    static void openDraft(Context &ctx, ui::Window &w, const std::vector<std::string> &paths,
                          const std::string &path);
    static bool canPreviewDraft(const std::string &path);
    bool onEvent(ui::Event &e) override;
    std::string accessibleName() const override;

protected:
    void layoutNavigation();

private:
    struct Group;
    static void show(ui::Window &w, std::shared_ptr<Group> group, size_t index);
    void step(bool previous);
    ui::Clickable *_prev = nullptr, *_next = nullptr;
    std::shared_ptr<Group> _group;
    size_t _index = 0;
};
} // namespace screens
