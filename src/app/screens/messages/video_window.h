// The fork's video mini player for Linux and Windows (macOS has AVKit's,
// media_viewer_cocoa.mm): its own window with the picture, a play/pause
// button, a seek bar and the time. The file is downloaded to a temporary copy
// first (with the workspace's credentials), removed when the window closes.
// plat::video plays it: Linux paints frames here, Windows draws into the
// picture's rect itself.
//
// Keys: Space play/pause, ←/→ 5 s back/forward, Esc or Ctrl+W close.
// One player at a time: opening another video closes the first.
#pragma once

#include "app/model/types.h"
#include "app/screens/messages/context_fwd.h"

#include <string>

namespace plat::audio {
struct Failure;
}

namespace screens {

// Opens the player for a video file; false when `f` is no video or there is
// no video player on this system (the caller keeps its own action).
bool showVideoWindow(Context &ctx, const model::File &f);

// Closes the player if one is open: on the next turn (it may be the window's
// own event asking), or `now` (app exit, before the App and Context go).
void closeVideoWindow(bool now = false);

// The open player as it stands (tests).
struct VideoWindowInfo {
    bool        open = false, loaded = false, playing = false, picture = false;
    std::string status, time;
};
VideoWindowInfo videoWindowInfo();

// "1:05", "1:02:03".
std::string videoTime(int64_t ms);
// The user-facing wording of a video failure, translated.
std::string videoErrorText(const plat::audio::Failure &f);

} // namespace screens
