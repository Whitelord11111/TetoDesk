#pragma once
#include "Visual.hpp"
#include <unordered_set>

enum Action {
    A_HIDE = 1,
    A_EXIT,
    A_ENABLE,
    A_PAUSE,
    A_APPLY,
    A_STEP_BACK,
    A_STEP,
    A_FULL,
    A_STOP,
    A_IMPORT,
    A_WALL,
    A_DOCK,
    A_ISLAND,
    A_BAR,
    A_PIXEL,
    A_OVER,
    A_COLLAPSE,
    A_HOVER,
    A_ZOOM,
    A_SNAP,
    A_OPEN_START,
    A_TRASH,
    A_ADD,
    A_REMOVE,
    A_AUTO,
    A_SPLASH,
    A_WELCOME,
    A_REBOOT_PREVIEW,
    A_REBOOT,
    A_LOCK,
    A_LOCK_SETTINGS,
    A_CITY,
    A_ECO,
    A_AUDIO,
    A_STYLE,
    A_PLAY,
    A_PREV,
    A_NEXT,
    A_SHUF,
    A_REPEAT,
    A_MUTE,
    A_FOCUS,
    A_RESET_TIME,
    A_NEW_TASK,
    A_CLEAR_TASK,
    A_VISPREV,
    A_VISNEXT,
    A_GLOBE,
    A_WE_PAUSE,
    A_WE_PLAY,
    A_OPEN,
    A_LIST,
    A_FOCUS_LEN,
    A_SCALE,
    A_FPS,
    A_MUSIC_WALL,
    A_LOCK_FILE,
    A_ISPIN,
    A_LOCKNOW,
    A_SCREENSHOT,
    A_POSITION,
    A_RESET,
    A_TO_TRAY,
    A_AUTOHIDE,
    A_STARTLINK,
    A_HIDETASKBAR,
    A_LIKE,
    A_OPEN_FAVORITES,
    A_EXPORT_PLAYLIST,
    A_SPOTIFY,
    A_LYRICS,
    A_OSD,
    A_CLIP_CLEAR,
    A_ZEN,
    A_FOCUS_AUTOPAUSE,
    A_DOCK_TOP,
    A_SHOW_DESKTOP,
    A_SYSTRAY,
    A_SYSTRAY_BAR,
    A_WPE_PASS,
    A_WPE_IMPORT,
    A_UPDATE_CHECK,
    A_UPDATE_NOW,
    A_UPDATE_LATER,
    A_UPDATE_MUTE,
    A_UPDATE_AUTO,
    A_UPDATE_WEB,
    A_EARLY, A_SCREEN, A_LANG, A_THEME,
    A_TAB = 100,
    A_SELECT = 120,
    A_EFFECT = 130,
    A_COLOR = 140,
    A_MODE = 150,
    A_WIDGET = 170,
    A_PIN = 190,
    A_UNPIN = 210,
    A_ITAB = 230,
    A_TODO = 240,
    A_SPEED = 260,
    A_BRIGHT,
    A_DETAIL,
    A_GAIN,
    A_OPACITY,
    A_SEEK,
    A_VOLUME,
    A_TAPE,
    A_SIGNAL = 300,
    A_RUN = 320,
    A_OVERFLOW = 360,
    A_CLIP_COPY = 380,
    A_TRAY_NATIVE = 400,
    A_TRAY_SETTINGS,
    A_TRAY_ITEM = 420,
    A_TRAY_CTX_OPEN = 460,
    A_TRAY_CTX_NATIVE,
    A_TRAY_CTX_CLOSE,
    A_TRAY_CTX_KILL,
    A_TRAY_CTX_TETO_PAUSE,
    A_TRAY_CTX_TETO_ZEN,
    A_TRAY_CTX_TETO_EXIT,
    A_PEEK_NEW = 472,
    A_PEEK_PIN = 473,
    A_PEEK_WIN = 480,
    A_PEEK_CLOSE = 500,
    A_DAY = 560, A_MONTH_BACK = 592, A_MONTH_NEXT, A_TODAY,
    A_DELETE_TASK = 600, A_REPEAT_TASK = 610, A_TASK_PAGE = 620, A_NEW_DAILY,
    A_GRID, A_FLOAT, A_MIXER, A_NETWORK, A_APP_MIX, A_RECOVER, A_SAFE, A_COMMANDS, A_OVERLAYS, A_SWITCH_KBD, A_ALIGN_WIDGETS,
    A_REMOVE_WALLPAPER,
    A_LIBRARY, A_LIBRARY_BACK, A_LIBRARY_NEXT,
    A_LIBRARY_ITEM = 700, // Eight reusable cards. Item IDs never depend on library length.
    // Notes widget copy & full expand actions (free block 760..779).
    A_COPY_TASK = 760,     // 760..767
    A_EXPAND_TASK = 770,   // 770..777
    A_COLLAPSE_TASK = 778,
    // Music wallpaper overlay layout editor (explicit free block below A_MARK, outside A_SPEED..A_OPACITY).
    A_MUSIC_EDIT = 780,
    A_MUSIC_SIZE = 781,
    A_MUSIC_OPACITY = 782,
    A_MUSIC_MOCKUP = 783,
    A_MUSIC_CENTER = 784,
    A_MUSIC_DESK_MOVE = 785,
    A_MUSIC_RESET = 786,
    A_MUSIC_CANCEL = 787,
    A_MUSIC_DONE = 788,
    A_MUSIC_ALIGN = 790, // 790..798 (3x3 position grid)
    // Calendar animated day-notes drawer (free block 800..849).
    A_CAL_BACK = 800,
    A_CAL_ADD = 801,
    A_CAL_PAGE = 802,
    A_CAL_NOTE_BACK = 803,
    A_CAL_EXPAND = 810, // 810..817
    A_CAL_COPY = 820,   // 820..827
    A_CAL_EDIT = 830,   // 830..837
    A_CAL_DEL = 840,    // 840..847
    // Resizable Dock controls (850..859) & Custom Dock Overflow HUD (860..979).
    A_DOCK_SIZE = 850,
    A_DOCK_SIZE_85 = 851,
    A_DOCK_SIZE_100 = 852,
    A_DOCK_SIZE_120 = 853,
    A_OV_APP = 860,     // 860..919 (up to 60 overflow apps)
    A_OV_CLOSE = 920,   // 920..979 (hover close button per overflow app)
    A_MARK = 1000 // A_MARK + position in seconds, independent of sort order
};

