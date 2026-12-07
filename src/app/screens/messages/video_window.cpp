#include "app/screens/messages/video_window.h"

#include "app/identity.h"
#include "app/media/audio_player.h"
#include "app/model/jobs.h"
#include "app/screens/common/downloads.h"
#include "app/screens/common/remote_images.h"
#include "base/file.h"
#include "base/i18n.h"
#include "base/str.h"
#include "gfx/icons_generated.h"
#include "plat/video.h"
#include "text/text.h"
#include "ui/controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

namespace screens {

using i18n::arg;
using i18n::tr;
using ui::C;

namespace {

constexpr float kBarH = 48;

// The picture (black, letterboxed) and the status line over it while there
// is none. A click plays or pauses.
class VideoArea final : public ui::View {
public:
    VideoArea() { style().flex(1); }

    std::function<void()>                onClick;
    std::function<void(ui::RectF)>       onPlaced; // its window rect, after layout

    void setFrame(plat::video::Frame f) {
        _frame = std::move(f);
        update();
    }
    void setStatus(std::string s) {
        if (s == _status)
            return;
        _status = std::move(s);
        _l.reset();
        update();
    }
    const std::string &status() const { return _status; }
    bool               hasFrame() const { return _frame.w > 0; }

    void layout() override {
        View::layout();
        if (onPlaced)
            onPlaced(windowRect());
    }
    bool onEvent(ui::Event &e) override {
        if (e.type == ui::EventType::PointerDown && e.button == plat::Button::Left)
            return true;
        if (e.type == ui::EventType::PointerUp && e.button == plat::Button::Left) {
            if (bounds().contains(e.pos) && onClick)
                onClick();
            return true;
        }
        return false;
    }
    void paint(gfx::Painter &p) override {
        const ui::RectF b = bounds();
        p.fillRect(b, 0xff000000U);
        if (_frame.w > 0 && _frame.h > 0) {
            const float s = std::min(b.w / float(_frame.w), b.h / float(_frame.h));
            const float w = std::floor(_frame.w * s), h = std::floor(_frame.h * s);
            const gfx::BitmapView v{_frame.px.data(), _frame.w, _frame.h, _frame.w};
            p.drawBitmap(
                v, {std::floor(b.x + (b.w - w) / 2), std::floor(b.y + (b.h - h) / 2), w, h},
                gfx::Sampling::Bilinear
            );
        }
        if (!_status.empty()) {
            if (!_l) {
                text::Style st = ui::font(ui::Font::Body);
                st.color       = 0xffffffffU;
                _l             = text::layoutPlain(_status, st, windowScale(), b.w - 48);
            }
            _l->paint(
                p, snapPx({std::floor((b.w - _l->width()) / 2), std::floor((b.h - _l->height()) / 2)})
            );
        }
    }

private:
    plat::video::Frame            _frame;
    std::string                   _status;
    std::unique_ptr<text::Layout> _l;
};

// The seek bar: a track, the played part and a knob; a press or drag moves
// the knob, the release seeks there.
class SeekBar final : public ui::View {
public:
    SeekBar() {
        style().flex(1).height(24);
        setCursor(plat::Cursor::Hand);
    }

    std::function<void(double fraction)> onSeek;

    void setFraction(double f) {
        f = std::clamp(f, 0.0, 1.0);
        if (_drag || std::abs(f - _f) < 0.0005)
            return;
        _f = f;
        update();
    }
    bool dragging() const { return _drag; }

