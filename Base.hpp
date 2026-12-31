#pragma once
#define WINVER 0x0A00

#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <gdiplus.h>

#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commdlg.h>
#include <roapi.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <psapi.h>
#include <winhttp.h>
#include <tlhelp32.h>
#include <wincodec.h>
#include <cstdio>
#include <string>
#include <vector>
#include <array>
#include <memory>
#include <algorithm>
#include <cmath>
#include <complex>
#include <atomic>
#include <cstdint>
#include <ctime>
#include <utility>

using namespace Gdiplus;
using std::clamp;
using std::max;
using std::min;
using std::move;
using std::string;
using std::unique_ptr;
using std::vector;
using std::wstring;
using U = unsigned;
using LL = long long;
using Ticks = ULONGLONG;

constexpr float PI = 3.1415926536f, TAU = 2 * PI;
// Strict 4px / 8px studio grid: 240 sidebar + 28 pad + 824 content + 28 pad = 1120x720.
constexpr int DW = 1120, DH = 720, COUNT = 10;
constexpr const wchar_t *APP_VERSION = L"2.4.1";
#include "Diagnostics.hpp"

enum Kind {
    CLOCK,
    MUSIC,
    FACE,
    SYSTEMINFO,
    WEATHER,
    WORLD,
    CALENDAR,
    GLOBE,
    FOCUS,
    NOTES,
    DOCK,
    ISLAND,
    BARL,
    BARR,
    WALL,
    FX,
    NWIN,
    STUDIO,
    SHOW
};

#include "Motion.hpp"

constexpr int wmTray = WM_APP + 10, wmOpen = WM_APP + 11, wmMedia = WM_APP + 12, wmWeather = WM_APP + 13,
              wmLock = WM_APP + 14, wmLyrics = WM_APP + 25, wmSysTray = WM_APP + 26,
              wmVideoReady = WM_APP + 27, wmVideoConverted = wmVideoReady, wmUpdate = WM_APP + 30;

inline std::atomic<bool> english{false};
inline const wchar_t *tr(const wchar_t *ru, const wchar_t *en) { return english.load(std::memory_order_relaxed) ? en : ru; }
struct Labels {
    const wchar_t *ru[12], *en[12];
    const wchar_t *operator[](int i) const { return tr(ru[i],en[i]); }
};
inline constexpr Labels names{{L"Часы", L"Сейчас играет", L"Визуализатор", L"Система", L"Погода",
                          L"Мир",  L"Календарь",     L"Снежный шар",  L"Фокус",   L"Задачи"},
    {L"Clock", L"Now playing", L"Visualizer", L"System", L"Weather", L"World clock", L"Calendar", L"Snow globe", L"Focus", L"Tasks"}};
constexpr int BUILTIN_BG = 6, CUSTOM_BG = BUILTIN_BG, BG_SLOTS = BUILTIN_BG + 1;
inline constexpr const wchar_t *sceneKeys[BG_SLOTS] = {
    L"protocol-04", L"scarlet-horizon", L"night-signal", L"machine-love", L"teto-thinking", L"muse-dash", L"custom"
};
inline constexpr Labels tit{{L"Протокол 04", L"Алый горизонт", L"Ночной сигнал", L"Machine Love", L"Teto Thinking", L"Muse Dash"},
    {L"Protocol 04", L"Scarlet Horizon", L"Night Signal", L"Machine Love", L"Teto Thinking", L"Muse Dash"}};
inline constexpr Labels scene{{L"Резонанс", L"Сверхсвет", L"Сатурн", L"Кристалл",    L"Сияние",         L"Шёлк",
                          L"Спектр",   L"Искры",     L"Пульс",  L"Осциллограф", L"Двойная спираль"},
    {L"Resonance", L"Hyperlight", L"Saturn", L"Crystal", L"Aurora", L"Silk", L"Spectrum", L"Sparks", L"Pulse", L"Oscilloscope", L"Double Helix"}};
const wchar_t *files[] = {L"Nocturne.png", L"Dawn.png", L"Polar.png", L"MachineLove.png", L"TetoThinking.png", L"MuseDash.png"};
inline constexpr Labels modes{{L"Без эффекта", L"Лепестки", L"Снег", L"Волны", L"Сияние", L"Музыка", L"Ленты"},
    {L"None", L"Petals", L"Snow", L"Waves", L"Aurora", L"Music", L"Ribbons"}};
inline constexpr Labels pages{{L"Моя студия", L"Живые обои",        L"Виджеты",  L"Док и остров",
                          L"Музыка",     L"Вход и перезапуск", L"Настройки"},
    {L"My studio", L"Live wallpapers", L"Widgets", L"Dock & island", L"Music", L"Login & restart", L"Settings"}};

// Neutral Graphite studio ramp (zero purple/plum tint, adapted from unslop tokens).
constexpr U bgSidebar = 0xff0f0f10;
constexpr U ink = 0xff141415;       // Page background
constexpr U panel = 0xff19191b;     // Card surface
constexpr U surfRaised = 0xff232325;    // Active row / secondary button / input
constexpr U surfRaisedHi = 0xff2c2c30;  // Hovered raised surface
constexpr U fg = 0xffededed;        // Primary text
constexpr U muted = 0xffa1a1a6;     // Secondary text
constexpr U dim = 0xff7e7e86;       // Muted text & icons
constexpr U edge = 0x14ffffff;      // 8% neutral hairline
constexpr U edgeHi = 0x24ffffff;    // 14% hovered hairline
constexpr U specular = 0x1fffffff;  // 12% top-edge inset highlight
constexpr U positive = 0xff4cc38a;  // Semantic positive
constexpr U negative = 0xffe5484d;  // Semantic negative
constexpr U peach = 0xffd4d4d8;     // Neutral warm silver for secondary chart/visualizer series

// Runtime OS detection via unshimmed RtlGetVersion (supports Win10 1903-22H2 and Win11 21H2-26H2).
struct WinVersionInfo {
    DWORD major = 10, minor = 0, build = 19041;
    bool initialized = false;
};
inline WinVersionInfo gWinVer;

