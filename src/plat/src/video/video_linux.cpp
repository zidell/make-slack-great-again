// Linux video (plat/video.h): `ffmpeg` decodes the picture to raw BGRA on a
// pipe, plat::audio::Player plays the sound, and the sound's position is the
// clock the frames follow (the wall clock when the file has no sound).
//
//   load   a worker runs `ffmpeg -i <file>` once and reads its banner
//          (video_probe.h): size, rotation, duration, whether it has sound
//   frames `ffmpeg [-ss t] -i <file> -an -vf fps=30,scale=W:H -f rawvideo
//          -pix_fmt bgra pipe:1`; the worker cuts the stream into frames
//          (frame i shows at t + i/30 s) and keeps a few queued; a full queue
//          stops it reading, so ffmpeg waits on the pipe. A seek restarts it.
//   paint  the app's timer calls takeFrame(): the newest queued frame whose
//          time has come.
#include "plat/video.h"

#include "linux/process.h"
#include "video/video_probe.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <sys/wait.h>
#include <unistd.h>

namespace plat::video {

namespace {

using Clock = std::chrono::steady_clock;
using audio::Error;
using audio::Failure;
using linux_process::Child;
using linux_process::closeFd;

constexpr int    kFps    = 30;
constexpr int    kMaxW   = 960, kMaxH = 960; // decode size cap (the window scales it)
constexpr size_t kQueued = 6;                // frames decoded ahead

int64_t msSince(Clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
}

// As plat audio: $PLAT_AUDIO_HELPERS, when set, is the only place helpers are
// looked for (tests point it at nothing).
std::string findFfmpeg() {
    const char *only = std::getenv("PLAT_AUDIO_HELPERS");
    return linux_process::findExecutable(
        "ffmpeg", only ? std::string_view(only) : linux_process::defaultSearchPath()
    );
}

struct Wake {
    int r = -1, w = -1;
    Wake() {
        int p[2];
        if (::pipe2(p, O_CLOEXEC | O_NONBLOCK) == 0)
            r = p[0], w = p[1];
    }
    ~Wake() { closeFd(r), closeFd(w); }
    void ping() const { (void)!::write(w, "x", 1); }
    void clear() const {
        char b[64];
        while (::read(r, b, sizeof b) > 0) {
        }
    }
};

// Reads what is there; false at end of file (the fd is then closed).
bool drain(int &fd, std::string &into, size_t max) {
    char buf[65536];
    while (into.size() < max) {
        const ssize_t n = ::read(fd, buf, std::min(sizeof buf, max - into.size()));
        if (n > 0) {
            into.append(buf, size_t(n));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return true;
        closeFd(fd);
        return false;
    }
    return true;
}

// The last non-empty line of a helper's stderr.
std::string lastLine(const std::string &s) {
    size_t e = s.size();
    while (e > 0 && (s[e - 1] == '\n' || s[e - 1] == '\r' || s[e - 1] == ' '))
        --e;
    const size_t b = s.rfind('\n', e ? e - 1 : 0);
    return s.substr(b == std::string::npos ? 0 : b + 1, e - (b == std::string::npos ? 0 : b + 1));
}

class LinuxVideo;

// What the player and its worker share.
struct Shared {
    enum class Op : uint8_t { Load, Decode, Stop, Quit };
    struct Cmd {
        Op          op;
        uint64_t    gen = 0;
        int64_t     ms  = 0;
        std::string path;
    };
    std::mutex        m;
    std::vector<Cmd>  cmds;
    std::deque<Frame> frames;  // decoded, in time order
    uint64_t          decodeGen = 0; // frames belong to this Decode
    bool              decodeDone = false; // ffmpeg finished this Decode
    Wake              wake;
    App              *app   = nullptr;
    LinuxVideo       *owner = nullptr; // UI thread only; null once the player is gone
};

struct LoadResult {
    uint64_t    gen = 0;
    bool        ok  = false;
    Probe       probe;
    Failure     failure;
};

void deliverLoad(const std::shared_ptr<Shared> &s, LoadResult r);
void deliverFailure(const std::shared_ptr<Shared> &s, uint64_t gen, Failure f);

class Worker {
public:
    explicit Worker(std::shared_ptr<Shared> s) : _s(std::move(s)) {}
    ~Worker() { linux_process::kill(_ff); }

    static void *entry(void *p) {
        auto *w = static_cast<Worker *>(p);
        w->run();
        delete w;
        return nullptr;
    }

private:
    void run() {
        for (;;) {
            // Clear the wake-up before taking the commands: a command sent
            // in between then leaves its ping for the next poll.
            _s->wake.clear();
            std::vector<Shared::Cmd> cmds;
            {
                std::lock_guard lock(_s->m);
                cmds.swap(_s->cmds);
            }
            for (auto &c : cmds) {
                switch (c.op) {
                case Shared::Op::Load:
                    load(c.gen, c.path);
                    break;
                case Shared::Op::Decode:
                    decode(c.gen, c.ms);
                    break;
                case Shared::Op::Stop:
                    stopDecode();
                    _path.clear();
                    break;
                case Shared::Op::Quit:
                    return;
                }
            }
            waitAndRead();
        }
    }

    // `ffmpeg -i <path>`: no output named, so it prints the banner and exits.
    void load(uint64_t gen, const std::string &path) {
        stopDecode();
        _path.clear();
        LoadResult r;
        r.gen         = gen;
        _exe          = findFfmpeg();
        if (_exe.empty()) {
            r.failure = {Error::NeedsFfmpeg, {}};
            deliverLoad(_s, std::move(r));
            return;
        }
        Child c;
        if (!linux_process::spawn(_exe, {"-nostdin", "-hide_banner", "-i", path}, linux_process::kStderr, &c)) {
            r.failure = {Error::NeedsFfmpeg, {}};
            deliverLoad(_s, std::move(r));
            return;
        }
        std::string err;
        while (c.err >= 0) {
            pollfd f{c.err, POLLIN, 0};
            if (::poll(&f, 1, 10000) <= 0)
                break;
            drain(c.err, err, 1 << 20);
        }
        linux_process::kill(c);
        r.probe = parseProbe(err);
        if (r.probe.w <= 0) {
            r.failure = {Error::Unsupported, lastLine(err)};
            deliverLoad(_s, std::move(r));
            return;
        }
        fitDecodeSize(r.probe.w, r.probe.h, kMaxW, kMaxH, &_w, &_h);
        _path = path;
        r.ok  = true;
        deliverLoad(_s, std::move(r));
    }

    void stopDecode() {
        linux_process::kill(_ff);
        _buf.clear();
        _err.clear();
        _decoding = false;
    }

    void decode(uint64_t gen, int64_t ms) {
        stopDecode();
        {
            std::lock_guard lock(_s->m);
            _s->frames.clear();
            _s->decodeGen  = gen;
            _s->decodeDone = false;
        }
        if (_path.empty())
            return;
        _gen     = gen;
        _startMs = std::max<int64_t>(0, ms);
        _index   = 0;
        std::vector<std::string> args{"-nostdin", "-hide_banner", "-nostats", "-loglevel", "error"};
        if (_startMs > 0) {
            char sec[32];
            std::snprintf(sec, sizeof sec, "%.3f", double(_startMs) / 1000);
            args.insert(args.end(), {"-ss", sec});
        }
        char vf[96];
        std::snprintf(vf, sizeof vf, "fps=%d,scale=%d:%d:flags=bilinear", kFps, _w, _h);
        args.insert(
            args.end(),
            {"-i", _path, "-an", "-sn", "-vf", vf, "-f", "rawvideo", "-pix_fmt", "bgra", "pipe:1"}
        );
        if (!linux_process::spawn(_exe, args, linux_process::kStdout | linux_process::kStderr, &_ff)) {
            deliverFailure(_s, gen, {Error::NeedsFfmpeg, {}});
            return;
        }
        _decoding = true;
    }

    size_t frameBytes() const { return size_t(_w) * size_t(_h) * 4; }

    bool queueFull() {
        std::lock_guard lock(_s->m);
        return _s->frames.size() >= kQueued;
    }

    // Whole frames out of _buf into the queue.
    void cutFrames() {
        const size_t n = frameBytes();
        while (n && _buf.size() >= n) {
            Frame f;
            f.w = _w;
            f.h = _h;
            f.px.resize(size_t(_w) * size_t(_h));
            std::memcpy(f.px.data(), _buf.data(), n);
            for (uint32_t &p : f.px)
                p |= 0xff000000U; // opaque
            f.ms = _startMs + _index * 1000 / kFps;
            ++_index;
            _buf.erase(0, n);
            std::lock_guard lock(_s->m);
            if (_s->decodeGen == _gen)
                _s->frames.push_back(std::move(f));
        }
    }

    void waitAndRead() {
        pollfd fds[3];
        int    n = 0, outI = -1, errI = -1;
        fds[n++] = {_s->wake.r, POLLIN, 0};
        const bool full = _decoding && queueFull();
        if (_decoding && _ff.out >= 0 && !full) {
            outI     = n;
            fds[n++] = {_ff.out, POLLIN, 0};
        }
        if (_decoding && _ff.err >= 0) {
            errI     = n;
            fds[n++] = {_ff.err, POLLIN, 0};
        }
        const bool exiting = _decoding && _ff.pid > 0 && _ff.out < 0 && _ff.err < 0;
        // A full queue: look again soon (the UI takes frames without waking us).
        const int timeout = exiting ? 20 : full ? 15 : -1;
        if (::poll(fds, nfds_t(n), timeout) < 0)
            return;
        if (outI >= 0 && fds[outI].revents) {
            drain(_ff.out, _buf, frameBytes() * 2);
            cutFrames();
        }
        if (errI >= 0 && fds[errI].revents) {
            drain(_ff.err, _err, 1 << 16);
            if (_err.size() > 16384)
                _err.erase(0, _err.size() - 4096);
        }
        if (_decoding && _ff.pid > 0 && _ff.out < 0 && _ff.err < 0) {
            int st = 0;
            if (::waitpid(_ff.pid, &st, WNOHANG) == _ff.pid) {
                _ff.pid = -1;
                _decoding = false;
                {
                    std::lock_guard lock(_s->m);
                    if (_s->decodeGen == _gen)
                        _s->decodeDone = true;
                }
                if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0) && _index == 0)
                    deliverFailure(_s, _gen, {Error::Unsupported, lastLine(_err)});
            }
        }
    }

