#pragma once
#include "Base.hpp"
#include <audiopolicy.h>
#include <winstring.h>
#include <shcore.h>
// Only the WinRT calls used here are imported. Keep the app SDK-free at runtime.
template <class T> struct Ref {
    T *v = nullptr;
    Ref() = default;
    Ref(const Ref &) = delete;
    Ref(Ref &&r) : v(std::exchange(r.v, nullptr)) {}
    Ref &operator=(Ref &&r) {
        if (this != &r) {
            clear();
            v = std::exchange(r.v, nullptr);
        }
        return *this;
    }
    void clear() {
        if (v) v->Release();
        v = nullptr;
    }
    ~Ref() { clear(); }
    T **put() {
        clear();
        return &v;
    }
    void **out() { return (void **)put(); }
    T *operator->() const { return v; }
    explicit operator bool() const { return v != nullptr; }
};
namespace rt {
using Obj = Ref<IInspectable>;
GUID guid(const wchar_t *id) {
    GUID x{};
    CLSIDFromString(id, &x);
    return x;
}
template <class... Args> HRESULT call(const Obj &o, int slot, Args... args) {
    if (!o) return E_POINTER;
    using Fn = HRESULT(STDMETHODCALLTYPE *)(void *, Args...);
    return ((Fn)(*(void ***)o.v)[slot])(o.v, args...);
}
struct Hstr {
    HSTRING h = nullptr;
    Hstr(const wstring &s) { WindowsCreateString(s.data(), U(s.size()), &h); }
    ~Hstr() { WindowsDeleteString(h); }
};
Obj factory(const wchar_t *cl, const wchar_t *id) {
    Hstr s(cl);
    Obj f;
    RoGetActivationFactory(s.h, guid(id), f.out());
    return f;
}
template <class... A> Obj get(const Obj &o, int slot, A... a) {
    Obj r;
    if (FAILED(call(o, slot, a..., r.put()))) r.clear();
    return r;
}
template <class T> T val(const Obj &o, int slot, T fallback = {}) {
    T a = fallback;
    if (FAILED(call(o, slot, &a))) return fallback;
    return a;
}
wstring str(const Obj &o, int slot, UINT32 limit = 1024) {
    HSTRING h = val<HSTRING>(o, slot);
    if (!h) return L"";
    UINT32 n = 0;
    auto s = WindowsGetStringRawBuffer(h, &n);
    wstring t(s, min(n, limit));
    WindowsDeleteString(h);
    return t;
}
bool wait(const Obj &op, int ms = 2200) {
    Obj info;
    if (!op || FAILED(op->QueryInterface(guid(L"{00000036-0000-0000-C000-000000000046}"), info.out())))
        return false;
    Ticks end = now() + ms;
    while (now() < end) {
        int st = val<int>(info, 7, -1);
        if (st != 0) return st == 1;
        Sleep(10);
    }
    call(info, 9);
    return false;
}
Obj result(const Obj &op) {
    if (wait(op)) return get(op, 8);
    return {};
}
Obj manager() {
    auto f = factory(L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager",
                     L"{2050c4ee-11a0-57de-aed7-c97c70338245}");
    return result(get(f, 6));
}
vector<BYTE> readArt(const Obj &thumb) {
    vector<BYTE> data;
    if (!thumb) return {};
    auto stream = result(get(thumb, 6));
    if (!stream) return {};
    Ref<IStream> input;
    if (FAILED(CreateStreamOverRandomAccessStream(stream.v, IID_IStream, input.out()))) return {};
    STATSTG stat{};
    if (FAILED(input->Stat(&stat, STATFLAG_NONAME)) || stat.cbSize.QuadPart < 16 ||
        stat.cbSize.QuadPart > 4 * 1024 * 1024)
        return {};
    ULONG size = stat.cbSize.LowPart, got = 0;
    data.resize(size);
    if (FAILED(input->Read(data.data(), size, &got)) || got != size) data.clear();
    return data;
}
vector<BYTE> art(const Obj &prop) {
    return readArt(get(prop, 15));
}
bool lockImage(const wstring &path) {
    auto f = factory(L"Windows.Storage.StorageFile", L"{5984c710-daf2-43c8-8bb4-a4d3eacfd03f}");
    Hstr file(path);
    auto image = result(get(f, 6, file.h));
    if (!image) return false;
    auto lock = factory(L"Windows.System.UserProfile.LockScreen", L"{3ee9d3ad-b607-40ae-b426-7631d9821269}");
    auto op = get(lock, 8, image.v);
    return wait(op, 10000) && SUCCEEDED(call(op, 8));
}
} // namespace rt
struct Playing {
    wstring title, artist, source, sourceAumid, trackId, key;
    bool hasTrackMeta = false, canSeek = false, fallback = false;
    bool connected = false, playing = false, shuffle = false, changed = false;
    int repeat = 0;
    double position = 0, duration = 0;
    Ticks sample = 0;
    DWORD fallbackPid = 0;
    HWND fallbackHwnd = nullptr;
    wstring fallbackExe;
    vector<BYTE> image;
    double elapsed() const {
        return clamp(position + (playing ? (now() - sample) * .001 : 0.), 0., duration);
    }
} song;
#include "TrackLibrary.hpp"

void readTrack(const rt::Obj &session, const rt::Obj &prop, Playing &p) {
    using namespace rt;
    auto artist = str(prop, 9);
    if (artist.empty()) artist = str(prop, 8);
    trackMetadata(p, str(session, 6), str(prop, 6), artist);
}

#include "Spotify.hpp"

