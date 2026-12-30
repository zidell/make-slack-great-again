#include "app/screens/messages/attachment_viewer.h"
#include "app/screens/messages/doc_viewer.h"
#include "app/screens/messages/message_list.h"
#include "app/model/image_size.h"
#include "base/file.h"
#include "base/mime.h"
#include "base/str.h"

#include <algorithm>

namespace screens {

struct AttachmentViewer::Group {
    Context *ctx;
    MessageList *list;
    Ts ts;
    std::vector<model::File> files;
};

namespace {
class PreviewArrow final : public ui::Clickable {
public:
    PreviewArrow(bool previous, const std::string &target)
        : _direction(previous ? -1.f : 1.f), _available(!target.empty()) {
        setFocusable(false);
        setVisible(false);
        setTooltip(target);
        // Keep the end stops hit-testable. An extra click must not reach the backdrop.
        if (!_available)
            setCursor(plat::Cursor::Arrow);
    }
    bool accessibleClickable() const override { return _available; }
    std::string accessibleName() const override { return tooltip(); }
    void paint(gfx::Painter &p) override {
        const float r = width() / 2, d = _direction * r / 7;
        const bool hot = _available && hovered();
        p.fillCircle({r, r}, r - 1, hot ? (pressed() ? 0xff101114U : 0xec36393eU) : 0xb018191cU);
        p.strokeCircle({r, r}, r - 1, 1, hot ? 0xb0ffffffU : 0x50ffffffU);
        const auto ink = _available ? 0xffffffffU : 0x60ffffffU;
        p.drawLine({r - d, r - 2 * d}, {r + d, r}, 2.5f, ink);
        p.drawLine({r + d, r}, {r - d, r + 2 * d}, 2.5f, ink);
    }

private:
    float _direction;
    bool _available;
};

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
    const auto &files = viewer->_group->files;
    if (files.size() > 1) {
        auto arrow = [&](bool prev, size_t to) {
            std::string tip;
            if (to != index)
                tip = std::to_string(to + 1) + " / " + std::to_string(files.size()) + "  " +
                      files[to].name;
            auto *button = viewer->add<PreviewArrow>(prev, tip);
            button->onClick = [viewer, prev] { viewer->step(prev); };
            return button;
        };
        viewer->_prev = arrow(true, index ? index - 1 : index);
        viewer->_next = arrow(false, std::min(index + 1, files.size() - 1));
        w.refreshHover();
    }
}

void AttachmentViewer::layoutNavigation() {
    if (!_prev)
        return;
    const float size = std::min({48.f, width() / 3, height() / 3});
    const float inset = size / 4, y = (height() - size) / 2;
    _prev->setFrame({inset, y, size, size});
    _next->setFrame({width() - inset - size, y, size, size});
}

void AttachmentViewer::step(bool previous) {
    if (!window() || (previous ? _index == 0 : _index + 1 >= _group->files.size()))
        return;
    auto *w = window();
    auto group = _group;
    const size_t index = previous ? _index - 1 : _index + 1;
    close();
    show(*w, std::move(group), index);
}

std::string AttachmentViewer::accessibleName() const {
    return _group ? _group->files[_index].name : std::string();
}

bool AttachmentViewer::onEvent(ui::Event &e) {
    if (_prev && (e.type == ui::EventType::PointerEnter || e.type == ui::EventType::PointerLeave)) {
        _prev->setVisible(hovered());
        _next->setVisible(hovered());
        if (hovered())
            window()->refreshHover();
    }
    if (_prev && e.type == ui::EventType::KeyDown && !e.mods) {
        const bool prev = e.key == plat::Key::Left || e.key == plat::Key::Up;
        const bool next = e.key == plat::Key::Right || e.key == plat::Key::Down;
        if (prev || next) {
            step(prev);
            return true;
        }
    }
    return Popup::onEvent(e);
}
} // namespace screens
