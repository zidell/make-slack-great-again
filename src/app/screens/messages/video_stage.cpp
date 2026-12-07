#include "app/screens/messages/video_stage.h"

#include "app/media/audio_player.h"
#include "app/model/jobs.h"
#include "app/screens/common/downloads.h"
#include "app/screens/common/icon_button.h"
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

namespace screens {

using i18n::arg;
using i18n::tr;
using ui::C;

namespace {

constexpr float kControlsH = 44;

// The seek bar on the viewer's dark backdrop: a track, the played part and
// a knob; a press or drag moves the knob, the release seeks there.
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
                return true;
            _drag = true;
            move(e.pos.x);
            return true;
        case ui::EventType::PointerMove:
            if (_drag)
                move(e.pos.x);
            return _drag;
        case ui::EventType::PointerUp:
            if (!_drag)
                return true;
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
        const float     x0 = kKnob, x1 = std::max(x0, b.w - kKnob);
        const float     x  = x0 + float(_f) * (x1 - x0);
        p.fillRoundRect({x0, cy - 2, x1 - x0, 4}, 2, 0x4dffffffU);
        p.fillRoundRect({x0, cy - 2, x - x0, 4}, 2, 0xffffffffU);
        p.fillCircle({x, cy}, _drag || hovered() ? kKnob : kKnob - 1.5f, 0xffffffffU);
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

// The viewer bar's round button: 20-px onDark icon, a white wash on hover.
class RoundButton final : public IconButton {
public:
    explicit RoundButton(gfx::Icon icon) : IconButton(icon, 20, C::TooltipText) {
        style().size(36, 36).noShrink();
        setFocusable(false);
        setCursor(plat::Cursor::Hand);
    }
    void paint(gfx::Painter &p) override {
        if (hovered())
            p.fillRoundRect(bounds(), 18, 0x26ffffffU);
        paintIcon(p);
    }
};

VideoStage *&liveStage() {
    static VideoStage *s = nullptr;
    return s;
}

} // namespace

struct VideoStage::Impl {
    VideoStage                          &self;
    Context                             &ctx;
    model::File                          file;
    std::unique_ptr<plat::video::Player> player;
    std::shared_ptr<bool>                alive = std::make_shared<bool>(true);

    ui::View    *controls = nullptr;
    RoundButton *play     = nullptr;
    SeekBar     *seek     = nullptr;
    ui::Label   *time     = nullptr;

    ui::RectF                     picture; // stage coordinates
    plat::video::Frame            frame;
    std::string                   status, timeText, temp;
    std::unique_ptr<text::Layout> statusLayout;
    plat::TimerId                 timer{};
    int                           job          = -1;
    bool                          loaded       = false;
    bool                          shownPlaying = false;
    bool                          focused      = false;

    Impl(VideoStage &s, Context &c, const model::File &f) : self(s), ctx(c), file(f) {}

    void setStatus(std::string s) {
        if (s == status)
            return;
        status = std::move(s);
        statusLayout.reset();
        self.update();
    }

    void start() {
        // Videos play the original upload (Slack's url_private_download).
        const std::string source = file.source();
        if (source.empty()) {
            fail(tr("Could not read the file."));
            return;
        }
        if (!RemoteImages::isRemote(source)) {
            load(str::startsWith(source, "file://") ? file::fromFileUrl(source) : source);
            return;
        }
        const std::string path = tempDownloadPath(
            ctx.app.platform(), file.name.empty() ? std::string("video") : file.name
        );
        if (path.empty()) {
            fail(tr("Could not read the file."));
            return;
        }
        temp                      = path;
        const std::string message = arg(tr("Downloading %1"), file.name);
        setStatus(message);
        job = model::jobs().begin(message);
        fetchFile(
            ctx.app.platform(),
            ctx.backend,
            source,
            path,
            [this, alive = alive, path](bool ok, const std::string &err) {
                if (!*alive) { // closed meanwhile: the stage ended its job
                    removeTempDownload(path);
                    return;
                }
                model::jobs().end(job);
                job = -1;
                if (!ok) {
                    fail(err.empty() ? std::string(tr("Could not read the file.")) : err);
                    return;
                }
                load(path);
            }
        );
    }

    void load(const std::string &path) {
        setStatus(tr("Loading\xE2\x80\xA6"));
        player->load(path);
    }