bool sliderId(int id) {
    return (id >= A_SPEED && id <= A_VOLUME) || id == A_MUSIC_SIZE || id == A_MUSIC_OPACITY || id == A_DOCK_SIZE;
}

struct LoadMeter {
    int cpu = 0, mem = 0;
    float ours = 0, priv = 0, total = 0;
    LL idle = 0, sum = 0;
    void read() {
        diagnostics::Scope trace(diagnostics::Phase::SystemPoll);
        FILETIME i, k, u;
        auto l = [](FILETIME f) { return (LL(f.dwHighDateTime) << 32) + f.dwLowDateTime; };
        bool measuredCpu = false;
        if (GetSystemTimes(&i, &k, &u)) {
            LL a = l(i), b = l(k) + l(u);
            if (sum && b > sum) {
                cpu = clamp(100 - int(100 * (a - idle) / (b - sum)), 0, 100);
                measuredCpu = true;
            }
            idle = a;
            sum = b;
        }
        MEMORYSTATUSEX m{};
        m.dwLength = sizeof(m);
        GlobalMemoryStatusEx(&m);
        mem = m.dwMemoryLoad;
        total = m.ullTotalPhys / 1073741824.f;
        PROCESS_MEMORY_COUNTERS_EX c{};
        c.cb = sizeof(c);
        GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&c, c.cb);
        ours = c.WorkingSetSize / 1048576.f;
        priv = c.PrivateUsage / 1048576.f;
        if (measuredCpu && motion.histCount <= 1) motion.histInit = false;
        motion.pushTelemetry(cpu, mem, ours, priv, sound.level);
        if (motion.instant || measuredCpu && motion.histCount <= 1) {
            motion.dispCpu = float(cpu);
            motion.dispMem = float(mem);
            motion.dispOurs = ours;
            motion.dispPriv = priv;
            motion.dispVol = float(sound.level);
        }
    }
} load;