    bool onEvent(ui::Event &e) override {
        switch (e.type) {
        case ui::EventType::PointerDown:
            if (e.button != plat::Button::Left)
                return false;
            _drag = true;
            move(e.pos.x);
            return true;
        case ui::EventType::PointerMove:
            if (_drag)
                move(e.pos.x);
            return _drag;
        case ui::EventType::PointerUp:
            if (!_drag)
                return false;
            _drag = false;
            move(e.pos.x);
            if (onSeek)
                onSeek(_f);
            return true;
        case ui::EventType::PointerCancel:
            _drag = false;
            return true;
        default:
            return false;
        }
    }
    void paint(gfx::Painter &p) override {
        const ui::RectF b  = bounds();
        const float     cy = std::floor(b.h / 2);
        const float     x0 = kKnob, x1 = b.w - kKnob;
        const float     x  = x0 + float(_f) * std::max(0.f, x1 - x0);
        p.fillRoundRect({x0, cy - 2, std::max(0.f, x1 - x0), 4}, 2, ui::color(C::FormDivider));
        p.fillRoundRect({x0, cy - 2, std::max(0.f, x - x0), 4}, 2, ui::color(C::Accent));
        p.fillCircle({x, cy}, _drag || hovered() ? kKnob : kKnob - 1.5f, ui::color(C::Accent));
    }

private:
    static constexpr float kKnob = 6;
    void                   move(float px) {
        const float w = std::max(1.f, width() - 2 * kKnob);
        _f            = std::clamp(double((px - kKnob) / w), 0.0, 1.0);
        update();
    }
    double _f    = 0;
    bool   _drag = false;
};

// The bar under the picture, in the theme's window colours.
class Bar final : public ui::View {
public:
    Bar() { style().row().height(kBarH).padding(10, 0).spacing(10).items(ui::Align::Center); }
    void paint(gfx::Painter &p) override { p.fillRect(bounds(), ui::color(C::WindowBg)); }
};

class VideoWindow {
public:
    VideoWindow(Context &ctx, model::File f, std::unique_ptr<plat::video::Player> player)
        : _ctx(ctx), _file(std::move(f)), _player(std::move(player)) {
        plat::WindowDesc d;
        d.title   = _file.name.empty() ? std::string(tr("Video")) : _file.name;
        d.appId   = identity::appId();
        d.wmClass = "MSGA";
        // The poster's aspect (Slack's thumb size), at most 960×540.
        float w = 720, h = 405;
        if (_file.width > 0 && _file.height > 0) {
            const float s = std::min({1.f, 960.f / _file.width, 540.f / _file.height});
            w             = std::max(360.f, std::floor(_file.width * s));
            h             = std::max(200.f, std::floor(_file.height * s));
        }
        d.size    = {int(w), int(h + kBarH)};
        d.minSize = {320, 240};
        if (ctx.window) // centred over the main window where the OS tells where it is
            if (const auto at = ctx.window->native().position()) {
                const ui::SizeF ms = ctx.window->size();
                d.position         = plat::Point{
                    at->x + (ms.w - d.size.w) / 2.0, at->y + (ms.h - d.size.h) / 2.0
                };
            }
        _win = std::make_unique<ui::Window>(d);

        auto *col = _win->root().add<ui::View>();
        col->style().column();
        _area          = col->add<VideoArea>();
        _area->onClick = [this] { toggle(); };
        _area->onPlaced = [this](ui::RectF r) { place(r); };
        auto *bar      = col->add<Bar>();
        _playBtn       = bar->add<ui::IconButton>(gfx::Icon::Play, tr("Play"));
        _playBtn->onClick = [this] { toggle(); };
        _seek             = bar->add<SeekBar>();
        _seek->onSeek     = [this](double f) {
            if (const int64_t d = _player->durationMs(); d > 0)
                _player->seek(int64_t(f * double(d)));
            refresh();
        };
        _time = bar->add<ui::Label>("0:00", ui::Font::Body, C::TextMuted);

        _win->addShortcut(plat::Key::Space, 0, [this] { toggle(); });
        _win->addShortcut(plat::Key::Left, 0, [this] { skip(-5000); });
        _win->addShortcut(plat::Key::Right, 0, [this] { skip(5000); });
        _win->addShortcut(plat::Key::Escape, 0, [] { closeVideoWindow(); });
        _win->addShortcut(plat::Key::W, ui::Window::kPrimary, [] { closeVideoWindow(); });
        _win->onCloseRequested = [] { closeVideoWindow(); };

        _player->onLoaded = [this] {
            _loaded = true;
            _area->setStatus({});
            placeAgain();
            _player->play();
            refresh();
        };
        _player->onEnded = [this] { refresh(); };
        _player->onFailed = [this](const plat::audio::Failure &f) { fail(videoErrorText(f)); };

        _timer = _ctx.app.platform().addTimer(15, true, [this] { tick(); });
        start();
    }

    ~VideoWindow() {
        *_alive = false;
        _ctx.app.platform().cancelTimer(_timer);
        _player.reset(); // before its window
        if (_job >= 0)
            model::jobs().end(_job);
        if (!_temp.empty())
            removeTempDownload(_temp);
        _win.reset();
    }

    VideoWindowInfo info() const {
        VideoWindowInfo i;
        i.open    = true;
        i.loaded  = _loaded;
        i.playing = _player->playing();
        i.picture = _area->hasFrame();
        i.status  = _area->status();
        i.time    = _timeText;
        return i;
    }

private:
    void start() {
        // Videos play the original upload (Slack's url_private_download).
        const std::string source = _file.source();
        if (source.empty()) {
            fail(tr("Could not read the file."));
            return;
        }
        if (!RemoteImages::isRemote(source)) {
            load(str::startsWith(source, "file://") ? file::fromFileUrl(source) : source);
            return;
        }
        const std::string path = tempDownloadPath(
            _ctx.app.platform(), _file.name.empty() ? std::string("video") : _file.name
        );
        if (path.empty()) {
            fail(tr("Could not read the file."));
            return;
        }
        _temp                     = path;
        const std::string message = arg(tr("Downloading %1"), _file.name);
        _area->setStatus(message);
        _job = model::jobs().begin(message);
        fetchFile(
            _ctx.app.platform(),
            _ctx.backend,
            source,
            path,
            [this, alive = _alive, path](bool ok, const std::string &err) {
                if (!*alive) { // closed meanwhile: the window took its job along
                    removeTempDownload(path);
                    return;
                }
                model::jobs().end(_job);
                _job = -1;
                if (!ok) {
                    fail(err.empty() ? std::string(tr("Could not read the file.")) : err);
                    return;
                }
                load(path);
            }
        );
    }