inline const WinVersionInfo &winVersion() {
    if (!gWinVer.initialized) {
        gWinVer.initialized = true;
        if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
            using RtlGetVersionFn = LONG(WINAPI *)(OSVERSIONINFOW *);
            if (auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"))) {
                OSVERSIONINFOW vi{};
                vi.dwOSVersionInfoSize = sizeof(vi);
                if (fn(&vi) == 0 && vi.dwMajorVersion > 0) {
                    gWinVer.major = vi.dwMajorVersion;
                    gWinVer.minor = vi.dwMinorVersion;
                    gWinVer.build = vi.dwBuildNumber;
                }
            }
        }
    }
    return gWinVer;
}
inline DWORD winBuild() { return winVersion().build; }
inline bool isWin11() {
    const auto &v = winVersion();
    return v.major > 10 || (v.major == 10 && v.build >= 22000);
}
inline bool isWin10() {
    const auto &v = winVersion();
    return v.major == 10 && v.build < 22000;
}
inline void applyDarkFrame(HWND h, bool rounded = true, bool light=false) {
    if (!h) return;
    DWORD dark = light?0:1;
    // DWMWA_USE_IMMERSIVE_DARK_MODE: 20 on Win10 2004+ / Win11; 19 on Win10 1903/1909.
    if (FAILED(DwmSetWindowAttribute(h, 20, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(h, 19, &dark, sizeof(dark));
    }
    // DWMWA_WINDOW_CORNER_PREFERENCE (33) is Windows 11+ only (build >= 22000).
    if (rounded && isWin11()) {
        DWORD rounding = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(h, 33, &rounding, sizeof(rounding));
    }
}

// Runtime-resolved GDI+ font families: Win11 uses Segoe UI Variable / Cascadia Mono / Segoe Fluent Icons;
// Win10 (1903-22H2) gracefully falls back to Segoe UI / Segoe UI Semibold / Consolas / Segoe MDL2 Assets.
inline const wchar_t *FONT_UI = L"Segoe UI";
inline const wchar_t *FONT_UI_MED = L"Segoe UI Semibold";
inline const wchar_t *FONT_DISP = L"Segoe UI";
inline const wchar_t *FONT_DISP_MED = L"Segoe UI Semibold";
inline const wchar_t *FONT_MONO = L"Consolas";
inline const wchar_t *FONT_ICON = L"Segoe MDL2 Assets";
inline bool hasFluentIcons = false;
inline std::atomic<bool> fontsInitialized{false};
inline SRWLOCK gFontInitLock = SRWLOCK_INIT;

inline void initFonts() {
    if (fontsInitialized.load(std::memory_order_acquire)) return;
    AcquireSRWLockExclusive(&gFontInitLock);
    if (!fontsInitialized.load(std::memory_order_relaxed)) {
        InstalledFontCollection ifc;
        int count = ifc.GetFamilyCount();
        if (ifc.GetLastStatus() == Ok && count > 0) {
            vector<FontFamily> families(static_cast<size_t>(count));
            int found = 0;
            if (ifc.GetFamilies(count, families.data(), &found) == Ok && found > 0) {
                vector<wstring> installed;
                installed.reserve(size_t(found));
                wchar_t buf[LF_FACESIZE]{};
                for (int i = 0; i < found; ++i) {
                    buf[0] = 0;
                    if (families[i].GetFamilyName(buf) == Ok && buf[0]) installed.emplace_back(buf);
                }
                auto hasFam = [&](const wchar_t *name) -> bool {
                    for (const auto &s : installed)
                        if (_wcsicmp(s.c_str(), name) == 0) return true;
                    return false;
                };
                bool hasSemibold = hasFam(L"Segoe UI Semibold");
                FONT_UI = hasFam(L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
                FONT_UI_MED = hasFam(L"Segoe UI Variable Text Semibold")
                                  ? L"Segoe UI Variable Text Semibold"
                                  : (hasSemibold ? L"Segoe UI Semibold" : L"Segoe UI");
                FONT_DISP = hasFam(L"Segoe UI Variable Display") ? L"Segoe UI Variable Display" : L"Segoe UI";
                FONT_DISP_MED = hasFam(L"Segoe UI Variable Display Semib")
                                    ? L"Segoe UI Variable Display Semib"
                                    : (hasSemibold ? L"Segoe UI Semibold" : L"Segoe UI");
                FONT_MONO = hasFam(L"Cascadia Mono") ? L"Cascadia Mono" : L"Consolas";
                hasFluentIcons = hasFam(L"Segoe Fluent Icons");
                FONT_ICON = hasFluentIcons ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
                fontsInitialized.store(true, std::memory_order_release);
            }
        }
    }
    ReleaseSRWLockExclusive(&gFontInitLock);
}

inline wchar_t safeIconFor(wchar_t g, bool fluentAvailable) {
    if (fluentAvailable) return g;
    switch (g) {
    case 0xe917: return 0xe823; // Clock (missing in Segoe MDL2 Assets)
    case 0xe9c4: return 0xe753; // Rain -> Cloud (missing in Segoe MDL2 Assets)
    case 0xe9d0: return 0xe753; // Fog -> Cloud (missing in Segoe MDL2 Assets)
    case 0xeb51: return 0xe006; // Heart outline (universal Segoe MDL2 Assets)
    case 0xeb52: return 0xe00b; // Heart filled (universal Segoe MDL2 Assets)
    case 0xed1e: return 0xe7f0; // Closed caption / Lyrics (universal Segoe MDL2 Assets)
    case 0xef1f: return 0xe91b; // Media / wallpaper glyph fallback
    default: return g;
    }
}
inline wchar_t safeIcon(wchar_t g) {
    initFonts();
    return safeIconFor(g, hasFluentIcons);
}

// Restrained studio accents: Teto crimson, Soft rose, Studio ember, Moss.
const U accents[] = {0xffe53953, 0xfff06a7e, 0xffe07a5f, 0xff4cc38a};
U ac = accents[0];

U op(U c, int a) {
    return (c & 0xffffff) | (U(clamp(a, 0, 255)) << 24);
}
U mix(U a, U b, float t) {
    t = clamp(t, 0.f, 1.f);
    U x = 0;
    for (int i = 0; i < 32; i += 8)
        x |= (U(((a >> i) & 255) * (1 - t) + ((b >> i) & 255) * t) << i);
    return x;
}
U scaleAlpha(U c, float factor) {
    int a = int(((c >> 24) & 255) * clamp(factor, 0.f, 1.f));
    return (c & 0xffffff) | (U(a) << 24);
}
float fract(float f) {
    return f - floorf(f);
}
float seed(U j) {
    j ^= j >> 16;
    j *= 0x7feb352d;
    j ^= j >> 15;
    j *= 0x846ca68b;
    j ^= j >> 16;
    return (j & 65535) / 65536.f;
}
wstring fmt(const wchar_t *f, ...) {
    wchar_t b[2048]{};
    va_list va;
    va_start(va, f);
    _vsnwprintf(b, 2047, f, va);
    va_end(va);
    return b;
}
wstring num(int n) {
    return fmt(L"%d", n);
}
wstring timeStr(int sec) {
    sec = max(0, sec);
    return sec >= 3600 ? fmt(L"%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60)
                       : fmt(L"%d:%02d", sec / 60, sec % 60);
}
wstring hourStr(SYSTEMTIME t) {
    return fmt(L"%02d:%02d", t.wHour, t.wMinute);
}
wstring dateStr(SYSTEMTIME t, const wchar_t *pattern = L"ddd, d MMMM") {
    wchar_t b[128]{};
    GetDateFormatEx(tr(L"ru-RU",L"en-US"), 0, &t, pattern, b, 128, nullptr);
    return b;
}
SYSTEMTIME today() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return t;
}
Ticks now() {
    static const auto frequency = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f.QuadPart;
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return Ticks(counter.QuadPart * 1000 / frequency);
}
wstring utf16(const string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    wstring a(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), a.data(), n);
    return a;
}
string utf8(const wstring &s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    string a(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), a.data(), n, nullptr, nullptr);
    return a;
}
inline bool isGifFile(const wstring &path) {
    if (path.empty()) return false;
    return PathMatchSpecW(path.c_str(), L"*.gif") != FALSE;
}
inline bool isNativeMfVideo(const wstring &path) {
    if (path.empty()) return false;
    return PathMatchSpecW(path.c_str(), L"*.mp4;*.mov;*.wmv;*.m4v") != FALSE;
}
inline bool isVideoFile(const wstring &path) {
    if (path.empty()) return false;
    return PathMatchSpecW(path.c_str(), L"*.mp4;*.mov;*.wmv;*.mkv;*.webm;*.avi;*.m4v;*.flv;*.ts;*.ogv;*.gif") != FALSE;
}
inline bool isImageFile(const wstring &path) {
    if (path.empty()) return false;
    return PathMatchSpecW(path.c_str(), L"*.png;*.jpg;*.jpeg;*.webp;*.bmp") != FALSE;
}

HINSTANCE inst;
HWND mainWnd = nullptr, showWnd = nullptr;
HICON appIcon;
wstring exe, folder, ini, wpePath, toastText;
Ticks toastEnd = 0;
RECT area{};
int sw, sh;
float dpi = 1, uiScale = 1, ds = 1;
int page = 0, choice = 0, isTab = 0, heroHover = -1, showType = 0;
bool hotkey = false, zenHotkey = false, expanded = false, autoStart = false, paused = false, testing = false, closing = false,
     deskCovered = false, zenMode = false, focusAutoPaused = false;
Ticks showStart = 0;
float frozen = 0;
Ticks epoch = 0;

float phase() {
    return paused ? frozen : (now() - epoch) / 1000.f;
}
void notify(const wstring &s, int ms = 3200) {
    toastText = s;
    toastEnd = now() + ms;
    if (mainWnd) InvalidateRect(mainWnd, nullptr, FALSE);
}

constexpr int MUSIC_SCENES = 11;

struct MusicPlacement {
    int sizePct = 100;    // 15..100
    int opacityPct = 100; // 0..100
    int posX = 5000;      // 0..10000
    int posY = 5000;      // 0..10000
    bool isDefault() const {
        return sizePct == 100 && opacityPct == 100 && posX == 5000 && posY == 5000;
    }
    bool isFullSize() const { return sizePct >= 100; }
    void clampValues() {
        sizePct = clamp(sizePct, 15, 100);
        opacityPct = clamp(opacityPct, 0, 100);
        posX = clamp(posX, 0, 10000);
        posY = clamp(posY, 0, 10000);
    }
    bool operator==(const MusicPlacement &o) const {
        return sizePct == o.sizePct && opacityPct == o.opacityPct && posX == o.posX && posY == o.posY;
    }
    bool operator!=(const MusicPlacement &o) const { return !(*this == o); }
};

struct Pref {
    int bg = 0, effect = 0, mode = 0, accent = 0, speed = 40, intensity = 58, detail = 56, gain = 70,
        opacity = 82;
    int fps = 60, scale = 100, wall = 1, wpePass = 0, desk = 1, dock = 1, island = 1, bar = 1, pixel = 0, top = 1,
        autohide = 0, hideTaskbar = 1, eco = 1, splash = 1, hover = 1, zoom = 1, focus = 25;
    int widgets = (1 << CLOCK) | (1 << MUSIC) | (1 << FACE) | (1 << SYSTEMINFO) | (1 << GLOBE), audio = 1,
        analog = 1, signal = 0, tape = 1;
    int lyrics = 1, osd = 1;
    int dockTop = 1;
    int panelDiagnostics = 0;
    int focusAutoPause = 1, focusIdleMin = 5;
    int updateCheck = 1, light=0, language=0;
    int px[NWIN]{}, py[NWIN]{}, size[NWIN]{};
    MusicPlacement musicLayout[MUSIC_SCENES]{};
    wstring city, custom, applied, skipVersion, display;
    vector<wstring> pins, tasks;
    int done = 0, daily = 0, taskDay = 0;
    int resolveScene = 0;
    int magnet = 1, floating = 0, appMix = 1, overlays = 1;
    Pref() {
        for (int i = 0; i < NWIN; i++) {
            px[i] = py[i] = -1;
            size[i] = 100;
        }
    }
} p;

namespace musicLayout {
struct RectFloat {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
};

// Pure placement geometry for music overlays across GUI, DComp, and ULW paths.
// s = sizePct / 100, w = W * s, h = H * s,
// x = L + (W - w) * posX / 10000, y = T + (H - h) * posY / 10000.
inline RectFloat computeRect(float L, float T, float W, float H, const MusicPlacement &mp) {
    MusicPlacement c = mp;
    c.clampValues();
    float s = c.sizePct * 0.01f;
    float w = max(1.f, W * s);
    float h = max(1.f, H * s);
    float freeW = max(0.f, W - w);
    float freeH = max(0.f, H - h);
    return {L + freeW * (c.posX / 10000.f), T + freeH * (c.posY / 10000.f), w, h};
}

inline RECT toPixelRect(const RectFloat &r) {
    int x0 = int(lroundf(r.x));
    int y0 = int(lroundf(r.y));
    int w = max(1, int(lroundf(r.w)));
    int h = max(1, int(lroundf(r.h)));
    return {x0, y0, x0 + w, y0 + h};
}

// Inverse mapping from top-left (topLeftX, topLeftY) inside (L, T, W, H) back to posX/posY [0..10000].
// Preserves stored coordinates when sizePct == 100 or remaining span < 1px (never divides by zero).
inline void posFromTopLeft(float L, float T, float W, float H, float topLeftX, float topLeftY,
                           int sizePct, int &posX, int &posY) {
    int clamped = clamp(sizePct, 15, 100);
    if (clamped >= 100) return;
    float s = clamped * 0.01f;
    float freeW = W - W * s;
    float freeH = H - H * s;
    if (freeW >= 1.f)
        posX = clamp(int(lroundf(((topLeftX - L) / freeW) * 10000.f)), 0, 10000);
    if (freeH >= 1.f)
        posY = clamp(int(lroundf(((topLeftY - T) / freeH) * 10000.f)), 0, 10000);
}

inline RectFloat fitAspect(float boxX, float boxY, float boxW, float boxH, float aspectW, float aspectH) {
    float aw = max(1.f, aspectW), ah = max(1.f, aspectH);
    float scale = min(boxW / aw, boxH / ah);
    float rw = max(1.f, aw * scale);
    float rh = max(1.f, ah * scale);
    return {boxX + (boxW - rw) * 0.5f, boxY + (boxH - rh) * 0.5f, rw, rh};
}

// Strict INI integer parsing: empty or malformed text returns fallback; valid integers clamp to [lo, hi].
inline int parseStrictInt(const wstring &raw, int fallback, int lo, int hi) {
    size_t start = 0;
    while (start < raw.size() && (raw[start] == L' ' || raw[start] == L'\t')) ++start;
    size_t end = raw.size();
    while (end > start && (raw[end - 1] == L' ' || raw[end - 1] == L'\t' || raw[end - 1] == L'\r' || raw[end - 1] == L'\n')) --end;
    if (start >= end) return fallback;
    wstring s = raw.substr(start, end - start);
    errno = 0;
    wchar_t *stop = nullptr;
    long long v = wcstoll(s.c_str(), &stop, 10);
    if (stop == s.c_str() || *stop != 0) return fallback;
    if (errno == ERANGE) return v < 0 ? lo : hi;
    return int(clamp<long long>(v, lo, hi));
}

inline void writeToBatch(const Pref &cfg, wstring &outBatch) {
    auto add = [&](const wstring &k, int v) {
        outBatch += k + L"=" + num(v);
        outBatch.push_back(0);
    };
    for (int i = 0; i < MUSIC_SCENES; ++i) {
        MusicPlacement mp = cfg.musicLayout[i];
        mp.clampValues();
        wstring prefix = L"music" + num(i);
        add(prefix + L"Size", mp.sizePct);
        add(prefix + L"Opacity", mp.opacityPct);
        add(prefix + L"X", mp.posX);
        add(prefix + L"Y", mp.posY);
    }
}

inline void loadFromIni(Pref &cfg, const wstring &iniPath) {
    auto readKey = [&](const wstring &k, int defVal, int lo, int hi) {
        wchar_t buf[128]{};
        DWORD len = GetPrivateProfileStringW(L"Teto", k.c_str(), L"", buf, 128, iniPath.c_str());
        if (len == 0) return defVal;
        return parseStrictInt(wstring(buf, len), defVal, lo, hi);
    };
    for (int i = 0; i < MUSIC_SCENES; ++i) {
        MusicPlacement def{};
        wstring prefix = L"music" + num(i);
        cfg.musicLayout[i].sizePct = readKey(prefix + L"Size", def.sizePct, 15, 100);
        cfg.musicLayout[i].opacityPct = readKey(prefix + L"Opacity", def.opacityPct, 0, 100);
        cfg.musicLayout[i].posX = readKey(prefix + L"X", def.posX, 0, 10000);
        cfg.musicLayout[i].posY = readKey(prefix + L"Y", def.posY, 0, 10000);
    }
}

// Software fallback for premultiplied BGRA single-pass layer opacity (scales all 4 channels equally once).
inline void scalePremulBgraAlpha(BYTE *data, int w, int h, int stride, float opacity) {
    if (!data || w <= 0 || h <= 0) return;
    float a = clamp(opacity, 0.f, 1.f);
    if (a >= 0.999f) return;
    if (a <= 0.001f) {
        for (int y = 0; y < h; ++y) memset(data + size_t(y) * size_t(stride), 0, size_t(w) * 4);
        return;
    }
    uint32_t mul = uint32_t(lroundf(a * 256.f));
    for (int y = 0; y < h; ++y) {
        BYTE *row = data + size_t(y) * size_t(stride);
        for (int x = 0; x < w * 4; ++x)
            row[x] = BYTE((uint32_t(row[x]) * mul + 128u) >> 8);
    }
}
} // namespace musicLayout
#include "WallpaperLibrary.hpp"
#include "Displays.hpp"

wstring rd(const wstring &k, const wstring &d = L"") {
    wchar_t a[2048];
    GetPrivateProfileStringW(L"Teto", k.c_str(), d.c_str(), a, 2048, ini.c_str());
    return a;
}
wstring batch;
inline bool (*scheduleSettings)(const wstring &, const wstring &) = nullptr;
void wr(const wstring &k, const wstring &v) {
    batch += k + L"=" + v;
    batch.push_back(0);
}
int ri(const wstring &k, int d, int lo, int hi) {
    return clamp(int(GetPrivateProfileIntW(L"Teto", k.c_str(), d, ini.c_str())), lo, hi);
}
// Keep the old profile intact until Windows has written and flushed the new copy.
inline bool writeSettingsSection(const wstring &path, const wstring &batch) {
    static std::mutex writes;
    std::lock_guard<std::mutex> guard(writes);
    wstring temp = path + L".pending";
    bool ready = false;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        ready = CopyFileW(path.c_str(), temp.c_str(), FALSE) != FALSE;
    } else {
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND) return false;
        HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            const BYTE bom[]{0xff, 0xfe};
            DWORD written = 0;
            ready = WriteFile(file, bom, sizeof(bom), &written, nullptr) && written == sizeof(bom);
            CloseHandle(file);
        }
    }
    bool saved = false;
    if (ready && WritePrivateProfileSectionW(L"Teto", batch.c_str(), temp.c_str())) {
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, temp.c_str());
        saved = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        if (saved) WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    }
    if (!saved) DeleteFileW(temp.c_str());
    return saved;
}