Ticks focusEnd = 0;
int remaining = 0;
bool lit = true;
float shake = -12;
bool pinnedIsland = false;

wstring hourStr(SYSTEMTIME t);
wstring hklLangName(HKL hkl) {
    LANGID lang = LOWORD(reinterpret_cast<uintptr_t>(hkl));
    wchar_t buf[16]{};
    if (GetLocaleInfoW(MAKELCID(lang, SORT_DEFAULT), LOCALE_SISO639LANGNAME, buf, 16) > 0) {
        for (wchar_t *q = buf; *q; ++q) *q = towupper(*q);
        return buf;
    }
    return L"??";
}
wstring keyboardLang() {
    HWND fg = GetForegroundWindow();
    DWORD tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    return hklLangName(GetKeyboardLayout(tid));
}
int focusLeft() {
    return focusEnd ? int((max(focusEnd, now()) - now() + 999) / 1000) : remaining ? remaining : p.focus * 60;
}
float fraction() {
    return song.duration > 0 ? float(song.elapsed() / song.duration) : 0.f;
}
wstring currentTitle() {
    return song.hasTrackMeta ? song.title : tr(L"Нет воспроизведения", L"Nothing playing");
}
wstring currentBy() {
    return !song.connected ? tr(L"Запустите плеер в Windows", L"Open a media player") : song.artist.empty() ? song.source : song.artist;
}
wstring baseName(wstring path) {
    auto s = path.find_last_of(L"\\/");
    if (s != wstring::npos) path.erase(0, s + 1);
    auto dot = path.find_last_of(L'.');
    if (dot != wstring::npos) path.resize(dot);
    return path;
}
#include "Agenda.hpp"
#include "MixMemory.hpp"
#include "Taskbar.hpp"
#include "SysTray.hpp"

