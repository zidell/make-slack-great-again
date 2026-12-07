// plat video (the fork's): playing a local video file — picture and sound —
// with pause, seek and position, for the app's mini player window. Like
// plat audio, no new shared libraries; each OS uses what it ships:
//
//   Linux    `ffmpeg` on PATH decodes the picture, scaled down and at 30 fps,
//            as raw BGRA frames on a pipe (the static release binary can't
//            load a media framework's shared library); the sound plays
//            through plat::audio::Player (ffmpeg → pw-cat / paplay / aplay)
//            and is the clock the frames follow. The app paints the frames.
//   Windows  MFPlay (Media Foundation) renders the picture itself into a
//            child window over the rect the app gives (setVideoRect) and
//            plays the sound in sync.
//   macOS    none here: the app uses AVKit's own player window.
//
// Threading: every call on the App's thread, every callback runs there.
// Objects must be destroyed before their App.
#pragma once

#include "plat/audio.h"
#include "plat/plat.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace plat::video {

// One decoded picture: w×h pixels, 0xAARRGGBB (opaque, so premultiplied as
// is), row after row.
struct Frame {
    int                   w = 0, h = 0;
    std::vector<uint32_t> px;
    int64_t               ms = 0; // where in the video it shows
};

class Player {
public:
    // Null where there is no video player here (macOS, other systems).
    static std::unique_ptr<Player> create(App &app);
    virtual ~Player() = default;

    // Starts loading `path`, replacing any current media: onLoaded once
    // play() may be called (size and duration known where the backend can
    // tell), or onFailed.
    virtual void    load(const std::string &path) = 0;
    virtual void    play()                        = 0; // start, or resume after pause()
    virtual void    pause()                       = 0;
    virtual void    seek(int64_t ms)              = 0;
    virtual void    stop()                        = 0; // release the media
    virtual bool    playing() const               = 0;
    virtual int64_t positionMs() const            = 0;
    virtual int64_t durationMs() const            = 0; // 0 = unknown
    virtual Size    videoSize() const             = 0; // the picture's own size; 0×0 = unknown

    // Whether the app paints the picture from takeFrame() (Linux), or the
    // backend draws it itself into setVideoRect()'s rect (Windows).
    virtual bool paintsItself() const = 0;
    // The frame due at the current position when it changed since the last
    // call (moved into *out); false when the picture stays as it is.
    virtual bool takeFrame(Frame *out) { return out && false; }
    // Where the picture goes: physical pixels in `w`'s client area; an empty
    // rect hides it. Only for backends that paint themselves.
    virtual void setVideoRect(Window &w, Rect physical) {
        (void)w;
        (void)physical;
    }

    std::function<void()>                       onLoaded;
    std::function<void()>                       onEnded; // played to the end
    std::function<void(const audio::Failure &)> onFailed;
};

} // namespace plat::video
