// The fork's play button on a video's thumbnail: a dark translucent circle
// with a white play glyph, centred over the picture, so a video reads as one
// (Slack's own preview is a still frame). It takes no events: the click
// still goes to the thumbnail.
#pragma once

#include "app/model/types.h"
#include "ui/view.h"

namespace screens {

bool isVideoFile(const model::File &f);
// Adds the badge as a child filling `thumb` when `f` is a video.
void addPlayBadge(ui::View *thumb, const model::File &f);
// Whether `v` is such a badge (tests).
bool isPlayBadge(const ui::View *v);

} // namespace screens