void settings(bool save) {
    if (testing) return;
    batch.clear();
    auto n = [&](const wstring &k, int &a, int lo = 0, int hi = 1) {
        if (save)
            wr(k, num(a));
        else
            a = ri(k, a, lo, hi);
    };
    auto s = [&](const wstring &k, wstring &v) {
        if (save)
            wr(k, v);
        else
            v = rd(k);
    };
#define ITEM(x, ...) n(L"" #x, p.x, ##__VA_ARGS__)
    ITEM(bg, 0, CUSTOM_BG);
    ITEM(effect, 0, 6);
    ITEM(mode, 0, 10);
    ITEM(accent, 0, 3);
    ITEM(speed, 5, 100);
    ITEM(intensity, 5, 100);
    ITEM(detail, 5, 100);
    ITEM(gain, 5, 100);
    ITEM(opacity, 40, 100);
    ITEM(fps, 0, 240);
    ITEM(scale, 75, 125);
    ITEM(wall);
    ITEM(wpePass);
    ITEM(desk);
    ITEM(dock);
    ITEM(island);
    ITEM(bar);
    ITEM(pixel);
    ITEM(top);
    ITEM(autohide);
    ITEM(hideTaskbar);
    ITEM(panelDiagnostics);
    ITEM(eco);
    ITEM(splash);
    ITEM(hover);
    ITEM(zoom);
    ITEM(focus, 5, 90);
    ITEM(widgets, 0, 1023);
    ITEM(audio);
    ITEM(analog);
    ITEM(signal, 0, 5);
    ITEM(tape);
    ITEM(done, 0, 1023);
    ITEM(daily,0,255);
    ITEM(taskDay,0,99991231);
    ITEM(magnet);
    ITEM(floating);
    ITEM(appMix);
    ITEM(overlays);
    ITEM(lyrics);
    ITEM(osd);
    ITEM(dockTop);
    ITEM(focusAutoPause);
    ITEM(focusIdleMin, 0, 60);
    ITEM(updateCheck);
    ITEM(light);
    ITEM(language);
    if(!save) english.store(p.language!=0);
#undef ITEM
    s(L"display", p.display);
    s(L"city", p.city);
    if (save) wr(L"custom",wallLib::pathFor(wallLib::desktopSlot()));
    else p.custom=rd(L"custom");
    s(L"skipVersion", p.skipVersion);
    constexpr int currentVersion = 24;
    int cfgVer = save ? currentVersion : ri(L"cfgVer", 20, 0, 100);
    if (save) {
        wr(L"cfgVer", num(currentVersion));
        wr(L"sceneId", sceneKeys[clamp(p.bg,0,CUSTOM_BG)]);
        wr(L"resolveScene",num(p.resolveScene && p.bg==3 && !p.custom.empty()));
    } else {
        const auto key=rd(L"sceneId");
        p.resolveScene=0;
        if (!key.empty()) {
            for(int j=0;j<BG_SLOTS;++j) if(key==sceneKeys[j]) {p.bg=j; break;}
            if(p.bg==3 && !p.custom.empty()) p.resolveScene=ri(L"resolveScene",0,0,1);
        } else if (cfgVer<24 && p.bg==3 && !p.custom.empty()) {
            // Release 2.3 and the early preview had no magnet setting. Later previews
            // used both meanings for slot 3; resolve ambiguous profiles in Studio only.
            if (cfgVer<23 || rd(L"magnet").empty()) p.bg=CUSTOM_BG;
            else p.resolveScene=1;
        }
        if (p.bg == CUSTOM_BG && p.custom.empty()) p.bg = 0;
        p.applied=p.bg==CUSTOM_BG ? p.custom : L"";
    }
    // Only the widgets and bars use numeric slots. Background layers have named keys since 2.1.
    for (int i = 0; i < WALL; i++) {
        n(L"x" + num(i), p.px[i], -1, 10000);
        n(L"y" + num(i), p.py[i], -1, 10000);
        n(L"s" + num(i), p.size[i], 70, 150);
    }
    if (!save && cfgVer < 23) {
        // Lock Dock to bottom edge and Dynamic Island to top bezel on upgrade to 2.3.0.
        p.px[DOCK] = p.py[DOCK] = -1;
        p.py[ISLAND] = 0;
    }
    if (save || cfgVer >= 21) {
        n(L"wallX", p.px[WALL], -1, 10000);
        n(L"wallY", p.py[WALL], -1, 10000);
        n(L"wallSize", p.size[WALL], 70, 150);
        n(L"fxX", p.px[FX], -1, 10000);
        n(L"fxY", p.py[FX], -1, 10000);
        n(L"fxSize", p.size[FX], 70, 150);
    } else {
        // Legacy 2.0 ini had WALL at index 14 and FX at index 15.
        n(L"x14", p.px[WALL], -1, 10000);
        n(L"y14", p.py[WALL], -1, 10000);
        n(L"s14", p.size[WALL], 70, 150);
        n(L"x15", p.px[FX], -1, 10000);
        n(L"y15", p.py[FX], -1, 10000);
        n(L"s15", p.size[FX], 70, 150);
    }
    for (int j = 0; j < 2; j++) {
        auto &v = j ? p.tasks : p.pins;
        wstring key = j ? L"todo" : L"pin";
        int len = int(v.size());
        n(key + L"Count", len, 0, j ? 8 : 12);
        v.resize(len);
        for (int i = 0; i < len; i++)
            s(key + num(i), v[i]);
    }
    if (save)
        musicLayout::writeToBatch(p, batch);
    else
        musicLayout::loadFromIni(p, ini);
    if (save) {
        if (!(scheduleSettings && scheduleSettings(ini, batch)) &&
            !writeSettingsSection(ini, batch))
            notify(tr(L"Не удалось сохранить настройки", L"Could not save settings"));
        batch.clear();
    }
    ac = accents[p.accent];
}