void defaults() {
    wchar_t windows[MAX_PATH]{};
    UINT winLen = GetWindowsDirectoryW(windows, MAX_PATH);
    wstring root = (winLen > 0 && winLen < MAX_PATH) ? wstring(windows, winLen) : L"C:\\Windows";
    p.pins = {root + L"\\explorer.exe", root + L"\\System32\\notepad.exe", root + L"\\System32\\calc.exe"};
    if (PathFileExistsW((root + L"\\System32\\mspaint.exe").c_str()))
        p.pins.push_back(root + L"\\System32\\mspaint.exe");
    wchar_t a[MAX_PATH];
    for (int dir : {CSIDL_PROGRAM_FILES, CSIDL_PROGRAM_FILESX86, CSIDL_LOCAL_APPDATA}) {
        if (FAILED(SHGetFolderPathW(nullptr, dir, nullptr, 0, a))) continue;
        for (auto q : {L"\\Google\\Chrome\\Application\\chrome.exe", L"\\Mozilla Firefox\\firefox.exe",
                       L"\\Microsoft\\Edge\\Application\\msedge.exe", L"\\Steam\\steam.exe",
                       L"\\Spotify\\Spotify.exe"}) {
            wstring path = wstring(a) + q;
            if (PathFileExistsW(path.c_str()) && p.pins.size() < 8 &&
                std::find(p.pins.begin(), p.pins.end(), path) == p.pins.end())
                p.pins.push_back(path);
        }
    }
}
const wchar_t *autoKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
wstring startFile() {
    wchar_t dir[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, dir))) return {};
    return wstring(dir) + L"\\Teto Desk.lnk";
}
bool startLink(bool toggle = false) {
    auto path = startFile();
    if (path.empty()) return false;
    Ref<IShellLinkW> link;
    Ref<IPersistFile> file;
    if (FAILED(
            CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, link.out())) ||
        FAILED(link->QueryInterface(IID_IPersistFile, file.out())))
        return false;
    if (PathFileExistsW(path.c_str())) {
        wchar_t target[2048]{};
        bool same = SUCCEEDED(file->Load(path.c_str(), STGM_READ)) &&
                    SUCCEEDED(link->GetPath(target, 2048, nullptr, SLGP_RAWPATH)) &&
                    !_wcsicmp(target, exe.c_str());
        if (!toggle) return same;
        if (!same) {
            notify(tr(L"Ярлык с таким именем уже существует", L"Another shortcut has this name"));
            return false;
        }
        if (DeleteFileW(path.c_str())) {
            notify(tr(L"Ярлык убран из меню «Пуск»", L"Removed from Start"));
            return false;
        }
        notify(tr(L"Не удалось удалить ярлык", L"Could not remove shortcut"));
        return true;
    } else if (toggle) {
        link->SetPath(exe.c_str());
        link->SetIconLocation(exe.c_str(), 0);
        link->SetDescription(L"Teto Desk");
        if (SUCCEEDED(file->Save(path.c_str(), TRUE))) {
            notify(tr(L"Teto Desk добавлен в меню «Пуск»", L"TetoDesk added to Start"));
            return true;
        }
        notify(tr(L"Не удалось сохранить ярлык", L"Could not save shortcut"));
    }
    return false;
}
bool linked = false;
#include "Login.hpp"
struct Weather {
    wstring city, temp = L"—", brief = tr(L"Указать город", L"Set city");
    int code = -1;
};
Weather weather;
Ticks weatherDue = 0;
std::atomic<bool> fetching{false};
std::mutex weatherMtx;
HANDLE weatherThread = nullptr;
std::atomic<bool> weatherCancel{false};