    std::shared_ptr<Shared> _s;
    std::string             _exe, _path;
    int                     _w = 0, _h = 0;
    Child                   _ff;
    bool                    _decoding = false;
    std::string             _buf, _err;
    uint64_t                _gen     = 0;
    int64_t                 _startMs = 0, _index = 0;
};

class LinuxVideo final : public Player {
public:
    explicit LinuxVideo(App &app) : _app(app) {
        _s->app = &app;
        auto *w = new Worker(_s);
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, 1 << 20);
        _running = ::pthread_create(&_thread, &a, &Worker::entry, w) == 0;
        pthread_attr_destroy(&a);
        if (!_running)
            delete w;
        _s->owner = this;
    }
    ~LinuxVideo() override {
        _s->owner = nullptr;
        _audio.reset();
        if (_running) {
            send({Shared::Op::Quit});
            ::pthread_join(_thread, nullptr);
        }
    }

    void load(const std::string &path) override {
        stopAll();
        _path = path;
        if (!_running) {
            _app.post([s = _s, gen = _gen] {
                if (LinuxVideo *p = s->owner; p && p->_gen == gen && p->onFailed)
                    p->onFailed({Error::Unavailable, {}});
            });
            return;
        }
        send({Shared::Op::Load, _gen, 0, path});
    }