namespace recovery {
inline bool safe=false, rescue=false, armed=false;
inline bool shouldUseSafe(bool requested, int attempts){return requested || attempts>=2;}
inline wstring path(){return folder+L"\\boot-health.ini";}
inline void begin(bool requested) {
    if(testing || folder.empty())return;
    int count=int(GetPrivateProfileIntW(L"Startup",L"pending",0,path().c_str()));
    safe=shouldUseSafe(requested,count);
    if(!safe) armed=WritePrivateProfileStringW(L"Startup",L"pending",num(count+1).c_str(),path().c_str())!=0;
}
inline void healthy() {
    diagnostics::Scope trace(diagnostics::Phase::StartupHealth);
    if(testing || folder.empty())return;
    bool saved = WritePrivateProfileStringW(L"Startup", L"pending", L"0", path().c_str()) != FALSE;
    diagnostics::bootHealth(saved);
    if (saved) armed = false;
}
}
inline bool deskOn(){return p.desk && !recovery::safe;}
inline bool replaceBar(){return p.hideTaskbar && !recovery::rescue && !recovery::safe;}
inline bool dockAuto(){return p.autohide && !recovery::rescue;}
inline int nextFps(int fps) {
    if (fps == 0) return 200;
    if (fps > 120) return 120;
    return fps >= 120 ? 90 : fps >= 90 ? 60 : fps >= 60 ? 30 : fps >= 30 ? 15 : 0;
}
inline bool dockAbove(){return p.dockTop || recovery::rescue;}
inline bool wallRenderActive() {
    return deskOn() && p.wall && !p.wpePass;
}

inline bool isWallpaperEngineRunning() {
    if (!wpePath.empty()) return true;
    if (testing) return false;
    static Ticks lastScan = 0;
    static bool lastFound = false;
    Ticks n = now();
    if (lastScan && n < lastScan + 2000) return lastFound;
    lastScan = n;
    lastFound = false;
    HANDLE hs = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hs == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(hs, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"wallpaper64.exe") == 0 ||
                _wcsicmp(pe.szExeFile, L"wallpaper32.exe") == 0) {
                lastFound = true;
                if (wpePath.empty()) {
                    if (HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID)) {
                        wchar_t buf[2048]{};
                        DWORD sz = 2048;
                        if (QueryFullProcessImageNameW(hp, 0, buf, &sz) && sz > 0) wpePath.assign(buf, sz);
                        CloseHandle(hp);
                    }
                }
                break;
            }
        } while (Process32NextW(hs, &pe));
    }
    CloseHandle(hs);
    return lastFound;
}