// The local write always runs first. Only a successfully persisted click is
// eligible for optional synchronization, and network errors never undo it.
void syncTrackLike(TrackSnapshot track, bool liked) {
    using namespace music;
    unsigned revision = track.revision;
    network.post([track = std::move(track), liked, revision] {
        if (shuttingDown || !spotify::config.enabled()) return;
        auto valid = [&] {
            return !shuttingDown && revision == likeRevision && track.generation == trackGeneration;
        };
        auto result = spotify::sync(track, liked, spotify::config, spotify::http, valid,
                                    [&] { return spotify::stillPlaying(track); });
        onUI([track, liked, revision, result] {
            if (shuttingDown || revision != likeRevision) return;
            ui.status = result.message;
            if (result.id.empty()) return;
            if (sameTrack(track, song) && track.generation == trackGeneration) song.trackId = result.id;
            auto it = ui.index.favorites.find(track.key);
            if (!liked || it == ui.index.favorites.end()) return;
            it->second.track.trackId = result.id;
            music::files.post([key = track.key, id = result.id] {
                auto stored = disk.index.favorites.find(key);
                if (stored == disk.index.favorites.end()) return;
                stored->second.track.trackId = id;
                disk.save(false);
            });
        });
    });
}

namespace music {
void start(const wstring &root) {
    ui.root = root;
    shuttingDown = false;
    if (!files.start()) {
        ui.status = tr(L"Не удалось запустить медиатеку", L"Could not start the media library");
        return;
    }
    files.post([root] {
        bool ok = disk.load(root);
        onUI([ok, data = disk.index]() mutable {
            ui.ready = ok;
            if (ok) ui.index = std::move(data);
            else ui.status = tr(L"Ошибка чтения TSV · запись отключена", L"TSV read error · saving disabled");
        });
    });
    if (!network.start()) {
        ui.status = tr(L"Spotify недоступен · только локально", L"Spotify unavailable · local only");
        return;
    }
    network.post([root] {
        bool ok = spotify::config.load(root + L"\\spotify.ini");
        onUI([ok, enabled = spotify::config.enabled()] {
            ui.configured = enabled;
            if (!ok) ui.status = tr(L"Проверьте настройки Spotify", L"Check Spotify settings");
        });
    });
}
void stop() {
    shuttingDown = true;
    ++likeRevision;
    files.stop();
    network.stop();
    completions.drain();
    spotify::config.reset();
}
void configure(wstring client, wstring token) {
    if (!network.thread || ui.busy) return;
    ui.busy = true;
    ++likeRevision;
    network.post([client = std::move(client), token = std::move(token)]() mutable {
        auto &cfg = spotify::config;
        bool ok;
        if (client.empty()) {
            ok = DeleteFileW(cfg.path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
            if (ok) cfg.reset();
        } else ok = cfg.save(client, token);
        spotify::wipe(token);
        onUI([ok, enabled = cfg.enabled()] {
            ui.busy = false;
            ui.configured = enabled;
            ui.status = !ok ? tr(L"Ошибка сохранения Spotify", L"Could not save to Spotify") :
                         enabled ? tr(L"Проверка при следующем лайке", L"Will check on next like") : tr(L"Spotify отключён", L"Spotify disconnected");
            notify(ui.status);
        });
    });
}
bool toggleLike(const Playing &p) {
    auto track = snapshot(p);
    if (!ui.ready || !track || shuttingDown) return false;
    auto it = ui.index.favorites.find(track.key);
    bool liked = it == ui.index.favorites.end();
    bool conflict = false;
    if (!liked && it->second.track.sourceAumid == track.sourceAumid) {
        auto &previous = it->second.track.trackId;
        conflict = !previous.empty() && !track.trackId.empty() && previous != track.trackId;
        if (track.trackId.empty()) track.trackId = previous;
    }
    unsigned revision = ++likeRevision;
    track.revision = revision;
    Favorite f{LL(std::time(nullptr)), track};
    ui.index.set(f, liked);
    motion.pulseLike();
    bool sync = ui.configured && !ui.busy && !conflict && spotify::source(track.sourceAumid);
    ui.status = conflict ? tr(L"Другой ID трека · только локально", L"Different track ID · local only") :
                sync ? tr(L"Проверка трека в Spotify", L"Checking track on Spotify") : tr(L"Только локально", L"Local only");
    files.post([f, liked, sync, revision] {
        disk.index.set(f, liked);
        if (!disk.save(false)) {
            onUI([revision] { if (revision == likeRevision) ui.status = tr(L"Изменения только в памяти", L"Changes kept in memory"); });
            return;
        }
        if (sync && !shuttingDown) syncTrackLike(f.track, liked);
    });
    notify(liked ? tr(L"Добавлено в избранное", L"Added to favorites") : tr(L"Удалено из избранного", L"Removed from favorites"), 1600);
    return true;
}
bool toggleMark(const Playing &p, int at = -1) {
    auto track = snapshot(p);
    if (!ui.ready || !track || track.duration <= 0 || shuttingDown) return false;
    int sec = at < 0 ? int(p.elapsed()) : at;
    if (sec < 0 || sec > track.duration) return false;
    const auto &list = ui.index.marks(track.key);
    bool present = std::binary_search(list.begin(), list.end(), sec);
    if (!ui.index.setMark(track.key, sec, !present)) return false;
    files.post([key = track.key, sec, present] {
        disk.index.setMark(key, sec, !present);
        disk.save(true);
    });
    motion.musicDirty = true;
    notify((present ? tr(L"Закладка снята · ", L"Bookmark removed · ") : tr(L"Закладка добавлена · ", L"Bookmark added · ")) + timeStr(sec), 1600);
    return true;
}
void openFavorites() {
    if (!files.thread) return;
    files.post([ready = ui.ready] {
        if (GetFileAttributesW(disk.favorites.c_str()) == INVALID_FILE_ATTRIBUTES &&
            (!ready || !disk.save(false))) return;
        wchar_t system[MAX_PATH]{};
        if (!GetSystemDirectoryW(system, MAX_PATH) ||
            !run(wstring(system) + L"\\notepad.exe", L"\"" + disk.favorites + L"\""))
            onUI([] { notify(tr(L"Не удалось открыть favorites.tsv", L"Could not open favorites.tsv")); });
    });
}
void exportPlaylist(const wstring &path) {
    if (!ui.ready || path.empty()) return;
    files.post([path] {
        int linked = 0;
        auto bytes = disk.index.playlist(linked);
        auto count = int(disk.index.recent.size());
        bool ok = atomicWrite(path, bytes);
        onUI([ok, linked, count] {
            notify(ok ? fmt(tr(L"Экспорт .m3u · ссылок %d из %d", L".m3u export · %d of %d links"), linked, count)
                      : tr(L"Не удалось сохранить .m3u", L"Could not save .m3u"));
        });
    });
}
} // namespace music

struct SeekRequest {
    TrackSnapshot track;
    double seconds = 0;
};
bool seekAllowed(const SeekRequest &request, const Playing &live, LL start, LL end,
                 LL minimum, LL maximum, LL &target) {
    if (!sameTrack(request.track, live) || !live.canSeek || live.duration <= 0 || end <= start ||
        !std::isfinite(request.seconds) || request.seconds < 0 || request.seconds > live.duration ||
        request.track.generation != trackGeneration.load()) return false;
    LL delta = llround(request.seconds * 1.e7);
    if (start > LLONG_MAX - delta) return false;
    target = start + delta;
    return target <= end && (maximum <= minimum || (target >= minimum && target <= maximum));
}

HANDLE mediaThread = nullptr, mediaKick = nullptr;
struct MediaCommand {
    int code = -1;
    SeekRequest seek;
};
std::mutex commandLock;
MediaCommand command;
std::atomic<bool> stopMedia{false}, needMedia{false}, mediaOk{false};
void ctrl(int code, SeekRequest seek = {}) {
    std::lock_guard<std::mutex> guard(commandLock);
    command = {code, std::move(seek)};
    SetEvent(mediaKick);
}
bool seekTrack(const TrackSnapshot &track, double seconds) {
    if (!sameTrack(track, song) || !song.canSeek || song.duration <= 0 ||
        seconds < 0 || seconds > song.duration) {
        notify(tr(L"Перемотка недоступна для этого трека", L"Seeking unavailable for this track"));
        return false;
    }
    ctrl(24, {track, seconds});
    return true;
}

namespace wasapi_media {

inline wstring trimCopy(const wstring &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] <= L' ' || s[a] == 0x200b || s[a] == 0xfeff)) ++a;
    while (b > a && (s[b - 1] <= L' ' || s[b - 1] == 0x200b || s[b - 1] == 0xfeff)) --b;
    return s.substr(a, b - a);
}