    void load(const std::string &path) {
        _area->setStatus(tr("Loading\xE2\x80\xA6"));
        _player->load(path);
    }

    void fail(std::string message) {
        _loaded = false;
        _area->setStatus(std::move(message));
        placeAgain(); // hides a picture the backend draws itself
        refresh();
    }

    void toggle() {
        if (!_loaded)
            return;
        if (_player->playing())
            _player->pause();
        else
            _player->play();
        refresh();
    }

    void skip(int64_t ms) {
        if (!_loaded)
            return;
        int64_t to = _player->positionMs() + ms;
        if (const int64_t d = _player->durationMs(); d > 0)
            to = std::min(to, d);
        _player->seek(std::max<int64_t>(0, to));
        refresh();
    }

    // The picture's rect, for a backend that draws it itself: physical
    // pixels, empty while the status line shows.
    void place(ui::RectF r) {
        _placed = r;
        if (!_player->paintsItself())
            return;
        const float s    = _win->scale();
        plat::Rect  phys = {
            int(std::lround(r.x * s)), int(std::lround(r.y * s)), int(std::lround(r.w * s)),
            int(std::lround(r.h * s))
        };
        if (!_loaded)
            phys.w = phys.h = 0;
        _player->setVideoRect(_win->native(), phys);
    }
    void placeAgain() { place(_placed); }

    void tick() {
        plat::video::Frame f;
        if (!_player->paintsItself() && _player->takeFrame(&f))
            _area->setFrame(std::move(f));
        refresh();
    }

    void refresh() {
        const bool playing = _player->playing();
        if (playing != _shownPlaying) {
            _shownPlaying = playing;
            _playBtn->setIcon(playing ? gfx::Icon::Pause : gfx::Icon::Play);
            _playBtn->setTooltip(playing ? tr("Pause") : tr("Play"));
        }
        const int64_t pos = _loaded ? _player->positionMs() : 0;
        const int64_t dur = _loaded ? _player->durationMs() : 0;
        if (!_seek->dragging())
            _seek->setFraction(dur > 0 ? double(pos) / double(dur) : 0);
        std::string t = videoTime(pos);
        if (dur > 0)
            t += " / " + videoTime(dur);
        if (t != _timeText) {
            _timeText = t;
            _time->setText(t);
        }
    }

    Context                             &_ctx;
    model::File                          _file;
    std::unique_ptr<plat::video::Player> _player;
    std::unique_ptr<ui::Window>          _win;
    VideoArea                           *_area    = nullptr;
    ui::IconButton                      *_playBtn = nullptr;
    SeekBar                             *_seek    = nullptr;
    ui::Label                           *_time    = nullptr;
    plat::TimerId                        _timer{};
    std::shared_ptr<bool>                _alive = std::make_shared<bool>(true);
    std::string                          _temp, _timeText;
    int                                  _job          = -1;
    bool                                 _loaded       = false;
    bool                                 _shownPlaying = false;
    ui::RectF                            _placed;
};

std::unique_ptr<VideoWindow> &current() {
    static std::unique_ptr<VideoWindow> w;
    return w;
}

} // namespace

bool showVideoWindow(Context &ctx, const model::File &f) {
    if (!str::startsWith(f.mime, "video/"))
        return false;
    auto player = plat::video::Player::create(ctx.app.platform());
    if (!player)
        return false;
    current().reset();
    if (ctx.audio) // one thing playing at a time
        ctx.audio->stop();
    current() = std::make_unique<VideoWindow>(ctx, f, std::move(player));
    return true;
}

void closeVideoWindow(bool now) {
    // Never from inside the window's own event: let it finish first.
    if (!current())
        return;
    ui::App *app = ui::app();
    if (now || !app) {
        current().reset();
        return;
    }
    app->platform().post([] { current().reset(); });
}

VideoWindowInfo videoWindowInfo() {
    return current() ? current()->info() : VideoWindowInfo{};
}

std::string videoTime(int64_t ms) {
    const int64_t s = std::max<int64_t>(0, ms) / 1000;
    char          buf[32];
    if (s >= 3600)
        std::snprintf(
            buf, sizeof buf, "%lld:%02lld:%02lld", (long long)(s / 3600), (long long)(s / 60 % 60),
            (long long)(s % 60)
        );
    else
        std::snprintf(buf, sizeof buf, "%lld:%02lld", (long long)(s / 60), (long long)(s % 60));
    return buf;
}

std::string videoErrorText(const plat::audio::Failure &f) {
    using E = plat::audio::Error;
    std::string summary;
    switch (f.code) {
    case E::NeedsFfmpeg:
        summary = tr("Video playback needs ffmpeg installed");
        break;
    case E::Unavailable:
        summary = tr("Video playback is unavailable");
        break;
    case E::Unsupported:
        summary = tr("This video can't be played here");
        break;
    default:
        summary = tr("Video playback failed");
        break;
    }
    if (!f.detail.empty())
        summary += "\n" + f.detail;
    return summary;
}

} // namespace screens