inline wstring findWallpaperEngineDir() {
    auto dirExists = [](const wstring &d) -> bool {
        if (d.empty()) return false;
        DWORD attr = GetFileAttributesW(d.c_str());
        return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    };
    auto checkSteamRoot = [&](const wstring &root) -> wstring {
        if (root.empty()) return {};
        const wchar_t *subs[] = {
            L"\\steamapps\\workshop\\content\\431960",
            L"\\steamapps\\common\\wallpaper_engine\\projects\\myprojects",
            L"\\steamapps\\common\\wallpaper_engine\\projects\\defaultprojects",
            L"\\steamapps\\common\\wallpaper_engine"
        };
        for (auto sub : subs) {
            wstring cand = root + sub;
            if (dirExists(cand)) return cand;
        }
        return {};
    };
    // 1. Derive directly from running/detected Wallpaper Engine executable path.
    if (!wpePath.empty()) {
        auto pos = wpePath.find_last_of(L"\\/");
        if (pos != wstring::npos) {
            wstring wpeRoot = wpePath.substr(0, pos);
            // If .../steamapps/common/wallpaper_engine -> check .../steamapps/workshop/content/431960 first.
            auto commonPos = wpeRoot.rfind(L"\\common\\");
            if (commonPos != wstring::npos) {
                wstring ws = wpeRoot.substr(0, commonPos) + L"\\workshop\\content\\431960";
                if (dirExists(ws)) return ws;
            }
            for (auto sub : {L"\\projects\\myprojects", L"\\projects\\defaultprojects", L""}) {
                wstring cand = wpeRoot + sub;
                if (dirExists(cand)) return cand;
            }
        }
    }
    // 2. Query Steam install path from registry + libraryfolders.vdf.
    vector<wstring> steamRoots;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        wchar_t buf[1024]{};
        DWORD len = sizeof(buf), type = 0;
        if (RegQueryValueExW(key, L"SteamPath", nullptr, &type, (BYTE *)buf, &len) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ) && buf[0]) {
            wstring sp(buf);
            std::replace(sp.begin(), sp.end(), L'/', L'\\');
            steamRoots.push_back(sp);
        }
        RegCloseKey(key);
    }
    steamRoots.push_back(L"C:\\Program Files (x86)\\Steam");
    steamRoots.push_back(L"C:\\Program Files\\Steam");
    for (wchar_t drv : {L'C', L'D', L'E', L'F'}) {
        steamRoots.push_back(wstring(1, drv) + L":\\SteamLibrary");
        steamRoots.push_back(wstring(1, drv) + L":\\Games\\SteamLibrary");
    }
    // Parse libraryfolders.vdf from primary Steam root to catch custom library drives.
    if (!steamRoots.empty()) {
        wstring vdf = steamRoots[0] + L"\\steamapps\\libraryfolders.vdf";
        HANDLE hf = CreateFileW(vdf.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            string txt(65536, 0);
            DWORD rdBytes = 0;
            if (ReadFile(hf, txt.data(), DWORD(txt.size()), &rdBytes, nullptr) && rdBytes > 0) {
                txt.resize(rdBytes);
                size_t cur = 0;
                while ((cur = txt.find("\"path\"", cur)) != string::npos) {
                    cur += 6;
                    size_t q1 = txt.find('"', cur);
                    if (q1 == string::npos) break;
                    size_t q2 = txt.find('"', q1 + 1);
                    if (q2 == string::npos) break;
                    string raw = txt.substr(q1 + 1, q2 - q1 - 1);
                    wstring wraw = utf16(raw);
                    wstring unesc;
                    for (size_t i = 0; i < wraw.size(); ++i) {
                        if (wraw[i] == L'\\' && i + 1 < wraw.size() && wraw[i + 1] == L'\\') ++i;
                        unesc.push_back(wraw[i] == L'/' ? L'\\' : wraw[i]);
                    }
                    if (!unesc.empty()) steamRoots.push_back(std::move(unesc));
                    cur = q2 + 1;
                }
            }
            CloseHandle(hf);
        }
    }
    for (const auto &root : steamRoots) {
        if (auto found = checkSteamRoot(root); !found.empty()) return found;
    }
    return {};
}

bool run(const wstring &path, const wstring &args = L"") {
    return (INT_PTR)ShellExecuteW(nullptr, L"open", path.c_str(), args.empty() ? nullptr : args.c_str(),
                                  nullptr, SW_SHOWNORMAL) > 32;
}
struct Data {
    BYTE *ptr;
    DWORD len;
};
Data resource(int id) {
    auto r = FindResourceW(inst, MAKEINTRESOURCEW(id), RT_RCDATA);
    return {(BYTE *)LockResource(LoadResource(inst, r)), SizeofResource(inst, r)};
}
bool writeData(wstring path, Data d) {
    auto h =
        CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n;
    auto ok = WriteFile(h, d.ptr, d.len, &n, nullptr);
    CloseHandle(h);
    return ok && n == d.len;
}

using Pic = unique_ptr<Bitmap>;
Pic shrink(Image &image, int maxW) {
    int a = image.GetWidth(), b = image.GetHeight();
    if (a < 1 || b < 1 || a > 16000 || b > 16000 || LL(a) * b > 70000000) return {};
    float z = std::min(1.f, (float)maxW / max(a, b));
    int w = max(1, int(a * z + .5f)), h = max(1, int(b * z + .5f));
    Pic im(new Bitmap(w, h, PixelFormat32bppPARGB));
    Graphics g(im.get());
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    ImageAttributes attr;
    attr.SetWrapMode(WrapModeTileFlipXY);
    if (g.DrawImage(&image, Rect(0, 0, w, h), 0, 0, a, b, UnitPixel, &attr) != Ok) return {};
    return im;
}
Pic fromData(Data d, int lim) {
    if (!d.ptr || !d.len) return {};
    IStream *st = SHCreateMemStream(d.ptr, d.len);
    if (!st) return {};
    Pic img;
    {
        Bitmap b(st, FALSE);
        if (b.GetLastStatus() == Ok) img = shrink(b, lim);
    }
    st->Release();
    return img;
}

Pic loadImageWic(const wstring &path, int maxW) {
    if (path.empty() || !PathFileExistsW(path.c_str())) return {};
    IWICImagingFactory *fac = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac))) || !fac)
        return {};
    Pic out;
    IWICBitmapDecoder *dec = nullptr;
    if (SUCCEEDED(fac->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                 WICDecodeMetadataCacheOnDemand, &dec)) && dec) {
        IWICBitmapFrameDecode *frame = nullptr;
        if (SUCCEEDED(dec->GetFrame(0, &frame)) && frame) {
            UINT a = 0, b = 0;
            if (SUCCEEDED(frame->GetSize(&a, &b)) && a >= 1 && b >= 1 && a <= 16000 && b <= 16000 &&
                LL(a) * b <= 70000000) {
                float z = std::min(1.f, float(maxW) / float(max(a, b)));
                UINT w = max(1u, UINT(a * z + 0.5f)), h = max(1u, UINT(b * z + 0.5f));
                IWICBitmapSource *src = frame;
                IWICBitmapScaler *scaler = nullptr;
                if ((w != a || h != b) && SUCCEEDED(fac->CreateBitmapScaler(&scaler)) && scaler) {
                    if (SUCCEEDED(scaler->Initialize(frame, w, h, WICBitmapInterpolationModeFant)))
                        src = scaler;
                }
                IWICFormatConverter *conv = nullptr;
                if (SUCCEEDED(fac->CreateFormatConverter(&conv)) && conv) {
                    if (SUCCEEDED(conv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                                   nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                        Pic im(new Bitmap(int(w), int(h), PixelFormat32bppPARGB));
                        BitmapData bd{};
                        Rect rc(0, 0, int(w), int(h));
                        if (im->LockBits(&rc, ImageLockModeWrite, PixelFormat32bppPARGB, &bd) == Ok) {
                            if (SUCCEEDED(conv->CopyPixels(nullptr, UINT(bd.Stride),
                                                           UINT(bd.Stride) * h, static_cast<BYTE *>(bd.Scan0)))) {
                                im->UnlockBits(&bd);
                                out = std::move(im);
                            } else {
                                im->UnlockBits(&bd);
                            }
                        }
                    }
                    conv->Release();
                }
                if (scaler) scaler->Release();
            }
            frame->Release();
        }
        dec->Release();
    }
    fac->Release();
    return out;
}

enum VideoImportResult { VID_FAILED = 0, VID_READY = 1, VID_CONVERTING = 2 };