string httpText(const wchar_t *host, const wstring &path) {
    if (weatherCancel.load()) return {};
    struct HttpHandle {
        HINTERNET value;
        ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
    };
    string text;
    HttpHandle session{WinHttpOpen(L"TetoDesk/2.4.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 3000, 4000, 4000, 5000)) return {};
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!WinHttpSetOption(session.value, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir))) return {};
    HttpHandle connection{WinHttpConnect(session.value, host, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value || weatherCancel.load()) return {};
    HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    HINTERNET req = request.value;
    if (!req || weatherCancel.load()) return {};
    if (WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) && !weatherCancel.load() &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, n = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                            &status, &n, nullptr);
        if (status == 200) {
            char a[4096];
            bool readOk = true;
            while (!weatherCancel.load()) {
                DWORD got = 0;
                if (!WinHttpReadData(req, a, sizeof(a), &got)) {
                    readOk = false;
                    break;
                }
                if (got == 0) break;
                if (text.size() + got > 131072) {
                    readOk = false;
                    break;
                }
                text.append(a, got);
            }
            if (!readOk) text.clear();
        }
    }
    return weatherCancel.load() ? string{} : text;
}
string field(const string &s, const string &key, size_t start = 0) {
    auto ix = s.find("\"" + key + "\"", start);
    if (ix == string::npos) return {};
    ix = s.find(':', ix);
    if (ix == string::npos) return {};
    ix = s.find_first_not_of(" \r\n\t", ix + 1);
    if (ix == string::npos) return {};
    auto end = s.find_first_not_of("-.0123456789", ix);
    return s.substr(ix, end - ix);
}
void stopWeather() {
    weatherCancel.store(true);
    HANDLE th = nullptr;
    {
        std::lock_guard<std::mutex> lk(weatherMtx);
        th = std::exchange(weatherThread, nullptr);
    }
    if (th) {
        WaitForSingleObject(th, INFINITE);
        CloseHandle(th);
    }
    fetching.store(false);
}
void askWeather() {
    if (fetching.load() || p.city.empty() || testing || now() < weatherDue ||
        weatherCancel.load() || closing)
        return;
    HANDLE prev = nullptr;
    {
        std::lock_guard<std::mutex> lk(weatherMtx);
        if (weatherCancel.load() || closing) return;
        prev = std::exchange(weatherThread, nullptr);
    }
    if (prev) {
        WaitForSingleObject(prev, INFINITE);
        CloseHandle(prev);
    }
    auto payload = std::make_unique<Weather>(Weather{p.city});
    std::lock_guard<std::mutex> lk(weatherMtx);
    if (weatherCancel.load() || closing || fetching.exchange(true)) return;
    weather.brief = tr(L"Обновление…", L"Updating…");
    auto h = CreateThread(
        nullptr, 0,
        [](void *raw) -> DWORD {
            unique_ptr<Weather> m((Weather *)raw);
            wstring city;
            for (unsigned char a : utf8(m->city))
                city += fmt(L"%%%02X", int(a));
            auto geo =
                httpText(L"geocoding-api.open-meteo.com", tr(L"/v1/search?count=1&language=ru&name=", L"/v1/search?count=1&language=en&name=") + city);
            if (weatherCancel.load() || closing) {
                fetching.store(false);
                return 0;
            }
            auto lat = field(geo, "latitude"), lon = field(geo, "longitude");
            m->brief = geo.empty() ? tr(L"Нет связи", L"Offline") : tr(L"Город не найден", L"City not found");
            if (!lat.empty() && !lon.empty() && !weatherCancel.load() && !closing) {
                string j =
                    httpText(L"api.open-meteo.com", L"/v1/forecast?latitude=" + utf16(lat) + L"&longitude=" +
                                                        utf16(lon) + L"&current=temperature_2m,weather_code");
                size_t start = j.find("\"current\"");
                auto temp = field(j, "temperature_2m", start), code = field(j, "weather_code", start);
                m->brief = tr(L"Нет данных", L"No data");
                if (!temp.empty() && !code.empty()) {
                    m->temp = num(lround(atof(temp.c_str()))) + L"°";
                    int k = m->code = atoi(code.c_str());
                    m->brief = k == 0                                       ? tr(L"Ясно", L"Clear")
                               : k <= 2                                     ? tr(L"Малооблачно", L"Partly cloudy")
                               : k == 3                                     ? tr(L"Пасмурно", L"Cloudy")
                               : k <= 48                                    ? tr(L"Туман", L"Fog")
                               : (k >= 71 && k <= 77) || k == 85 || k == 86 ? tr(L"Снег", L"Snow")
                               : k >= 95                                    ? tr(L"Гроза", L"Thunderstorm")
                                                                            : tr(L"Дождь", L"Rain");
                }
            }
            if (!weatherCancel.load() && !closing && mainWnd &&
                PostMessageW(mainWnd, wmWeather, 0, (LPARAM)m.get())) {
                m.release();
            } else {
                fetching.store(false);
            }
            return 0;
        },
        payload.get(), 0, nullptr);
    if (h) {
        payload.release();
        weatherThread = h;
    } else {
        fetching.store(false);
    }
}

void seekbar(C &c, int id, float x, float y, float w, float progress, bool wave = false) {
    c.hit(id, x - 4, y - 10, w + 8, 22);
    float hv = c.hoverT(id);
    float clamped = clamp(progress, 0.f, 1.f);
    c.box(x, y - 2, w, 4, 2, 0x22ffffff);
    float limit = w * clamped;
    if (wave && song.playing && !paused && limit > 3) {
        PointF pts[90];
        for (int j = 0; j < 90; j++) {
            float dx = j * limit / 89;
            pts[j] = PointF(x + dx, y + sinf(dx * .17f - phase() * 6) * (1.4f + sound.energy * 2.8f));
        }
        pathLine(c, pts, 90, ac, 2.2f);
    } else if (limit > 0.5f)
        c.box(x, y - 2, limit, 4, 2, ac);
    float r = 4.2f + hv * 2.0f;
    c.circle(x + limit, y, r, fg, 0x660f0f10, 1.2f);
}

