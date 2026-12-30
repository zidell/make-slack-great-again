#pragma once

#include "app/screens/messages/rows.h"
#include "app/screens/messages/media_preview.h"

namespace screens {

// Keep adjacent files together without moving pictures ahead of documents.
template<class AddFile, class AddGallery>
void attachmentRows(ui::View *col, const std::vector<model::File> &files,
                    AddFile addFile, AddGallery addGallery) {
    auto preview = [](const model::File &f) {
        return hasFilePreview(f) && !(f.isCanvas() && !f.id.empty());
    };
    FlowRow *cards = nullptr;
    for (size_t i = 0; i < files.size();) {
        const auto &f = files[i++];
        if (preview(f)) {
            cards = nullptr;
            if (i == files.size() || !preview(files[i])) {
                addFile(col, f);
                continue;
            }
            std::vector<const model::File *> group{&f};
            while (i < files.size() && preview(files[i]))
                group.push_back(&files[i++]);
            addGallery(group);
        } else if (f.isAudio() || f.isCanvas() || files.size() == 1) {
            cards = nullptr;
            addFile(col, f);
        } else {
            if (!cards) {
                cards = col->add<FlowRow>(8);
                cards->style().margins(0, 6, 0, 2);
            }
            addFile(cards, f);
        }
    }
}
} // namespace screens
