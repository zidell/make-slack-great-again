// The fork's video playback inside the file viewer (Linux and Windows; macOS
// keeps AVKit's window, media_viewer_cocoa.mm): the same viewer as a picture
// — its bar, backdrop and close — with the video playing where the picture
// would be, as large as the viewer allows, and a control row under it
// (play/pause, seek bar, time). The poster stays under it until the first
// frame. The file is downloaded to a temporary copy first (with the
// workspace's credentials) and removed when the viewer closes.
//
// plat::video plays it: Linux paints frames here, Windows draws into the
// picture's rect itself (a child window over the viewer).
//
// Keys (the stage takes focus): Space play/pause, ←/→ 5 s back/forward;
// Escape goes on to the viewer, which closes.
#pragma once

#include "app/model/types.h"
#include "app/screens/messages/context_fwd.h"
#include "ui/view.h"

#include <memory>
#include <string>

namespace plat::audio {
struct Failure;
}

namespace screens {

class VideoStage final : public ui::View {
public:
    // A stage added to `viewer` for `f`; null when `f` is no video or there
    // is no video player on this system (the viewer shows the picture).
    static VideoStage *addTo(ui::View *viewer, Context &ctx, const model::File &f);

    VideoStage(Context &ctx, const model::File &f);
    ~VideoStage() override;

    // Lays the stage out in the viewer's free area `avail` (viewer
    // coordinates): the picture as large as fits above the controls, aspect
    // kept. Returns the picture's rect, for the poster under it.
    ui::RectF place(ui::RectF avail);

    void layout() override;
    void paint(gfx::Painter &p) override;
    bool onEvent(ui::Event &e) override;

    // As it stands (tests).
    struct Info {
        bool        loaded = false, playing = false, picture = false;
        std::string status, time;
    };
    Info info() const;
    // The stage alive now, if any (tests).
    static VideoStage *live();

    struct Impl;

private:
    std::unique_ptr<Impl> _d;
};

// "1:05", "1:02:03".
std::string videoTime(int64_t ms);
// The user-facing wording of a video failure, translated.
std::string videoErrorText(const plat::audio::Failure &f);

} // namespace screens