void miniBtn(C &c, int id, float x, float y, wchar_t icon, bool on = false, int size = 15) {
    c.hit(id, x - 16, y - 16, 32, 32);
    float hv = c.hoverT(id);
    float pr = c.pressT(id);
    auto st = c.g.Save();
    if (pr > 0.002f) {
        float sc = 1.f - 0.04f * pr;
        c.g.TranslateTransform(x, y);
        c.g.ScaleTransform(sc, sc);
        c.g.TranslateTransform(-x, -y);
    }
    if (hv > 0.01f || on) {
        U bg = on ? mix(0x20ffffff, 0x30ffffff, hv) : op(fg, int(20 * hv));
        c.box(x - 16, y - 16, 32, 32, 8, bg, on ? edgeHi : 0);
    }
    U col = on ? ac : mix(muted, fg, hv);
    c.ic(icon, x, y, float(size), col);
    c.g.Restore(st);
}

void likeButton(C &c, float x, float y) {
    if (c.b) c.b->mediaFrame = trackGeneration.load();
    bool enabled = music::ui.ready && song.hasTrackMeta && song.connected;
    bool liked = enabled && music::ui.index.liked(song);
    if (enabled) c.hit(A_LIKE, x - 16, y - 16, 32, 32);
    float hv = enabled ? c.hoverT(A_LIKE) : 0;
    if (hv > .01f) c.circle(x, y, 16, op(fg, int(24 * hv)));
    float scale = enabled ? motion.likePulse * (1.f - .06f * c.pressT(A_LIKE)) : 1.f;
    c.ic(liked ? 0xeb52 : 0xeb51, x, y, 18 * scale,
         !enabled ? dim : liked ? accents[0] : mix(muted, fg, hv));
}

void bookmarkTicks(C &c, float x, float y, float width) {
    if (!song.hasTrackMeta || song.duration <= 0 || !music::ui.ready) return;
    auto &marks = music::ui.index.marks(song.key);
    float px = float(width / song.duration);
    int hovered = -1;
    // Divide crowded hit areas at their midpoint so the nearest mark wins.
    for (size_t i = 0; i < marks.size(); ++i) {
        int sec = marks[i];
        if (sec > song.duration) break;
        float cx = x + px * sec;
        float l = i ? min(6.f, (sec - marks[i - 1]) * px * .5f) : 6.f;
        float r = i + 1 < marks.size() ? min(6.f, (marks[i + 1] - sec) * px * .5f) : 6.f;
        bool hot = c.hit(A_MARK + sec, cx - l, y - 12.f, l + r, 24);
        if (hot) hovered = sec;
        float h = hot ? 10.f : 8.f;
        c.box(cx - 2, y - h - 1, 4, 2 * h + 2, 2, 0xdb0f0f10);
        c.box(cx - 1, y - h, 2, 2 * h, 1, accents[0]);
    }
    if (hovered < 0) return;
    float tw = hovered < 6000 ? 56.f : 72.f;
    float tx = clamp(x + px * hovered - tw / 2, x - 4, x + width + 4 - tw);
    c.box(tx, y - 36, tw, 22, 8, bgSidebar, edgeHi);
    c.mono(fmt(L"%02d:%02d", hovered / 60, hovered % 60), tx, y - 36, tw, 22, 11, fg, 1);
}

