#include "app/screens/messages/attachment_viewer.h"
#include "app/screens/messages/doc_viewer.h"
#include "app/screens/messages/message_list.h"
#include "app/model/image_size.h"
#include "base/file.h"
#include "base/mime.h"
#include "base/str.h"

namespace screens {

struct AttachmentViewer::Group {
    Context *ctx;
    MessageList *list;
    Ts ts;
    std::vector<model::File> files;
};

namespace {
model::File draftFile(const std::string &path) {
    model::File f;
    f.path = path;
    f.name = file::baseName(path);
    f.mime = mime::fromName(path);
    return f;
}
bool draftImage(const model::File &f) {
    return str::startsWith(f.mime, "image/") && f.mime != "image/svg+xml";
}
} // namespace

bool AttachmentViewer::canPreviewDraft(const std::string &path) {
    const auto f = draftFile(path);
    return draftImage(f) || isDocFile(f);
}

void AttachmentViewer::openDraft(Context &ctx, ui::Window &w,
                                 const std::vector<std::string> &paths, const std::string &path) {
    std::vector<model::File> files;
    for (const auto &p : paths)
        files.push_back(draftFile(p));
    open(ctx, w, nullptr, 0, files, path);
}

void AttachmentViewer::open(Context &ctx, ui::Window &w, MessageList *list, Ts ts,
                            const std::vector<model::File> &files, const std::string &path) {
    auto group = std::make_shared<Group>(Group{&ctx, list, ts, {}});
    size_t index = files.size();
    for (const auto &f : files) {
        if (!f.hasPreview() && !(list == nullptr && draftImage(f)) && !isDocFile(f))
            continue;
        if (f.path == path)
            index = group->files.size();
        group->files.push_back(f);
    }
    if (index < group->files.size())
        show(w, std::move(group), index);
}

void AttachmentViewer::show(ui::Window &w, std::shared_ptr<Group> group, size_t index) {
    auto &f = group->files[index];
    if (!group->list && draftImage(f) && !f.width)
        model::imageSize(f.path, &f.width, &f.height);
    auto *viewer = isDocFile(f) ? showDocViewer(*group->ctx, w, f)
                                : showFileViewer(*group->ctx, w, group->list, group->ts, f);
    viewer->_group = std::move(group);
    viewer->_index = index;
}

std::string AttachmentViewer::accessibleName() const {
    return _group ? _group->files[_index].name : std::string();
}

bool AttachmentViewer::onEvent(ui::Event &e) {
    if (_group && _group->files.size() > 1 && e.type == ui::EventType::KeyDown && !e.mods) {
        const bool prev = e.key == plat::Key::Left || e.key == plat::Key::Up;
        const bool next = e.key == plat::Key::Right || e.key == plat::Key::Down;
        if (prev || next) {
            if ((prev && _index > 0) || (next && _index + 1 < _group->files.size())) {
                auto *w = window();
                auto group = _group;
                const size_t index = prev ? _index - 1 : _index + 1;
                close();
                show(*w, std::move(group), index);
            }
            return true;
        }
    }
    return Popup::onEvent(e);
}
} // namespace screens
