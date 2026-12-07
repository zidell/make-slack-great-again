// Windows video (plat/video.h): MFPlay, as plat audio uses for sound, given a
// video window. The picture goes into a child window of the app's window
// that setVideoRect() places (the app's own drawing is clipped around it);
// MFPlay keeps picture and sound in sync and letterboxes. The player is made
// once both the file and that child window exist (MFPlay takes the window at
// creation). Its events arrive on an MF worker thread and are posted to the
// App's thread with a generation stamp, as in audio_win32.cpp.
#include "plat/video.h"

#include "win32/win32.h"

// Media Foundation headers must follow <windows.h>.
#include <mfapi.h>
#include <mferror.h>
#include <mfplay.h>
#include <propidl.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>

namespace plat::video {

namespace {

using audio::Error;
using audio::Failure;
using win32::toWide;

bool nullMedia() {
    const char *v = std::getenv("PLAT_AUDIO_HELPERS");
    return v && *v;
}

constexpr wchar_t kClass[] = L"msgaVideoSurface";

class WinVideo final : public Player, public IMFPMediaPlayerCallback {
public:
    explicit WinVideo(App &app) : _app(app) {}
    ~WinVideo() override {
        *_alive = false;
        stop();
        if (_child)
            DestroyWindow(_child);
    }

    void load(const std::string &path) override {
        stop();
        _path = path;
        startIfReady();
    }
    void play() override {
        if (!_player || !_loaded)
            return;
        if (_ended)
            seek(0);
        _ended = false;
        if (SUCCEEDED(_player->Play()))
            _playing = true;
    }
    void pause() override {
        if (_player && SUCCEEDED(_player->Pause()))
            _playing = false;
    }
    void seek(int64_t ms) override {
        if (!_player)
            return;
        _ended = false;
        PROPVARIANT v;
        PropVariantInit(&v);
        v.vt            = VT_I8;
        v.hVal.QuadPart = std::max<int64_t>(0, ms) * 10000;
        _player->SetPosition(MFP_POSITIONTYPE_100NS, &v);
        PropVariantClear(&v);
    }
    void stop() override {
        ++_generation;
        _path.clear();
        _loaded = _playing = _ended = false;
        _size                       = {};
        _duration                   = 0;
        if (!_player)
            return;
        IMFPMediaPlayer *p = _player;
        _player            = nullptr;
        p->Shutdown();
        p->Release();
    }

    bool    playing() const override { return _playing; }
    // Played out, MFPlay goes back to 0: the position stays at the end.
    int64_t positionMs() const override {
        return _ended ? durationMs() : query(&IMFPMediaPlayer::GetPosition);
    }
    int64_t durationMs() const override {
        const int64_t d = query(&IMFPMediaPlayer::GetDuration);
        return d > 0 ? d : _duration;
    }
    Size    videoSize() const override { return _size; }
    bool    paintsItself() const override { return true; }

    void setVideoRect(Window &w, Rect r) override {
        auto *parent = static_cast<HWND>(w.nativeHandle());
        if (!parent)
            return;
        if (!_child) {
            registerClass();
            // The app's painting must not cover the picture.
            SetWindowLongPtrW(
                parent, GWL_STYLE, GetWindowLongPtrW(parent, GWL_STYLE) | WS_CLIPCHILDREN
            );
            _child = IsWindow(parent) ? CreateWindowExW(
                                            0, kClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1,
                                            1, parent, nullptr, GetModuleHandleW(nullptr), nullptr
                                        )
                                      : nullptr;
            if (!_child) { // no real window (the headless test backend): nothing can show
                _noWindow = true;
                startIfReady();
                return;
            }
            SetWindowLongPtrW(_child, GWLP_USERDATA, LONG_PTR(this));
        }
        startIfReady(); // the player needs the window, not its place
        if (r.w <= 0 || r.h <= 0) {
            ShowWindow(_child, SW_HIDE);
            return;
        }
        MoveWindow(_child, r.x, r.y, r.w, r.h, TRUE);
        ShowWindow(_child, SW_SHOWNA);
        if (_player)
            _player->UpdateVideo();
    }

    // ── IUnknown: lifetime is the Player's, so Release never deletes ────────
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override {
        if (!ppv)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IMFPMediaPlayerCallback)) {
            *ppv = static_cast<IMFPMediaPlayerCallback *>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&_ref); }
    STDMETHODIMP_(ULONG) Release() override { return InterlockedDecrement(&_ref); }