// Bridge for Video.hpp so Studio Hero, Wallpapers, Stage, and Actions render/import any live video or GIF.
struct VideoBridge {
    bool (*hasVideo)(int slot) = nullptr;
    Bitmap *(*liveFrame)(int slot) = nullptr;
    Bitmap *(*cachedFrame)(int slot) = nullptr;
    Bitmap *(*posterFrame)(int slot) = nullptr;
    bool (*isPlaying)() = nullptr;
    bool (*openCustom)(const wstring &path) = nullptr;
    void (*onSelect)(int slot) = nullptr;
    wstring (*videoPath)(int slot) = nullptr;
    int (*importAnyVideo)(const wstring &path) = nullptr;
    bool (*isConverting)() = nullptr;
    wstring (*convertStatus)() = nullptr;
    bool (*onVideoReady)(WPARAM wp, LPARAM lp) = nullptr;
};
inline VideoBridge videoBridge;

wstring deskThumbPath;
Ticks deskRetry = 0;
Pic thumb[BG_SLOTS + 1], cover, posterDigits;
Ticks customImageRetry = 0;
Pic artwork(int i, int lim) {
    if (i < BUILTIN_BG) return fromData(resource(101 + i), lim);
    const auto &file=wallLib::pathFor(i);
    if (file.empty() || isVideoFile(file)) return {};
    Bitmap b(file.c_str(), FALSE);
    if (b.GetLastStatus() == Ok) return shrink(b, lim);
    return loadImageWic(file, lim);
}
Bitmap *preview(int i) {
    if (i < 0 || i > wallLib::deskSlot) i = 0;
    if (videoBridge.hasVideo && videoBridge.posterFrame && videoBridge.hasVideo(i)) {
        if (auto *pf = videoBridge.posterFrame(i)) return pf;
    }
    if (i == wallLib::deskSlot) {
        if (deskThumbPath != wallLib::pathFor(i)) {
            deskThumbPath = wallLib::pathFor(i);
            thumb[i].reset();
            deskRetry = 0;
        }
        if (now() < deskRetry || isVideoFile(deskThumbPath)) return nullptr;
    }
    if (!thumb[i]) {
        // A missing file on the gallery strip must not trigger disk I/O every frame.
        if (i == CUSTOM_BG && (p.custom.empty() || isVideoFile(p.custom) || now() < customImageRetry))
            return nullptr;
        thumb[i] = artwork(i, 1440);
        if (i == wallLib::deskSlot && !thumb[i]) deskRetry = now() + 3000;
        if (i == CUSTOM_BG) customImageRetry = thumb[i] ? 0 : now() + 3000;
    }
    return thumb[i].get();
}
Bitmap *livePreview(int i) {
    if (i < 0 || i > wallLib::deskSlot) i = 0;
    if (videoBridge.hasVideo && videoBridge.liveFrame && videoBridge.hasVideo(i)) {
        if (auto *lf = videoBridge.liveFrame(i)) return lf;
    }
    return preview(i);
}
void purge() {
    posterDigits.reset();
    for (auto &a : thumb)
        a.reset();
}
bool savePNG(Bitmap *b, wstring path) {
    CLSID id = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    return b && b->Save(path.c_str(), &id, nullptr) == Ok;
}

struct Surface;
inline bool (*gPresentHook)(int kind, HWND hWnd, int x, int y, const Surface &s) = nullptr;
inline BYTE gLastPresentAlpha = 255;

struct Surface {
    HDC dc = nullptr;
    HBITMAP hb = nullptr;
    HGDIOBJ old = nullptr;
    int w = 0, h = 0;
    BYTE *data = nullptr;
    Pic bitmap;
    vector<RECT> particleRects;
    bool sparseValid=false;
    Surface() = default;
    Surface(int W, int H) { reset(W, H); }
    void reset(int W = 0, int H = 0) {
        if (w == W && h == H && dc) return;
        sparseValid=false;
        particleRects.clear();
        bitmap.reset();
        if (dc) {
            SelectObject(dc, old);
            DeleteObject(hb);
            DeleteDC(dc);
            dc = nullptr;
        }
        data = nullptr;
        w = W;
        h = H;
        if (w <= 0 || h <= 0) return;
        BITMAPINFO bi{};
        auto &b = bi.bmiHeader;
        b.biSize = sizeof(b);
        b.biWidth = w;
        b.biHeight = -h;
        b.biPlanes = 1;
        b.biBitCount = 32;
        b.biCompression = BI_RGB;
        hb = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void **)&data, nullptr, 0);
        if (!hb) return;
        dc = CreateCompatibleDC(nullptr);
        old = SelectObject(dc, hb);
        bitmap.reset(new Bitmap(w, h, w * 4, PixelFormat32bppPARGB, data));
    }
    void present(HWND hWnd, int x, int y, int kind = -1, BYTE layerAlpha = 255) const {
        gLastPresentAlpha = layerAlpha;
        if (gPresentHook && gPresentHook(kind, hWnd, x, y, *this)) return;
        POINT to{x, y}, from{};
        SIZE sz{w, h};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, layerAlpha, AC_SRC_ALPHA};
        UpdateLayeredWindow(hWnd, nullptr, &to, &sz, dc, &from, 0, &blend, ULW_ALPHA);
    }
    ~Surface() { reset(); }
};

struct MusicEditorState {
    bool open = false;
    bool onDesktop = false;
    int mode = 0;
    MusicPlacement draft{};
    MusicPlacement beforeDeskDrag{};
    bool studioWasVisible = false;
    wstring startDisplayKey;
    bool mockupDragging = false;
    float dragGrabDx = 0.f, dragGrabDy = 0.f;
    musicLayout::RectFloat lastMockupRect{};
    Surface scratch;
    void releaseScratch() { scratch.reset(); }
};
inline MusicEditorState musicEditor;

inline MusicPlacement activeMusicPlacement(int modeIdx) {
    int m = clamp(modeIdx, 0, MUSIC_SCENES - 1);
    if (musicEditor.open && musicEditor.mode == m) {
        MusicPlacement c = musicEditor.draft;
        c.clampValues();
        return c;
    }
    MusicPlacement c = p.musicLayout[m];
    c.clampValues();
    return c;
}

struct Hit {
    int id;
    float x, y, w, h;
    bool at(float X, float Y) const { return X >= x && X < x + w && Y >= y && Y < y + h; }
};
struct Buttons {
    vector<Hit> hits;
    unsigned mediaFrame = 0, pressedTrack = 0;
    int hot = -1, down = -1;
    float mx = -100, my = -100;
    int detect(float x, float y) {
        mx = x;
        my = y;
        for (auto i = hits.rbegin(); i != hits.rend(); i++)
            if (i->at(x, y)) return i->id;
        return -1;
    }
};

void roundPath(GraphicsPath &path, float x, float y, float w, float h, float r) {
    r = min({r, w * .5f, h * .5f});
    if (r <= .1f) {
        path.AddRectangle(RectF(x, y, w, h));
        return;
    }
    float d = r * 2;
    path.AddArc(x, y, d, d, 180.f, 90.f);
    path.AddArc(x + w - d, y, d, d, 270.f, 90.f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.f, 90.f);
    path.AddArc(x, y + h - d, d, d, 90.f, 90.f);
    path.CloseFigure();
}

// Flat-top, deep-rounded-bottom bezel notch path (for top-edge-fused Dynamic Island).
void notchPath(GraphicsPath &path, float x, float y, float w, float h, float rBot) {
    rBot = min({rBot, w * .5f, h});
    if (rBot <= .1f) {
        path.AddRectangle(RectF(x, y, w, h));
        return;
    }
    float d = rBot * 2.f;
    path.AddLine(x, y, x + w, y);
    path.AddLine(x + w, y, x + w, y + h - rBot);
    path.AddArc(x + w - d, y + h - d, d, d, 0.f, 90.f);
    path.AddArc(x, y + h - d, d, d, 90.f, 90.f);
    path.CloseFigure();
}