inline bool endsWithCi(const wstring &s, const wchar_t *suffix) {
    size_t n = wcslen(suffix);
    return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, suffix) == 0;
}

inline wstring friendlyExeName(const wstring &exeStem) {
    if (exeStem.empty()) return tr(L"Аудио Windows", L"Windows audio");
    if (!_wcsicmp(exeStem.c_str(), L"aimp") || !_wcsicmp(exeStem.c_str(), L"aimp3") ||
        !_wcsicmp(exeStem.c_str(), L"aimp4") || !_wcsicmp(exeStem.c_str(), L"aimp5"))
        return L"AIMP";
    if (!_wcsicmp(exeStem.c_str(), L"vlc")) return L"VLC";
    if (!_wcsicmp(exeStem.c_str(), L"foobar2000")) return L"foobar2000";
    if (!_wcsicmp(exeStem.c_str(), L"mpv")) return L"mpv";
    if (!_wcsicmp(exeStem.c_str(), L"winamp")) return L"Winamp";
    if (!_wcsicmp(exeStem.c_str(), L"musicbee")) return L"MusicBee";
    if (!_wcsicmp(exeStem.c_str(), L"spotify")) return L"Spotify";
    if (!_wcsicmp(exeStem.c_str(), L"chrome")) return L"Chrome";
    if (!_wcsicmp(exeStem.c_str(), L"msedge")) return L"Edge";
    if (!_wcsicmp(exeStem.c_str(), L"firefox")) return L"Firefox";
    if (!_wcsicmp(exeStem.c_str(), L"browser")) return tr(L"Яндекс Браузер", L"Yandex Browser");
    if (!_wcsicmp(exeStem.c_str(), L"opera")) return L"Opera";
    if (!_wcsicmp(exeStem.c_str(), L"discord")) return L"Discord";
    if (!_wcsicmp(exeStem.c_str(), L"telegram")) return L"Telegram";
    wstring out = exeStem;
    if (!out.empty() && out[0] >= L'a' && out[0] <= L'z') out[0] = wchar_t(out[0] - L'a' + L'A');
    return out;
}