    void fail(std::string message) {
        loaded = false;
        setStatus(std::move(message));
        placeNative();
        refresh();
    }

    void toggle() {
        if (!loaded)
            return;
        if (player->playing())
            player->pause();
        else
            player->play();
        refresh();
    }

    void skip(int64_t ms) {
        if (!loaded)
            return;
        int64_t to = player->positionMs() + ms;
        if (const int64_t d = player->durationMs(); d > 0)
            to = std::min(to, d);
        player->seek(std::max<int64_t>(0, to));
        refresh();
    }

    // For a backend that draws the picture itself: its rect in physical
    // window pixels, empty until it plays (the poster and the status show).
    void placeNative() {
        ui::Window *w = self.window();
        if (!w || !player->paintsItself())
            return;
        plat::Rect phys;
        if (loaded) {
            const ui::PointF o = self.mapToWindow({picture.x, picture.y});
            const float      s = w->scale();
            phys               = {
                int(std::lround(o.x * s)), int(std::lround(o.y * s)),
                int(std::lround(picture.w * s)), int(std::lround(picture.h * s))
            };
        }
        player->setVideoRect(w->native(), phys);
    }

    void tick() {
        plat::video::Frame f;
        if (!player->paintsItself() && player->takeFrame(&f)) {
            frame = std::move(f);
            self.update();
        }
        refresh();
    }