void waveSeekbar(C &c, int id, float x, float y, float w, float progress, float waveAmp) {
    c.hit(id, x - 4, y - 12, w + 8, 24);
    float hv = c.hoverT(id);
    float clamped = clamp(progress, 0.f, 1.f);
    float limit = w * clamped;
    // Quiet unplayed track to the right of playhead
    if (w - limit > 1.f) c.box(x + limit, y - 1.5f, w - limit, 3.f, 1.5f, 0x28ffffff);
    if (limit > 1.f) {
        if (waveAmp > 0.02f && limit > 4.f) {
            constexpr int N = 96;
            PointF pts[N];
            float amp = (3.4f + sound.energy * 2.2f) * waveAmp;
            float ph = phase() * 5.2f;
            for (int j = 0; j < N; j++) {
                float dx = j * limit / float(N - 1);
                float env = clamp(min(dx, limit - dx) / 10.f, 0.f, 1.f);
                pts[j] = PointF(x + dx, y + sinf(dx * .21f - ph) * amp * env);
            }
            pathLine(c, pts, N, op(ac, 64), 6.5f);
            pathLine(c, pts, N, ac, 2.8f);
        } else {
            c.box(x, y - 3.f, limit, 6.f, 3.f, op(ac, 48));
            c.box(x, y - 1.6f, limit, 3.2f, 1.6f, ac);
        }
    }
    float r = 4.6f + hv * 1.8f;
    c.radialGlow(x + limit, y, r * 2.4f, op(ac, 110));
    c.circle(x + limit, y, r, mix(ac, fg, 0.35f + 0.4f * hv));
    if (id == A_SEEK) bookmarkTicks(c, x, y, w);
}

void minimalTransport(C &c, float x, float y, float spacing, bool all = false) {
    auto haloBtn = [&](int id, float bx, float by, wchar_t icon, float iconSz, bool active = false,
                       float hitR = 18.f) {
        c.hit(id, bx - hitR, by - hitR, hitR * 2, hitR * 2);
        float hv = c.hoverT(id);
        float pr = c.pressT(id);
        auto st = c.g.Save();
        if (pr > 0.002f) {
            float sc = 1.f - 0.06f * pr;
            c.g.TranslateTransform(bx, by);
            c.g.ScaleTransform(sc, sc);
            c.g.TranslateTransform(-bx, -by);
        }
        if (hv > 0.01f) {
            c.radialGlow(bx, by, hitR * 1.15f, op(fg, int(52 * hv)));
            c.circle(bx, by, hitR * 0.92f, op(fg, int(18 * hv)), op(fg, int(26 * hv)), 1.f);
        }
        U col = active ? ac : mix(0xc8ffffff, 0xffffffff, hv);
        c.ic(icon, bx, by, iconSz, col);
        c.g.Restore(st);
    };
    if (all) haloBtn(A_SHUF, x - spacing * 2, y, 0xe8b1, 14.f, song.shuffle, 16.f);
    haloBtn(A_PREV, x - spacing, y, 0xe892, 16.f, false, 18.f);
    haloBtn(A_PLAY, x, y, song.playing ? 0xe769 : 0xe768, 22.f, false, 23.f);
    haloBtn(A_NEXT, x + spacing, y, 0xe893, 16.f, false, 18.f);
    if (all) haloBtn(A_REPEAT, x + spacing * 2, y, song.repeat == 1 ? 0xe8ed : 0xe8ee, 14.f, song.repeat > 0, 16.f);
}

void transport(C &c, float x, float y, float spacing, bool all = false) {
    if (all) miniBtn(c, A_SHUF, x - spacing * 2, y, 0xe8b1, song.shuffle);
    miniBtn(c, A_PREV, x - spacing, y, 0xe892);
    miniBtn(c, A_NEXT, x + spacing, y, 0xe893);
    c.hit(A_PLAY, x - 18, y - 18, 36, 36);
    float hv = c.hoverT(A_PLAY);
    float pr = c.pressT(A_PLAY);
    float r = 18.f * (1.f - 0.04f * pr);
    c.circle(x, y, r, mix(fg, 0xffffffff, hv));
    c.ic(song.playing ? 0xe769 : 0xe768, x + (song.playing ? 0.f : 1.f), y, 15, ink);
    if (all) miniBtn(c, A_REPEAT, x + spacing * 2, y, song.repeat == 1 ? 0xe8ed : 0xe8ee, song.repeat > 0);
}

#include "Lyrics.hpp"
#include "IslandLive.hpp"