inline bool isKnownPlayerExe(const wstring &exeStem) {
    static const wchar_t *kPlayers[] = {
        L"aimp", L"aimp3", L"aimp4", L"aimp5", L"foobar2000", L"vlc", L"mpv", L"winamp",
        L"musicbee", L"potplayer", L"potplayermini", L"potplayermini64", L"mpc-hc", L"mpc-hc64",
        L"mpc-be", L"mpc-be64", L"wmplayer", L"spotify", L"yandexmusic", L"deezer", L"tidal",
        L"itunes", L"audacious", L"clementine", L"strawberry", L"dopamine", L"xmplay"
    };
    for (auto p : kPlayers)
        if (!_wcsicmp(exeStem.c_str(), p)) return true;
    wstring low = normalized(exeStem);
    return low.find(L"player") != wstring::npos || low.find(L"music") != wstring::npos ||
           low.find(L"audio") != wstring::npos || low.find(L"teto") != wstring::npos;
}

inline void parseWindowTrack(const wstring &rawTitle, const wstring &exeStem,
                             wstring &outTitle, wstring &outArtist) {
    wstring s = trimCopy(rawTitle);
    // Strip leading play indicator glyphs
    while (!s.empty() && (s[0] == L'▶' || s[0] == L'►' || s[0] == L'▷' || s[0] == L'♪' ||
                          s[0] == L'♫' || s[0] == L'•' || s[0] == L' ')) {
        s.erase(s.begin());
    }
    s = trimCopy(s);

    // Strip common player / browser suffixes (repeat in case nested like "Song - YouTube - Google Chrome")
    static const wchar_t *kSuffixes[] = {
        L" - Google Chrome", L" - Microsoft Edge", L" - Microsoft\u200b Edge",
        L" - Mozilla Firefox", L" - Opera", L" - Opera GX", L" - Brave", L" - Vivaldi",
        L" - Яндекс Браузер", L" - Yandex", L" - YouTube", L" - Twitch", L" - SoundCloud",
        L" - AIMP", L" — AIMP", L" - VLC media player", L" - Медиаплеер VLC",
        L" - foobar2000", L" [foobar2000]", L" - MusicBee", L" - Winamp", L" - mpv",
        L" - PotPlayer", L" - MPC-HC", L" - MPC-BE", L" - Media Player Classic",
        L" [Paused]", L" (Paused)", L" [Пауза]", L" (Пауза)", L" - Playing"
    };
    for (int pass = 0; pass < 3; ++pass) {
        bool stripped = false;
        for (auto suf : kSuffixes) {
            if (endsWithCi(s, suf)) {
                s.resize(s.size() - wcslen(suf));
                s = trimCopy(s);
                stripped = true;
            }
        }
        if (!stripped) break;
    }

    // Strip leading "AIMP - " or "AIMP: "
    if (s.size() > 7 && _wcsnicmp(s.c_str(), L"AIMP - ", 7) == 0) s = trimCopy(s.substr(7));
    else if (s.size() > 6 && _wcsnicmp(s.c_str(), L"AIMP: ", 6) == 0) s = trimCopy(s.substr(6));

    // Strip audio/video file extension if raw filename is shown as title
    static const wchar_t *kExts[] = {
        L".mp3", L".flac", L".wav", L".ogg", L".opus", L".m4a", L".aac", L".wma", L".alac", L".mp4", L".mkv", L".webm"
    };
    for (auto ext : kExts) {
        if (endsWithCi(s, ext) && s.size() > wcslen(ext) + 1) {
            s.resize(s.size() - wcslen(ext));
            s = trimCopy(s);
            break;
        }
    }

    wstring appName = friendlyExeName(exeStem);
    if (s.empty() || !_wcsicmp(s.c_str(), exeStem.c_str()) || !_wcsicmp(s.c_str(), appName.c_str())) {
        outTitle = appName;
        outArtist = tr(L"Аудиопоток Windows", L"Windows audio stream");
        return;
    }

    // Split "Artist - Title" / "Artist — Title" / "Artist – Title"
    static const wchar_t *kSeps[] = {L" — ", L" – ", L" - "};
    for (auto sep : kSeps) {
        auto pos = s.find(sep);
        if (pos != wstring::npos && pos > 0) {
            wstring left = trimCopy(s.substr(0, pos));
            wstring right = trimCopy(s.substr(pos + wcslen(sep)));
            if (!left.empty() && !right.empty()) {
                outArtist = std::move(left);
                outTitle = std::move(right);
                return;
            }
        }
    }
    outTitle = std::move(s);
    outArtist = appName;
}

struct WindowProbe {
    DWORD pid = 0;
    wstring exeStem;
    HWND bestHwnd = nullptr;
    wstring bestTitle;
    int bestScore = -1;
};

inline BOOL CALLBACK enumPidWindows(HWND h, LPARAM lp) {
    auto &probe = *reinterpret_cast<WindowProbe *>(lp);
    DWORD wpid = 0;
    GetWindowThreadProcessId(h, &wpid);
    if (wpid != probe.pid) return TRUE;
    wchar_t cls[128]{};
    GetClassNameW(h, cls, 128);
    if (!_wcsicmp(cls, L"IME") || !_wcsicmp(cls, L"MSCTFIME UI") || !_wcsicmp(cls, L"Default IME") ||
        !_wcsicmp(cls, L"GDI+ Hook Window Class") || !_wcsicmp(cls, L"tooltips_class32") ||
        !_wcsicmp(cls, L"ComboLBox"))
        return TRUE;
    wchar_t buf[512]{};
    int len = GetWindowTextW(h, buf, 512);
    wstring title = len > 0 ? trimCopy(wstring(buf, len)) : wstring();
    if (title.empty()) return TRUE;

    int score = 10;
    bool vis = IsWindowVisible(h) != FALSE;
    if (vis) score += 100;
    if (GetWindow(h, GW_OWNER) == nullptr) score += 25;
    if (wcsstr(cls, L"AIMP") || wcsstr(cls, L"foobar") || wcsstr(cls, L"Winamp")) score += 260;
    if (title.find(L" - ") != wstring::npos || title.find(L" — ") != wstring::npos ||
        title.find(L" – ") != wstring::npos)
        score += 180;
    if (_wcsicmp(title.c_str(), probe.exeStem.c_str()) != 0 &&
        _wcsicmp(title.c_str(), friendlyExeName(probe.exeStem).c_str()) != 0)
        score += 90;
    if (score > probe.bestScore) {
        probe.bestScore = score;
        probe.bestHwnd = h;
        probe.bestTitle = std::move(title);
    }
    return TRUE;
}