    void play() override {
        if (!_loaded || _playing)
            return;
        if (_ended)
            seek(0);
        _ended   = false;
        _playing = true;
        _wallAt  = Clock::now();
        if (_audio && _audioOk)
            _audio->play();
    }
    void pause() override {
        if (!_playing)
            return;
        _pausedMs = positionMs();
        _playing  = false;
        if (_audio && _audioOk)
            _audio->pause();
    }
    void seek(int64_t ms) override {
        if (!_loaded)
            return;
        ms        = std::clamp<int64_t>(ms, 0, _duration > 0 ? _duration : ms);
        _pausedMs = ms;
        _wallAt   = Clock::now();
        _shown    = false;
        _ended    = false;
        if (_audio && _audioOk)
            _audio->seek(ms);
        send({Shared::Op::Decode, ++_decodeGen, ms});
    }
    void stop() override { stopAll(); }

    bool    playing() const override { return _playing; }
    int64_t positionMs() const override {
        if (!_loaded)
            return 0;
        int64_t p = _pausedMs;
        if (_playing)
            p = _audio && _audioOk ? _audio->positionMs() : _pausedMs + msSince(_wallAt);
        return _duration > 0 ? std::min(p, _duration) : p;
    }
    int64_t durationMs() const override { return _duration; }
    Size    videoSize() const override { return _size; }
    bool    paintsItself() const override { return false; }

