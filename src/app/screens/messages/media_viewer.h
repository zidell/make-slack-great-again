#pragma once

#include "app/screens/messages/context_fwd.h"
#include "app/screens/messages/video_window.h"

namespace screens {
// Native mini player where available. False leaves the existing action in place.
// Linux and Windows (the fork): videos in the in-app player (video_window.h).
#ifdef __APPLE__
bool showMediaViewer(Context &ctx, const model::File &file);
#else
inline bool showMediaViewer(Context &ctx, const model::File &file) {
    return showVideoWindow(ctx, file);
}
#endif
} // namespace screens