struct IMinAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float *pfPeak) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT *pnChannelCount) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32 u32ChannelCount, float *afPeakValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD *pdwHardwareSupportMask) = 0;
};
static const IID kIidAudioMeterInfo = {
    0xC02216F6, 0x8C67, 0x4B5B, {0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64}};

struct AudioFallbackScanner {
    Ref<IMMDeviceEnumerator> enumerator;
    Ref<IMMDevice> device;
    Ref<IAudioSessionManager2> mgr;
    Ticks devCheckAt = 0;
    DWORD lastPid = 0;
    Ticks lastAudibleAt = 0;

    void reset() {
        mgr.clear();
        device.clear();
    }

    bool ensureManager() {
        Ticks n = now();
        if (mgr && n < devCheckAt) return true;
        devCheckAt = n + 3500;
        if (!enumerator) {
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                             __uuidof(IMMDeviceEnumerator), enumerator.out());
        }
        if (!enumerator) return false;
        Ref<IMMDevice> d;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, d.put()))) {
            reset();
            return false;
        }
        LPWSTR newId = nullptr, oldId = nullptr;
        d->GetId(&newId);
        if (device) device->GetId(&oldId);
        bool same = newId && oldId && wcscmp(newId, oldId) == 0;
        if (newId) CoTaskMemFree(newId);
        if (oldId) CoTaskMemFree(oldId);
        if (same && mgr) return true;
        reset();
        device = std::move(d);
        if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, mgr.out()))) {
            reset();
            return false;
        }
        return true;
    }

    bool probe(Playing &out) {
        if (!ensureManager()) return false;
        Ref<IAudioSessionEnumerator> sessions;
        int count = 0;
        if (FAILED(mgr->GetSessionEnumerator(sessions.put())) || FAILED(sessions->GetCount(&count)) || count <= 0) {
            reset();
            return false;
        }
        DWORD selfPid = GetCurrentProcessId();
        Ticks n = now();

        struct Candidate {
            DWORD pid = 0;
            float peak = 0.f;
            float score = -1e9f;
            wstring exePath, exeStem, displayName;
            bool audible = false;
        };
        Candidate best;
        bool found = false;

        for (int i = 0; i < count; ++i) {
            Ref<IAudioSessionControl> base;
            Ref<IAudioSessionControl2> ctrl;
            AudioSessionState state{};
            if (FAILED(sessions->GetSession(i, base.put())) ||
                FAILED(base->QueryInterface(__uuidof(IAudioSessionControl2), ctrl.out())) ||
                FAILED(ctrl->GetState(&state)))
                continue;
            if (state != AudioSessionStateActive || ctrl->IsSystemSoundsSession() == S_OK) continue;
            DWORD pid = 0;
            if (FAILED(ctrl->GetProcessId(&pid)) || !pid || pid == selfPid) continue;

            BOOL muted = FALSE;
            Ref<ISimpleAudioVolume> vol;
            if (SUCCEEDED(ctrl->QueryInterface(__uuidof(ISimpleAudioVolume), vol.out()))) vol->GetMute(&muted);
            if (muted) continue;

            float peak = 0.f;
            Ref<IMinAudioMeterInformation> meter;
            if (SUCCEEDED(ctrl->QueryInterface(kIidAudioMeterInfo, meter.out())))
                meter->GetPeakValue(&peak);

            bool audible = peak > 0.0008f;
            bool grace = (pid == lastPid && lastAudibleAt && n < lastAudibleAt + 3500);
            if (!audible && !grace) continue;

            wstring exePath, exeStem;
            if (HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                wchar_t buf[2048]{};
                DWORD sz = 2048;
                if (QueryFullProcessImageNameW(hp, 0, buf, &sz) && sz > 0) {
                    exePath.assign(buf, sz);
                    exeStem = exePath;
                    auto sl = exeStem.find_last_of(L"\\/");
                    if (sl != wstring::npos) exeStem.erase(0, sl + 1);
                    auto dt = exeStem.find_last_of(L'.');
                    if (dt != wstring::npos) exeStem.resize(dt);
                }
                CloseHandle(hp);
            }
            if (exeStem.empty()) continue;

            LPWSTR disp = nullptr;
            wstring dispName;
            if (SUCCEEDED(ctrl->GetDisplayName(&disp)) && disp) {
                dispName = disp;
                CoTaskMemFree(disp);
                if (!dispName.empty() && dispName[0] == L'@') dispName.clear();
            }

            float sc = (audible ? 1000.f : 400.f) + min(peak, 1.f) * 500.f;
            if (isKnownPlayerExe(exeStem)) sc += 250.f;
            if (pid == lastPid) sc += 45.f; // hysteresis to avoid rapid ping-pong

            if (!found || sc > best.score) {
                found = true;
                best = {pid, peak, sc, std::move(exePath), std::move(exeStem), std::move(dispName), audible};
            }
        }
        if (!found) return false;
        if (best.audible) {
            lastPid = best.pid;
            lastAudibleAt = n;
        }

        WindowProbe wp;
        wp.pid = best.pid;
        wp.exeStem = best.exeStem;
        EnumWindows(enumPidWindows, reinterpret_cast<LPARAM>(&wp));

        wstring rawTitle = !wp.bestTitle.empty() ? wp.bestTitle : best.displayName;
        wstring parsedTitle, parsedArtist;
        parseWindowTrack(rawTitle, best.exeStem, parsedTitle, parsedArtist);

        out.connected = true;
        out.playing = true;
        out.fallback = true;
        out.canSeek = false;
        out.fallbackPid = best.pid;
        out.fallbackHwnd = wp.bestHwnd;
        out.fallbackExe = best.exePath;
        wstring srcName = friendlyExeName(best.exeStem);
        trackMetadata(out, L"wasapi:" + best.exeStem, parsedTitle, parsedArtist);
        out.source = srcName;
        out.sample = n;
        return true;
    }
};