struct C {
    Graphics g;
    Buttons *b;
    float scale;
    int scope;
    float alpha = 1.f;
    bool opaque = false;
    C(Bitmap *m, float z = 1, Buttons *buttons = nullptr, U clear = 0, int animScope = STUDIO)
        : g(m), b(buttons), scale(z), scope(animScope), opaque(clear != 0 && (clear >> 24) == 0xff) {
        initFonts();
        if (clear != 1) g.Clear(Color(clear));
        if (b) b->hits.clear();
        g.SetPageUnit(UnitPixel);
        g.ScaleTransform(z, z);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(std::abs(z - std::round(z)) < .001f
                                   ? TextRenderingHintAntiAliasGridFit : TextRenderingHintAntiAlias);
        g.SetInterpolationMode(InterpolationModeBilinear);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
    }
    // Only the studio opts into the light palette. Keep artwork, accents and desktop layers intact.
    bool day=false;
    U ca(U col) const {
        if (day && col) {
            U a=col & 0xff000000, rgb=col & 0xffffff;
            int r=(col>>16)&255, g=(col>>8)&255, b=col&255;
            if (rgb==(ink&0xffffff)) col=a|0xf4f4f7;
            else if (rgb==(panel&0xffffff)) col=a|0xffffff;
            else if (rgb==(bgSidebar&0xffffff)) col=a|0xfdfdfe;
            else if (rgb==(muted&0xffffff)) col=a|0x53535f;
            else if (rgb==(dim&0xffffff)) col=a|0x62626e;
            else if (max({r,g,b})-min({r,g,b})<=15) {
                int v=clamp(273-r,24,254);
                if (r>180) v=clamp(259-r,23,85);
                col=a | U((v<<16)|(v<<8)|min(255,v+5));
            }
        }
        return alpha >= .999f ? col : scaleAlpha(col,alpha);
    }
    bool hit(int id, float x, float y, float w, float h) {
        if (!b || id < 0) return false;
        b->hits.push_back({id, x, y, w, h});
        return b->hot == id;
    }
    bool hot(int id) const { return b && id >= 0 && b->hot == id; }
    bool pressed(int id) const { return b && id >= 0 && b->down == id && b->hot == id; }
    float hoverT(int id) const { return id >= 0 ? motion.hover(scope, id, hot(id)) : 0.f; }
    float pressT(int id) const { return id >= 0 ? motion.press(scope, id, pressed(id)) : 0.f; }