    bool takeFrame(Frame *out) override {
        if (!_loaded || !out)
            return false;
        const int64_t pos  = positionMs();
        bool          got  = false;
        bool          done = false;
        {
            std::lock_guard lock(_s->m);
            if (_s->decodeGen != _decodeGen)
                return false;
            // The newest frame that is due; right after a seek, the first one
            // whatever its time (so a paused seek shows its picture).
            while (!_s->frames.empty() && (_s->frames.front().ms <= pos || !_shown)) {
                *out = std::move(_s->frames.front());
                _s->frames.pop_front();
                got    = true;
                _shown = true;
                if (_s->frames.empty() || _s->frames.front().ms > pos)
                    break;
            }
            done = _s->decodeDone && _s->frames.empty();
        }
        // No sound to say so: the picture ran out and its time is up.
        if (_playing && done && !(_audio && _audioOk) && (_duration <= 0 || pos >= _duration - 50))
            ended();
        return got;
    }

    // ── Worker deliveries (UI thread) ───────────────────────────────────────
    void loaded(LoadResult r) {
        if (r.gen != _gen)
            return;
        if (!r.ok) {
            if (onFailed)
                onFailed(r.failure);
            return;
        }
        _loaded   = true;
        _duration = r.probe.durationMs;
        _size     = {r.probe.w, r.probe.h};
        _pausedMs = 0;
        _audioOk  = false;
        if (r.probe.audio && (_audio = audio::Player::create(_app))) {
            _audioOk          = true;
            _audio->onEnded   = [this] { ended(); };
            _audio->onFailed  = [this](const Failure &) {
                // No playable sound: the picture keeps the wall clock.
                const int64_t at = positionMs();
                _audioOk         = false;
                _pausedMs        = at;
                _wallAt          = Clock::now();
            };
            _audio->load(_path);
        }
        send({Shared::Op::Decode, ++_decodeGen, 0});
        if (onLoaded)
            onLoaded();
    }
    void failed(uint64_t decodeGen, const Failure &f) {
        if (decodeGen != _decodeGen)
            return;
        _playing = false;
        if (onFailed)
            onFailed(f);
    }


private:
    void ended() {
        if (_ended)
            return;
        _pausedMs = _duration > 0 ? _duration : positionMs();
        _playing  = false;
        _ended    = true;
        if (onEnded)
            onEnded();
    }

    void stopAll() {
        ++_gen;
        _loaded = _playing = _ended = _shown = false;
        _duration                            = 0;
        _size                                = {};
        _pausedMs                            = 0;
        if (_audio)
            _audio->stop();
        _audio.reset();
        _audioOk = false;
        ++_decodeGen;
        send({Shared::Op::Stop});
        std::lock_guard lock(_s->m);
        _s->frames.clear();
    }

    void send(Shared::Cmd c) {
        if (!_running)
            return;
        {
            std::lock_guard lock(_s->m);
            _s->cmds.push_back(std::move(c));
        }
        _s->wake.ping();
    }

    App                           &_app;
    std::shared_ptr<Shared>        _s = std::make_shared<Shared>();
    pthread_t                      _thread{};
    bool                           _running = false;
    uint64_t                       _gen = 0, _decodeGen = 0;
    std::string                    _path;
    std::unique_ptr<audio::Player> _audio;
    bool                           _audioOk = false;
    bool                           _loaded = false, _playing = false, _ended = false, _shown = false;
    int64_t                        _duration = 0, _pausedMs = 0;
    Clock::time_point              _wallAt;
    Size                           _size;
};

void deliverLoad(const std::shared_ptr<Shared> &s, LoadResult r) {
    s->app->post([s, r = std::move(r)]() mutable {
        if (LinuxVideo *p = s->owner)
            p->loaded(std::move(r));
    });
}

void deliverFailure(const std::shared_ptr<Shared> &s, uint64_t gen, Failure f) {
    s->app->post([s, gen, f = std::move(f)] {
        if (LinuxVideo *p = s->owner)
            p->failed(gen, f);
    });
}

} // namespace

std::unique_ptr<Player> Player::create(App &app) {
    return std::make_unique<LinuxVideo>(app);
}

} // namespace plat::video