inline bool sendFallbackControl(int cmd, HWND targetHwnd) {
    UINT appCmd = 0;
    WORD vk = 0;
    if (cmd == 20) {
        appCmd = APPCOMMAND_MEDIA_PLAY_PAUSE;
        vk = VK_MEDIA_PLAY_PAUSE;
    } else if (cmd == 16) {
        appCmd = APPCOMMAND_MEDIA_NEXTTRACK;
        vk = VK_MEDIA_NEXT_TRACK;
    } else if (cmd == 17) {
        appCmd = APPCOMMAND_MEDIA_PREVIOUSTRACK;
        vk = VK_MEDIA_PREV_TRACK;
    } else {
        return false;
    }
    if (targetHwnd && IsWindow(targetHwnd)) {
        DWORD_PTR res = 0;
        if (SendMessageTimeoutW(targetHwnd, WM_APPCOMMAND, reinterpret_cast<WPARAM>(targetHwnd),
                                MAKELPARAM(0, appCmd), SMTO_ABORTIFHUNG, 250, &res) && res != 0)
            return true;
    }
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = vk;
    in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    in[1].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
    return SendInput(2, in, sizeof(INPUT)) == 2;
}

} // namespace wasapi_media

Pic exeIconCover(const wstring &exePath) {
    if (exePath.empty()) return {};
    HICON hi = nullptr;
    if (ExtractIconExW(exePath.c_str(), 0, &hi, nullptr, 1) == 0 || !hi) {
        SHFILEINFOW sfi{};
        if (SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) hi = sfi.hIcon;
    }
    if (!hi) return {};
    Pic out(new Bitmap(96, 96, PixelFormat32bppPARGB));
    {
        Graphics g(out.get());
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.Clear(Color(0xff121318));
        Bitmap iconBmp(hi);
        if (iconBmp.GetLastStatus() == Ok)
            g.DrawImage(&iconBmp, Rect(20, 20, 56, 56));
    }
    DestroyIcon(hi);
    return out;
}