    void refresh() {
        const bool playing = player->playing();
        if (playing != shownPlaying) {
            shownPlaying = playing;
            play->setIcon(playing ? gfx::Icon::Pause : gfx::Icon::Play);
            play->setTooltip(playing ? tr("Pause") : tr("Play"));
        }
        const int64_t pos = loaded ? player->positionMs() : 0;
        const int64_t dur = loaded ? player->durationMs() : 0;
        if (!seek->dragging())
            seek->setFraction(dur > 0 ? double(pos) / double(dur) : 0);
        std::string t = videoTime(pos);
        if (dur > 0)
            t += " / " + videoTime(dur);
        if (t != timeText) {
            timeText = t;
            time->setText(t);
        }
    }
};

VideoStage *VideoStage::addTo(ui::View *viewer, Context &ctx, const model::File &f) {
    if (!viewer || !str::startsWith(f.mime, "video/"))
        return nullptr;
    auto *s = viewer->add<VideoStage>(ctx, f);
    if (!s->_d->player) {
        viewer->remove(s);
        return nullptr;
    }
    return s;
}

VideoStage::VideoStage(Context &ctx, const model::File &f)
    : _d(std::make_unique<Impl>(*this, ctx, f)) {
    Impl &d  = *_d;
    d.player = plat::video::Player::create(ctx.app.platform());
    if (!d.player)
        return;
    style().dir = ui::Dir::None;
    setFocusable(true);
    d.controls = add<ui::View>();
    d.controls->style().row().spacing(12).items(ui::Align::Center);
    d.play          = d.controls->add<RoundButton>(gfx::Icon::Play);
    d.play->onClick = [this] { _d->toggle(); };
    d.play->setTooltip(tr("Play"));
    d.seek         = d.controls->add<SeekBar>();
    d.seek->onSeek = [this](double f) {
        if (const int64_t dur = _d->player->durationMs(); dur > 0)
            _d->player->seek(int64_t(f * double(dur)));
        _d->refresh();
    };
    d.time = d.controls->add<ui::Label>("0:00", ui::Font::Body, C::TooltipText);
    d.time->style().noShrink();

    d.player->onLoaded = [this] {
        Impl &d  = *_d;
        d.loaded = true;
        d.setStatus({});
        if (parent()) // the picture's real aspect may differ from the poster's
            parent()->invalidateLayout();
        d.placeNative();
        d.player->play();
        d.refresh();
    };
    d.player->onEnded  = [this] { _d->refresh(); };
    d.player->onFailed = [this](const plat::audio::Failure &f) { _d->fail(videoErrorText(f)); };

    if (ctx.audio) // one thing playing at a time
        ctx.audio->stop();
    liveStage() = this;
    d.timer = ctx.app.platform().addTimer(15, true, [this] { _d->tick(); });
    d.start();
}

VideoStage::~VideoStage() {
    if (liveStage() == this)
        liveStage() = nullptr;
    if (!_d->player)
        return;
    *_d->alive = false;
    _d->ctx.app.platform().cancelTimer(_d->timer);
    _d->player.reset(); // its child window goes before the viewer's window
    if (_d->job >= 0)
        model::jobs().end(_d->job);
    if (!_d->temp.empty())
        removeTempDownload(_d->temp);
}

ui::RectF VideoStage::place(ui::RectF avail) {
    Impl      &d = *_d;
    plat::Size v = d.player ? d.player->videoSize() : plat::Size{};
    if (v.w <= 0 || v.h <= 0)
        v = {d.file.width, d.file.height};
    if (v.w <= 0 || v.h <= 0)
        v = {16, 9};
    // As large as fits (a video may grow past its own size, unlike a picture).
    const float roomH = std::max(0.f, avail.h - kControlsH);
    const float s     = std::min(avail.w / float(v.w), roomH / float(v.h));
    const float w     = std::max(1.f, std::floor(float(v.w) * s));
    const float h     = std::max(1.f, std::floor(float(v.h) * s));
    const float x     = avail.x + std::floor((avail.w - w) / 2);
    const float y     = avail.y + std::floor((avail.h - h - kControlsH) / 2);
    setFrame({x, y, w, h + kControlsH});
    d.picture = {0, 0, w, h};
    return {x, y, w, h};
}

void VideoStage::layout() {
    Impl &d = *_d;
    if (!d.controls)
        return;
    d.controls->setFrame({0, d.picture.h + 4, width(), kControlsH - 4});
    if (!d.focused && window()) { // keys go to the stage, Escape on to the viewer
        d.focused = true;
        window()->setFocus(this);
    }
    d.placeNative();
}

void VideoStage::paint(gfx::Painter &p) {
    Impl           &d = *_d;
    const ui::RectF r = d.picture;
    if (d.frame.w > 0 && d.frame.h > 0) {
        p.fillRect(r, 0xff000000U);
        const float s = std::min(r.w / float(d.frame.w), r.h / float(d.frame.h));
        const float w = std::floor(d.frame.w * s), h = std::floor(d.frame.h * s);
        const gfx::BitmapView v{d.frame.px.data(), d.frame.w, d.frame.h, d.frame.w};
        p.drawBitmap(
            v, {std::floor(r.x + (r.w - w) / 2), std::floor(r.y + (r.h - h) / 2), w, h},
            gfx::Sampling::Bilinear
        );
    } else if (d.loaded && d.player && d.player->paintsItself()) {
        p.fillRect(r, 0xff000000U); // under the backend's own picture
    }
    if (!d.status.empty()) { // over the poster: a dim scrim and the line
        p.fillRect(r, 0x99000000U);
        if (!d.statusLayout) {
            text::Style st  = ui::font(ui::Font::Body);
            st.color        = 0xffffffffU;
            d.statusLayout  = text::layoutPlain(d.status, st, windowScale(), std::max(40.f, r.w - 48));
        }
        d.statusLayout->paint(
            p, snapPx({std::floor(r.x + (r.w - d.statusLayout->width()) / 2),
                       std::floor(r.y + (r.h - d.statusLayout->height()) / 2)})
        );
    }
}

bool VideoStage::onEvent(ui::Event &e) {
    Impl &d = *_d;
    switch (e.type) {
    case ui::EventType::PointerDown: // the whole stage, never the backdrop's close
        return true;
    case ui::EventType::PointerUp:
        if (e.button == plat::Button::Left && d.picture.contains(e.pos))
            d.toggle();
        return true;
    case ui::EventType::KeyDown:
        if (e.mods != 0)
            return false;
        if (e.key == plat::Key::Space) {
            d.toggle();
            return true;
        }
        if (e.key == plat::Key::Left || e.key == plat::Key::Right) {
            d.skip(e.key == plat::Key::Left ? -5000 : 5000);
            return true;
        }
        return false;
    default:
        return false;
    }
}

VideoStage *VideoStage::live() {
    return liveStage();
}

VideoStage::Info VideoStage::info() const {
    Info i;
    if (!_d->player)
        return i;
    i.loaded  = _d->loaded;
    i.playing = _d->player->playing();
    i.picture = _d->frame.w > 0;
    i.status  = _d->status;
    i.time    = _d->timeText;
    return i;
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