    // ── IMFPMediaPlayerCallback (MF worker thread) ──────────────────────────
    void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER *h) override {
        if (!h)
            return;
        const int gen = _generation.load();
        switch (h->eEventType) {
        case MFP_EVENT_TYPE_MEDIAITEM_CREATED: {
            if (FAILED(h->hrEvent)) {
                post(gen, [this] { failed({Error::Unsupported, {}}); });
                return;
            }
            auto *e = MFP_GET_MEDIAITEM_CREATED_EVENT(h);
            if (e->pMediaItem && h->pMediaPlayer && int(e->dwUserData) == gen)
                h->pMediaPlayer->SetMediaItem(e->pMediaItem);
            break;
        }
        case MFP_EVENT_TYPE_MEDIAITEM_SET: {
            Size    size;
            int64_t duration = 0;
            if (SUCCEEDED(h->hrEvent) && h->pMediaPlayer) {
                SIZE native{};
                if (SUCCEEDED(h->pMediaPlayer->GetNativeVideoSize(&native, nullptr)))
                    size = {int(native.cx), int(native.cy)};
            }
            // The player says 0 until playback starts; the item knows already.
            if (auto *e = MFP_GET_MEDIAITEM_SET_EVENT(h); SUCCEEDED(h->hrEvent) && e->pMediaItem) {
                PROPVARIANT v;
                PropVariantInit(&v);
                if (SUCCEEDED(e->pMediaItem->GetDuration(MFP_POSITIONTYPE_100NS, &v)) &&
                    v.vt == VT_UI8)
                    duration = int64_t(v.uhVal.QuadPart / 10000);
                PropVariantClear(&v);
            }
            post(gen, [this, ok = SUCCEEDED(h->hrEvent), size, duration] {
                if (!ok) {
                    failed({Error::Unsupported, {}});
                    return;
                }
                _loaded   = true;
                _size     = size;
                _duration = duration;
                if (onLoaded)
                    onLoaded();
            });
            break;
        }
        case MFP_EVENT_TYPE_PLAYBACK_ENDED:
            post(gen, [this] {
                _playing = false;
                _ended   = true;
                if (onEnded)
                    onEnded();
            });
            break;
        case MFP_EVENT_TYPE_ERROR:
            post(gen, [this] {
                _playing = false;
                failed({Error::PlaybackFailed, {}});
            });
            break;
        default:
            break;
        }
    }

private:
    static LRESULT CALLBACK surfaceProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto *self = reinterpret_cast<WinVideo *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC         dc = BeginPaint(hwnd, &ps);
            if (self && self->_player && self->_loaded)
                self->_player->UpdateVideo();
            else
                FillRect(dc, &ps.rcPaint, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_NCHITTEST:
            return HTTRANSPARENT; // clicks go to the app's window underneath
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    static void registerClass() {
        static const bool done = [] {
            WNDCLASSW c{};
            c.lpfnWndProc   = surfaceProc;
            c.hInstance     = GetModuleHandleW(nullptr);
            c.lpszClassName = kClass;
            c.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            c.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
            return RegisterClassW(&c) != 0;
        }();
        (void)done;
    }

    void startIfReady() {
        if (_player || _path.empty())
            return;
        const int gen = _generation.load();
        if (_noWindow) {
            post(gen, [this] { failed({Error::Unavailable, {}}); });
            return;
        }
        if (!_child)
            return;
        if (nullMedia()) {
            post(gen, [this] { failed({Error::Unavailable, {}}); });
            return;
        }
        static const bool mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
        HRESULT           hr =
            mf ? MFPCreateMediaPlayer(
                     nullptr, FALSE, MFP_OPTION_FREE_THREADED_CALLBACK, this, _child, &_player
                 )
               : E_FAIL;
        if (FAILED(hr) || !_player) {
            _player = nullptr;
            post(gen, [this] { failed({Error::Unavailable, {}}); });
            return;
        }
        _player->SetBorderColor(RGB(0, 0, 0));
        std::wstring w = toWide(_path);
        std::replace(w.begin(), w.end(), L'/', L'\\');
        hr = _player->CreateMediaItemFromURL(w.c_str(), FALSE, DWORD_PTR(gen), nullptr);
        if (FAILED(hr))
            post(gen, [this] { failed({Error::Unsupported, {}}); });
    }

    void failed(const Failure &f) {
        if (onFailed)
            onFailed(f);
    }

    template <class F>
    void post(int gen, F &&f) {
        _app.post([this, alive = _alive, gen, fn = std::forward<F>(f)] {
            if (*alive && gen == _generation.load())
                fn();
        });
    }

    int64_t query(HRESULT (STDMETHODCALLTYPE IMFPMediaPlayer::*fn)(REFGUID, PROPVARIANT *)) const {
        if (!_player)
            return 0;
        PROPVARIANT v;
        PropVariantInit(&v);
        int64_t ms = 0;
        if (SUCCEEDED((_player->*fn)(MFP_POSITIONTYPE_100NS, &v)) && v.vt == VT_I8)
            ms = v.hVal.QuadPart / 10000;
        PropVariantClear(&v);
        return ms;
    }

    App                  &_app;
    std::shared_ptr<bool> _alive  = std::make_shared<bool>(true);
    IMFPMediaPlayer      *_player = nullptr;
    HWND                  _child  = nullptr;
    std::string           _path;
    LONG                  _ref = 1;
    std::atomic<int>      _generation{0};
    bool                  _loaded = false, _playing = false, _ended = false;
    bool                  _noWindow = false; // setVideoRect was given no real window
    int64_t               _duration = 0;     // the item's, known before playback
    Size                  _size;
};

} // namespace

std::unique_ptr<Player> Player::create(App &app) {
    return std::make_unique<WinVideo>(app);
}

} // namespace plat::video