DWORD WINAPI mediaLoop(void *) {
    using namespace rt;
    auto hr = RoInitialize(RO_INIT_MULTITHREADED);
    {
        Obj mgr;
        wasapi_media::AudioFallbackScanner fallbackScan;
        wstring prev;
        HWND lastFallbackHwnd = nullptr;
        Ticks lastTry = 0;
        while (!stopMedia) {
            MediaCommand pending;
            {
                std::lock_guard<std::mutex> guard(commandLock);
                pending = std::exchange(command, MediaCommand{});
            }
            int cmd = pending.code;
            if (!needMedia && cmd < 0) {
                mgr.clear();
                fallbackScan.reset();
                lastTry = 0;
                prev.clear();
                lastFallbackHwnd = nullptr;
                WaitForSingleObject(mediaKick, INFINITE);
                continue;
            }
            if (!mgr && (!lastTry || now() - lastTry > 12000)) {
                lastTry = now();
                mgr = manager();
                mediaOk = bool(mgr);
            }
            Obj session;
            if (mgr && FAILED(call(mgr, 6, session.put()))) mgr.clear();
            auto m = std::make_unique<Playing>();
            bool smtcActive = false;
            Obj prop;
            if (session) {
                prop = result(get(session, 7));
                auto state = get(session, 9);
                m->connected = true;
                readTrack(session, prop, *m);
                m->canSeek = val<BYTE>(get(state, 6), 20) != 0; // IsPlaybackPositionEnabled
                m->playing = val<int>(state, 7) == 4;
                m->repeat = val<int>(get(state, 9), 6);
                m->shuffle = val<BYTE>(get(state, 11), 6) != 0;
                auto tl = get(session, 8);
                LL start = val<LL>(tl, 6), end = val<LL>(tl, 7);
                m->duration = clamp((end - double(start)) / 1.e7, 0., 864000.);
                m->position = max(0., (val<LL>(tl, 10) - double(start)) / 1.e7);
                m->sample = now();
                FILETIME ft;
                GetSystemTimeAsFileTime(&ft);
                LL last = val<LL>(tl, 11);
                double delta = ((LL(ft.dwHighDateTime) << 32) + ft.dwLowDateTime - double(last)) / 1.e7;
                double rate = val<double>(get(state, 10), 6, 1.);
                if (m->playing && delta > 0 && delta < m->duration + 1 && rate > 0 && rate < 16)
                    m->position += delta * rate;
                smtcActive = m->playing && m->hasTrackMeta;
                if (cmd >= 0 && (smtcActive || !lastFallbackHwnd)) {
                    Obj op;
                    if (cmd == 23)
                        op = get(session, 23, BYTE(!m->shuffle));
                    else if (cmd == 21)
                        op = get(session, 21, (m->repeat + 1) % 3);
                    else if (cmd == 24) {
                        auto current = get(mgr, 6);
                        LL target = 0;
                        if (str(current, 6) == m->sourceAumid &&
                            seekAllowed(pending.seek, *m, start, end, val<LL>(tl, 8), val<LL>(tl, 9), target))
                            op = get(session, 24, target); // TryChangePlaybackPositionAsync, 100 ns ticks
                    } else if (cmd == 16 || cmd == 17 || cmd == 20)
                        op = get(session, cmd);
                    if (!wait(op, 1200) || !val<BYTE>(op, 8)) PostMessageW(mainWnd, wmMedia, 1, 0);
                    cmd = -1;
                }
            }

            // Universal WASAPI audio session fallback: catches AIMP, foobar2000, VLC, mpv,
            // custom players, and any active app outputting sound when SMTC isn't actively playing.
            bool usedFallback = false;
            if (!smtcActive && !testing) {
                Playing fb;
                if (fallbackScan.probe(fb)) {
                    usedFallback = true;
                    lastFallbackHwnd = fb.fallbackHwnd;
                    if (cmd >= 0) {
                        if (!wasapi_media::sendFallbackControl(cmd, fb.fallbackHwnd))
                            PostMessageW(mainWnd, wmMedia, 1, 0);
                        cmd = -1;
                    }
                    *m = std::move(fb);
                } else {
                    lastFallbackHwnd = nullptr;
                }
            } else {
                lastFallbackHwnd = nullptr;
            }

            if (m->connected) {
                wstring key = m->sourceAumid + L"\n" + m->key + (m->fallback ? L"\n" + m->fallbackExe : L"");
                if (prev != key) {
                    prev = key;
                    m->changed = true;
                    if (!usedFallback && prop) m->image = art(prop);
                }
            } else {
                if (cmd >= 0) {
                    if (!wasapi_media::sendFallbackControl(cmd, nullptr))
                        PostMessageW(mainWnd, wmMedia, 1, 0);
                }
                prev.clear();
                m->changed = true;
            }
            bool anyActive = m->connected;
            if (!stopMedia && PostMessageW(mainWnd, wmMedia, 0, (LPARAM)m.get())) m.release();
            WaitForSingleObject(mediaKick, pending.code >= 0 ? 160 : anyActive ? 1000 : 1800);
        }
    }
    if (SUCCEEDED(hr)) RoUninitialize();
    return 0;
}
void mediaDemand(bool on) {
    if (needMedia.exchange(on) != on && mediaKick) SetEvent(mediaKick);
}
void receiveMedia(Playing *raw) {
    unique_ptr<Playing> t(raw);
    if (!t) return;
    if (t->changed) {
        if (!t->image.empty())
            cover = fromData({t->image.data(), (DWORD)t->image.size()}, 156);
        else if (!t->fallbackExe.empty())
            cover = exeIconCover(t->fallbackExe);
        else
            cover.reset();
        vector<BYTE>().swap(t->image);
    }
    if (!sameTrack(snapshot(song), *t)) {
        if (song.hasTrackMeta || t->hasTrackMeta) {
            ++trackGeneration;
            motion.likeElapsed = MotionEngine::LIKE_DURATION;
            motion.likePulse = 1;
            motion.musicDirty = true;
        }
    } else t->trackId = song.trackId;
    song = std::move(*t);
}
void lockAsync(wstring file) {
    HANDLE h = CreateThread(
        nullptr, 0,
        [](void *data) -> DWORD {
            unique_ptr<wstring> path((wstring *)data);
            auto hr = RoInitialize(RO_INIT_MULTITHREADED);
            bool ok = rt::lockImage(*path);
            if (SUCCEEDED(hr)) RoUninitialize();
            PostMessageW(mainWnd, wmLock, ok, 0);
            return 0;
        },
        new wstring(file), 0, nullptr);
    if (h) CloseHandle(h);
}
// Capture output only. No microphone or persistent samples.
struct Sound {
    Ref<IMMDeviceEnumerator> enumerator;
    Ref<IMMDevice> dev;
    Ref<IAudioClient> client;
    Ref<IAudioCaptureClient> cap;
    Ref<IAudioEndpointVolume> volume;
    wstring label = tr(L"Выход Windows", L"Windows output"), deviceId;
    int level = 0;
    bool muted = false, fp = false;
    U bytes = 0, channels = 0, rate = 48000, stride = 0;
    Ticks check = 0, retry = 0, nextLevel = 0, lastSound = 0;
    float buf[1024]{}, wave[128]{}, energy = 0, band[48]{};
    int head = 0, note = -1;
    void close() {
        if (client) client->Stop();
        cap.clear();
        client.clear();
        head = 0;
        memset(buf, 0, sizeof(buf));
    }
    void free() {
        close();
        dev.clear();
        enumerator.clear();
        volume.clear();
        deviceId.clear();
        check = retry = 0;
    }
    void endpoint() {
        if (now() < check) return;
        check = now() + 4500;
        if (!enumerator)
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                             enumerator.out());
        Ref<IMMDevice> d;
        if (!enumerator || FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, d.put()))) {
            if (dev) free();
            check = now() + 5000;
            return;
        }
        LPWSTR id = nullptr;
        d->GetId(&id);
        wstring str = id ? id : L"";
        CoTaskMemFree(id);
        if (dev && str == deviceId) return;
        close();
        dev = std::move(d);
        deviceId = str;
        retry = 0;
        dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, volume.out());
        Ref<IPropertyStore> store;
        PROPERTYKEY friendly = {
            {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};
        if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, store.put()))) {
            PROPVARIANT v{};
            if (SUCCEEDED(store->GetValue(friendly, &v)) && v.vt == VT_LPWSTR && v.pwszVal) label = v.pwszVal;
            PropVariantClear(&v);
        }
    }
    void levels(int set = -1) {
        endpoint();
        if (!volume) return;
        if (set >= 0) volume->SetMasterVolumeLevelScalar(clamp(set / 100.f, 0.f, 1.f), nullptr);
        if (set == -2) {
            BOOL current=FALSE;
            if(SUCCEEDED(volume->GetMute(&current)))volume->SetMute(!current,nullptr);
        }
        float q = 0;
        BOOL m = FALSE;
        volume->GetMasterVolumeLevelScalar(&q);
        volume->GetMute(&m);
        level = int(q * 100 + .5);
        muted = m;
    }
    bool open() {
        if (!dev || now() < retry) return false;
        retry = now() + 5000;
        if (FAILED(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, client.out()))) return false;
        WAVEFORMATEX *f = nullptr;
        if (FAILED(client->GetMixFormat(&f))) {
            close();
            return false;
        }
        fp = f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
             (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && ((WAVEFORMATEXTENSIBLE *)f)->SubFormat.Data1 == 3);
        channels = f->nChannels;
        bytes = f->wBitsPerSample / 8;
        stride = f->nBlockAlign;
        rate = f->nSamplesPerSec;
        HRESULT hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2700000, 0, f,
                                        nullptr);
        CoTaskMemFree(f);
        if (FAILED(hr) || !channels || stride < bytes * channels || bytes < 2 || bytes > 4 || !rate ||
            FAILED(client->GetService(__uuidof(IAudioCaptureClient), cap.out())) || FAILED(client->Start())) {
            close();
            return false;
        }
        return true;
    }
    float sample(const BYTE *b) const {
        if (fp && bytes == 4) {
            float s;
            memcpy(&s, b, 4);
            return std::isfinite(s) ? clamp(s, -1.f, 1.f) : 0.f;
        }
        int32_t n = 0;
        memcpy((BYTE *)&n + (4 - bytes), b, bytes);
        return n / 2147483648.f;
    }
    void fft() {
        using Z = std::complex<float>;
        Z a[1024];
        float sum = 0;
        for (int i = 0, j = 0; i < 1024; i++) {
            float f = buf[(i + head) & 1023];
            sum += f * f;
            a[j] = Z(f * (.5f - .5f * cosf(TAU * i / 1024.f)), 0);
            if ((i & 7) == 0) wave[i / 8] = f;
            int t = 512;
            while (j & t) {
                j ^= t;
                t >>= 1;
            }
            j |= t;
        }
        for (int len = 2; len <= 1024; len *= 2) {
            Z step = std::polar(1.f, -TAU / len);
            for (int i = 0; i < 1024; i += len) {
                Z z(1, 0);
                for (int j = 0; j < len / 2; ++j) {
                    Z u = a[i + j], v = a[i + j + len / 2] * z;
                    a[i + j] = u + v;
                    a[i + j + len / 2] = u - v;
                    z *= step;
                }
            }
        }
        float k = p.gain / 70.f;
        float power = clamp(sqrtf(sum / 1024) * 6 * k, 0.f, 1.f);
        energy = max(power, energy * .72f);
        if (power > .003f) lastSound = now();
        // Approximate the strongest audible pitch with a parabolic FFT peak estimate.
        int peak = 2;
        for (int i = 3; i < min(510, int(2500.f * 1024 / rate)); ++i)
            if (std::norm(a[i]) > std::norm(a[peak])) peak = i;
        float left = std::abs(a[peak - 1]), mid = std::abs(a[peak]), right = std::abs(a[peak + 1]);
        float offset = clamp(.5f * (right - left) / max(1e-5f, 2 * mid - left - right), -.5f, .5f);
        float hz = (peak + offset) * rate / 1024;
        note = mid > .6f && hz > 65 ? (int(lroundf(69 + 12 * log2f(hz / 440))) + 120) % 12 : -1;
        auto bin = [&](int i) { return clamp(int(46 * powf(350.f, i / 48.f) * 1024 / rate), 1, 511); };
        for (int i = 0; i < 48; i++) {
            float mag = 0;
            int x = bin(i);
            for (int j = x; j < max(x + 1, bin(i + 1)); j++)
                mag = max(mag, std::abs(a[j]));
            float v = clamp(log1pf(mag * k * (.6f + i * .05f)) * .265f, 0.f, 1.f);
            band[i] = max(v, band[i] * .72f);
        }
    }
    void step(bool active) {
        if (!active) {
            if (client) close();
            energy = 0;
            note = -1;
            memset(band, 0, sizeof(band));
            memset(wave, 0, sizeof(wave));
            return;
        }
        endpoint();
        if (!cap && !open()) return;
        bool any = false;
        for (int packet = 0; packet < 48; ++packet) {
            BYTE *data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            auto hr = cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(hr)) {
                close();
                break;
            }
            if (!frames) break;
            for (U j = frames > 1024 ? frames - 1024 : 0; j < frames; j++) {
                float s = 0;
                if (data && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                    BYTE *b = data + j * stride;
                    s = sample(b);
                    if (channels > 1) s = (s + sample(b + bytes)) * .5f;
                }
                buf[head] = s;
                head = (head + 1) & 1023;
            }
            cap->ReleaseBuffer(frames);
            any = true;
        }
        if (any)
            fft();
        else {
            energy *= .65f;
            for (auto &b : band)
                b *= .65f;
            for (auto &a : wave)
                a *= .65f;
        }
    }
} sound;