    void box(float x, float y, float w, float h, float r, U fill, U line = 0, float thick = 1) {
        if (w <= 0 || h <= 0) return;
        GraphicsPath path;
        roundPath(path, x, y, w, h, r);
        if (fill) {
            SolidBrush br{Color(ca(fill))};
            g.FillPath(&br, &path);
        }
        if (line) {
            Pen pen(Color(ca(line)), thick);
            g.DrawPath(&pen, &path);
        }
    }
    void fade(float x, float y, float w, float h, float r, U a, U d, bool vert = false) {
        if (w <= 0 || h <= 0) return;
        GraphicsPath path;
        roundPath(path, x, y, w, h, r);
        LinearGradientBrush gr(RectF(x - 1, y - 1, w + 2, h + 2), Color(ca(a)), Color(ca(d)),
                               vert ? LinearGradientModeVertical : LinearGradientModeHorizontal);
        g.FillPath(&gr, &path);
    }
    void hairlineTop(float x, float y, float w, float r, U col = specular) {
        if (w <= r * 2.f) return;
        Pen pen(Color(ca(col)), 1.f);
        g.DrawLine(&pen, x + r, y + 0.5f, x + w - r, y + 0.5f);
    }
    void notchBox(float x, float y, float w, float h, float rBot, U fill, U line = 0, float thick = 1) {
        if (w <= 0 || h <= 0) return;
        GraphicsPath path;
        notchPath(path, x, y, w, h, rBot);
        if (fill) {
            SolidBrush br{Color(ca(fill))};
            g.FillPath(&br, &path);
        }
        if (line) {
            Pen pen(Color(ca(line)), thick);
            g.DrawPath(&pen, &path);
        }
    }
    void notchFade(float x, float y, float w, float h, float rBot, U a, U d, bool vert = true) {
        if (w <= 0 || h <= 0) return;
        GraphicsPath path;
        notchPath(path, x, y, w, h, rBot);
        LinearGradientBrush gr(RectF(x - 1, y - 1, w + 2, h + 2), Color(ca(a)), Color(ca(d)),
                               vert ? LinearGradientModeVertical : LinearGradientModeHorizontal);
        g.FillPath(&gr, &path);
    }
    void radialGlow(float cx, float cy, float r, U centerCol) {
        if (r < 1.f) return;
        GraphicsPath path;
        path.AddEllipse(cx - r, cy - r, 2 * r, 2 * r);
        PathGradientBrush br(&path);
        Color outside[]{Color(op(centerCol, 0))};
        int n = 1;
        br.SetCenterPoint(PointF(cx, cy));
        br.SetCenterColor(Color(ca(centerCol)));
        br.SetSurroundColors(outside, &n);
        g.FillEllipse(&br, cx - r, cy - r, 2 * r, 2 * r);
    }
    void circle(float x, float y, float r, U color, U line = 0, float width = 1) {
        if (r <= 0) return;
        if (color) {
            SolidBrush q{Color(ca(color))};
            g.FillEllipse(&q, x - r, y - r, 2 * r, 2 * r);
        }
        if (line) {
            Pen p{Color(ca(line)), width};
            g.DrawEllipse(&p, x - r, y - r, 2 * r, 2 * r);
        }
    }
    void line(float x, float y, float u, float v, U col, float w = 1) {
        Pen pen(Color(ca(col)), w);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawLine(&pen, x, y, u, v);
    }
    void arc(float x, float y, float r, float a, float sweep, U col, float w = 1) {
        Pen pen(Color(ca(col)), w);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawArc(&pen, x - r, y - r, 2 * r, 2 * r, a, sweep);
    }
    void tx(const wstring &s, float x, float y, float w, float h, float sz = 14, U col = fg, int weight = 0,
            int align = 0, const wchar_t *face = nullptr) {
        if (s.empty() || w < 1) return;
        const wchar_t *fontName = face          ? face
                                  : weight == 2 ? FONT_DISP
                                  : weight == 1 ? FONT_UI_MED
                                                : FONT_UI;
        Font f(fontName, sz, weight==3 ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush br{Color(ca(col))};
        StringFormat sf(StringFormat::GenericTypographic());
        sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoFitBlackBox);
        sf.SetTrimming(StringTrimmingEllipsisCharacter);
        sf.SetAlignment((StringAlignment)align);
        sf.SetLineAlignment(StringAlignmentCenter);
        auto offset = g.GetPixelOffsetMode();
        auto prevHint = g.GetTextRenderingHint();
        g.SetPixelOffsetMode(PixelOffsetModeDefault);
        g.SetTextContrast(day ? 4u : 2u);
        if (opaque && face != FONT_ICON && std::abs(scale - std::round(scale)) < .001f && alpha >= 0.999f)
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.DrawString(s.c_str(), int(s.size()), &f, RectF(x, y, w, h), &sf, &br);
        g.SetTextRenderingHint(prevHint);
        g.SetPixelOffsetMode(offset);
    }
    void txWrap(const wstring &s, float x, float y, float w, float h, float sz = 13.f, U col = fg, int weight = 0,
                const wchar_t *face = nullptr) {
        if (s.empty() || w < 1 || h < 1) return;
        const wchar_t *fontName = face          ? face
                                  : weight == 2 ? FONT_DISP
                                  : weight == 1 ? FONT_UI_MED
                                                : FONT_UI;
        Font f(fontName, sz, weight == 3 ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush br{Color(ca(col))};
        StringFormat sf(StringFormat::GenericTypographic());
        sf.SetFormatFlags(StringFormatFlagsNoFitBlackBox);
        sf.SetTrimming(StringTrimmingEllipsisWord);
        sf.SetAlignment(StringAlignmentNear);
        sf.SetLineAlignment(StringAlignmentNear);
        auto offset = g.GetPixelOffsetMode();
        auto prevHint = g.GetTextRenderingHint();
        g.SetPixelOffsetMode(PixelOffsetModeDefault);
        g.SetTextContrast(day ? 4u : 2u);
        if (opaque && face != FONT_ICON && std::abs(scale - std::round(scale)) < .001f && alpha >= 0.999f)
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.DrawString(s.c_str(), int(s.size()), &f, RectF(x, y, w, h), &sf, &br);
        g.SetTextRenderingHint(prevHint);
        g.SetPixelOffsetMode(offset);
    }
    float measureWrapH(const wstring &s, float w, float sz = 13.f, int weight = 0, const wchar_t *face = nullptr) {
        if (s.empty() || w < 1) return sz * 1.35f;
        initFonts();
        const wchar_t *fontName = face          ? face
                                  : weight == 2 ? FONT_DISP
                                  : weight == 1 ? FONT_UI_MED
                                                : FONT_UI;
        Font f(fontName, sz, weight == 3 ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat sf(StringFormat::GenericTypographic());
        sf.SetFormatFlags(StringFormatFlagsNoFitBlackBox);
        sf.SetTrimming(StringTrimmingNone);
        RectF bounds;
        g.MeasureString(s.c_str(), int(s.size()), &f, RectF(0, 0, w, 2000.f), &sf, &bounds);
        return max(sz * 1.35f, bounds.Height);
    }
    void mono(const wstring &s, float x, float y, float w, float h, float sz = 12, U col = muted,
              int align = 0) {
        tx(s, x, y, w, h, sz, col, 0, align, FONT_MONO);
    }
    void ic(wchar_t ico, float x, float y, float sz = 16, U col = muted) {
        tx(wstring(1, safeIcon(ico)), x - sz, y - sz, sz * 2, sz * 2, sz, col, 0, 1, FONT_ICON);
    }
    float measureW(const wstring &s, float sz, const wchar_t *face = nullptr) {
        if (s.empty()) return 0.f;
        initFonts();
        if (!face) face = FONT_UI;
        Font f(face, sz, FontStyleRegular, UnitPixel);
        StringFormat sf(StringFormat::GenericTypographic());
        sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoFitBlackBox);
        RectF bounds;
        g.MeasureString(s.c_str(), int(s.size()), &f, PointF(0, 0), &sf, &bounds);
        return bounds.Width;
    }
    float keycap(float x, float y, const wstring &k, float h = 20) {
        float tw = measureW(k, 11.f, FONT_MONO);
        float w = max(20.f, ceilf(tw) + 14.f);
        box(x, y, w, h, 4, panel, edgeHi);
        hairlineTop(x, y, w, 4, 0x16ffffff);
        mono(k, x, y - 0.5f, w, h, 11, muted, 1);
        return w;
    }
    // Flat geometric Teto 04 studio mark (two slanted acoustic ribbons — zero glow, zero gradient).
    void tetoMark(float x, float y, float sz, U col = ac) {
        auto st = g.Save();
        g.TranslateTransform(x, y);
        float s = sz / 24.f;
        SolidBrush br{Color(ca(col))};
        // Twin angled ribbon bars evoking Kasane Teto's iconic twin drills & studio meter bars
        PointF bar1[4] = {{4.f * s, 4.f * s}, {10.5f * s, 4.f * s}, {7.5f * s, 20.f * s}, {1.f * s, 20.f * s}};
        PointF bar2[4] = {{14.f * s, 4.f * s}, {20.5f * s, 4.f * s}, {17.5f * s, 20.f * s}, {11.f * s, 20.f * s}};
        g.FillPolygon(&br, bar1, 4);
        g.FillPolygon(&br, bar2, 4);
        // Subtle crisp notch dot on upper right
        SolidBrush dotBr{Color(ca(fg))};
        g.FillEllipse(&dotBr, 20.f * s, 16.5f * s, 3.2f * s, 3.2f * s);
        g.Restore(st);
    }
    void img(Image *im, float x, float y, float w, float h, float r = 0, float fx = .5f, float fy = .5f,
             float opacity = 1.f, bool fast = false) {
        if (!im || w <= 0 || h <= 0 || opacity <= 0.004f) return;
        float iw = float(im->GetWidth()), ih = float(im->GetHeight());
        if (iw < 1 || ih < 1) return;
        float z = max(w / iw, h / ih);
        auto state = g.Save();
        GraphicsPath path;
        if (r > 0) {
            roundPath(path, x, y, w, h, r);
            g.SetClip(&path, CombineModeIntersect);
        }
        if (fast)
            g.SetInterpolationMode(InterpolationModeBilinear);
        else if (iw > w * 1.15f || iw < w * 0.95f || ih > h * 1.15f || ih < h * 0.95f)
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        float finalA = clamp(opacity * alpha, 0.f, 1.f);
        if (finalA < 0.996f) {
            ImageAttributes attr;
            ColorMatrix cm = {{{1, 0, 0, 0, 0},
                               {0, 1, 0, 0, 0},
                               {0, 0, 1, 0, 0},
                               {0, 0, 0, finalA, 0},
                               {0, 0, 0, 0, 1}}};
            attr.SetColorMatrix(&cm, ColorMatrixFlagsDefault, ColorAdjustTypeBitmap);
            g.DrawImage(im, RectF(x, y, w, h), (iw - w / z) * fx, (ih - h / z) * fy, w / z, h / z, UnitPixel,
                        &attr);
        } else {
            g.DrawImage(im, RectF(x, y, w, h), (iw - w / z) * fx, (ih - h / z) * fy, w / z, h / z, UnitPixel);
        }
        g.Restore(state);
    }
    // Style 0 = secondary graphite, 1 = primary off-white, 2 = dark overlay on imagery,
    // 3 = restrained semantic danger, 4 = selected segment with crimson dot.
    void btn(int id, float x, float y, float w, float h, const wstring &s, wchar_t ico = 0, int style = 0) {
        hit(id, x, y, w, h);
        float hv = hoverT(id);
        float pr = pressT(id);
        auto st = g.Save();
        if (pr > 0.002f) {
            float sc = 1.f - 0.02f * pr;
            float cx = x + w * .5f, cy = y + h * .5f;
            g.TranslateTransform(cx, cy);
            g.ScaleTransform(sc, sc);
            g.TranslateTransform(-cx, -cy);
        }
        float rad = 8.f;
        U fill = surfRaised, fillHv = surfRaisedHi, border = edge, borderHv = edgeHi, textCol = fg;
        if (style == 1) {
            fill = day ? 0xff1a1b20 : fg;
            fillHv = day ? 0xff454955 : 0xffffffff;
            border = 0;
            borderHv = 0;
            textCol = ink;
        } else if (style == 2) {
            fill = 0xcc141415;
            fillHv = 0xe6232325;
            border = 0x22ffffff;
            borderHv = 0x38ffffff;
            textCol = fg;
        } else if (style == 3) {
            fill = day ? 0xffffe8ed : 0xff261619;
            fillHv = day ? 0xffffd6de : 0xff331b1f;
            border = 0x38e5484d;
            borderHv = 0x5ce5484d;
            textCol = day ? 0xffae1434 : negative;
        } else if (style == 4) {
            fill = surfRaised;
            fillHv = surfRaisedHi;
            border = 0x22ffffff;
            borderHv = 0x30ffffff;
            textCol = fg;
        }
        U curFill = mix(fill, fillHv, hv);
        U curBorder = border ? mix(border, borderHv, hv) : 0;
        if (style == 4) {
            fade(x, y, w, h, rad, mix(0xff28282b, 0xff2f2f33, hv), mix(0xff1e1e21, 0xff252528, hv), true);
            box(x, y, w, h, rad, 0, curBorder);
        } else {
            bool beforeDay = day;
            if (style == 1) day = false;
            box(x, y, w, h, rad, curFill, curBorder);
            day = beforeDay;
        }
        if (style == 0 || style == 2 || style == 4) hairlineTop(x, y, w, rad, style == 4 ? specular : 0x16ffffff);
        if (style == 4 && !ico) {
            float tw = measureW(s, 13.5f, FONT_UI_MED);
            float groupW = min(w - 16.f, 14.f + tw);
            float gx = x + (w - groupW) * .5f;
            circle(gx + 3.f, y + h * .5f, 3.f, ac);
            tx(s, gx + 13.f, y, max(1.f, w - (gx + 13.f - x) - 6.f), h, 13.5f, textCol, 1, 0);
        } else if (ico && s.empty()) {
            ic(ico, x + w * .5f, y + h * .5f, 16, textCol);
        } else if (ico) {
            float tw = measureW(s, 13.5f, FONT_UI_MED);
            float groupW = min(w - 16.f, 22.f + tw);
            float gx = x + (w - groupW) * .5f;
            ic(ico, gx + 7.f, y + h * .5f, 15,
               style == 1 ? textCol : mix(muted, textCol, style == 3 ? 1.f : 0.45f + 0.55f * hv));
            tx(s, gx + 21.f, y, max(1.f, w - (gx + 21.f - x) - 6.f), h, 13.5f, textCol, 1, 0);
        } else {
            tx(s, x + 8.f, y, w - 16.f, h, 13.5f, textCol, 1, 1);
        }
        g.Restore(st);
    }
    void toggle(int id, float x, float y, bool on) {
        hit(id, x - 6, y - 8, 50, 38);
        float hv = hoverT(id);
        float t = motion.toggle(scope, id, on);
        U offTrack = day ? mix(0xff424246,0xff55555b,hv) : mix(0xff2c2c30, 0xff36363b, hv);
        U onTrack = mix(ac, mix(ac, fg, 0.14f), hv);
        U track = mix(offTrack, onTrack, t);
        box(x, y, 38, 22, 11, track, mix(edge, 0, t));
        float thumbX = x + 11.f + t * 16.f;
        bool light=day;
        day=false;
        circle(thumbX, y + 11.f, 7.5f, light ? 0xffffffff : mix(0xffb5b5bc, fg, t));
        day=light;
    }
};
