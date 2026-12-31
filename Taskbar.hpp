#pragma once
#include <appmodel.h>
#include <audiopolicy.h>
#include <propsys.h>
#include <mutex>

// Only the tracker owns shell/COM objects. Published icons are immutable and the UI
// owns its copy of each window list, even while a native popup pumps messages.
constexpr UINT wmDockReady = WM_APP + 15, wmDockVolume = WM_APP + 16, wmDockError = WM_APP + 17;
constexpr int MAX_PINS = 12;
constexpr auto appsFolder = L"shell:AppsFolder\\";

struct AppWindow {
    HWND handle = nullptr;
    DWORD ownerPid = 0, pid = 0;
    HWND core = nullptr;
    wstring title;

    bool valid() const {
        DWORD id = 0;
        if (!handle || !GetWindowThreadProcessId(handle, &id) || id != ownerPid) return false;
        return core ? IsChild(handle, core) && GetWindowThreadProcessId(core, &id) && id == pid
                    : pid == ownerPid;
    }
};
struct DockIcon {
    Pic img, dots;
};
struct DockApp {
    wstring key, path, name;
    std::shared_ptr<const DockIcon> icon;
    vector<AppWindow> windows;
    HWND foreground = nullptr;
    int pin = -1;
};
struct DockSnapshot {
    vector<DockApp> pins, open;
    wstring wallpaper;
    unsigned revision = 0;
};
vector<DockApp> pins, openApps;

namespace taskbar {
wstring imagePath(HANDLE process) {
    wchar_t path[4096]{};
    DWORD n = 4096;
    if (process && QueryFullProcessImageNameW(process, 0, path, &n)) return wstring(path, n);
    return {};
}
wstring wallpaperEngine() {
    HANDLE hs = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hs == INVALID_HANDLE_VALUE) return {};
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    wstring path;
    if (Process32FirstW(hs, &pe)) do {
        if (_wcsicmp(pe.szExeFile, L"wallpaper64.exe") && _wcsicmp(pe.szExeFile, L"wallpaper32.exe"))
            continue;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (!h) continue;
        auto name = imagePath(h);
        CloseHandle(h);
        if (StrStrIW(name.c_str(), L"\\wallpaper_engine\\")) {
            path = std::move(name);
            break;
        }
    } while (Process32NextW(hs, &pe));
    CloseHandle(hs);
    return path;
}

bool eligible(LPCWSTR cls, LONG_PTR ex, bool owned, bool cloaked) {
    return !cloaked && (!owned || (ex & WS_EX_APPWINDOW)) && !(ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) &&
           wcsncmp(cls, L"TetoDesk.", 9) && wcscmp(cls, L"Progman") && wcscmp(cls, L"WorkerW") &&
           wcscmp(cls, L"Shell_TrayWnd") && wcscmp(cls, L"Shell_SecondaryTrayWnd");
}

bool taskWindow(HWND h, AppWindow &w) {
    if (!IsWindowVisible(h) || h == GetShellWindow()) return false;
    w.handle = h;
    GetWindowThreadProcessId(h, &w.ownerPid);
    if (!w.ownerPid || w.ownerPid == GetCurrentProcessId()) return false;
    wchar_t cls[128]{};
    DWORD cloaked = 0;
    if (!GetClassNameW(h, cls, 128) ||
        FAILED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) ||
        !eligible(cls, GetWindowLongPtrW(h, GWL_EXSTYLE), GetWindow(h, GW_OWNER) != nullptr, cloaked != 0))
        return false;
    wchar_t title[512]{};
    GetWindowTextW(h, title, 512);
    w.title = title;
    w.pid = w.ownerPid;
    return true;
}

BOOL CALLBACK findCore(HWND h, LPARAM param) {
    auto &w = *reinterpret_cast<AppWindow *>(param);
    wchar_t cls[128]{};
    DWORD child = 0;
    if (GetClassNameW(h, cls, 128) && !wcscmp(cls, L"Windows.UI.Core.CoreWindow") &&
        GetWindowThreadProcessId(h, &child) && child && child != w.ownerPid) {
        w.core = h;
        w.pid = child;
        return FALSE;
    }
    return TRUE;
}

// Steam renders its top-level windows in CEF. Keep the helper PID for Core Audio
// and window validation, but associate only the known install layout with steam.exe.
wstring steamLauncher(const wstring &path) {
    for (auto suffix : {L"\\bin\\cef\\cef.win64\\steamwebhelper.exe",
                        L"\\bin\\cef\\cef.win7\\steamwebhelper.exe"}) {
        auto n = wcslen(suffix);
        if (path.size() > n && !_wcsicmp(path.c_str() + path.size() - n, suffix))
            return path.substr(0, path.size() - n) + L"\\steam.exe";
    }
    return {};
}

struct Identity {
    wstring path, aumid, launcher;
    wstring launch() const {
        if (!aumid.empty()) return appsFolder + aumid;
        return launcher.empty() ? path : launcher;
    }
};
Identity identify(DWORD pid) {
    Identity id;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return id;
    id.path = imagePath(h);
    wchar_t app[256]{};
    UINT32 size = 256;
    if (GetApplicationUserModelId(h, &size, app) == ERROR_SUCCESS && wcschr(app, L'!')) id.aumid = app;
    CloseHandle(h);
    auto launcher = steamLauncher(id.path);
    if (!launcher.empty() && PathFileExistsW(launcher.c_str())) id.launcher = std::move(launcher);
    return id;
}

constexpr PROPERTYKEY appUserModelIdKey = {
    {0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}}, 5};
wstring readPackagedAppId(IPropertyStore *store) {
    PROPVARIANT value{};
    wstring id;
    if (store && SUCCEEDED(store->GetValue(appUserModelIdKey, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal && wcschr(value.pwszVal, L'!'))
        id = value.pwszVal;
    PropVariantClear(&value);
    return id;
}

wstring pinTarget(const wstring &path) {
    wstring target = path;
    if (PathMatchSpecW(path.c_str(), L"*.lnk")) {
        Ref<IShellLinkW> link;
        Ref<IPersistFile> file;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW, link.out())) &&
            SUCCEEDED(link->QueryInterface(IID_IPersistFile, file.out())) &&
            SUCCEEDED(file->Load(path.c_str(), STGM_READ))) {
            Ref<IPropertyStore> props;
            if (SUCCEEDED(link->QueryInterface(IID_IPropertyStore, props.out()))) {
                auto id = readPackagedAppId(props.v);
                if (!id.empty()) target = appsFolder + id;
            }
            wchar_t exePath[4096]{};
            if (target == path && SUCCEEDED(link->GetPath(exePath, 4096, nullptr, 0)) && *exePath)
                target = exePath;
        }
    }
    return target;
}

wstring canonical(wstring path) {
    std::replace(path.begin(), path.end(), L'/', L'\\');
    if (!path.empty()) CharLowerBuffW(path.data(), DWORD(path.size()));
    return path;
}

// Use the same key before, during and after a System32 launcher redirects to a
// packaged inbox app. The original shortcut or full AUMID remains the launch target.
wstring launcherKey(const wstring &path) {
    auto key = canonical(path);
    if (path.find(appsFolder) != 0) return key;
    auto app = key.substr(wcslen(appsFolder));
    const wchar_t *exe = app == L"microsoft.windowsnotepad_8wekyb3d8bbwe!app" ? L"notepad.exe"
                       : app == L"microsoft.windowscalculator_8wekyb3d8bbwe!app" ? L"calc.exe"
                       : app == L"microsoft.paint_8wekyb3d8bbwe!app" ? L"mspaint.exe" : nullptr;
    wchar_t dir[MAX_PATH]{};
    if (exe && GetSystemDirectoryW(dir, MAX_PATH)) return canonical(dir) + L"\\" + exe;
    return key;
}

struct Enumeration {
    vector<DockApp> groups;
    std::unordered_map<DWORD, Identity> processes;
    std::unordered_map<wstring, wstring> aliases;
    HWND foreground = GetForegroundWindow();

    Identity &process(DWORD pid) {
        auto it = processes.try_emplace(pid);
        if (it.second) it.first->second = identify(pid);
        return it.first->second;
    }
    void add(AppWindow w) {
        auto *id = &process(w.pid);
        Identity frameApp;
        if (!_wcsicmp(PathFindFileNameW(id->path.c_str()), L"ApplicationFrameHost.exe")) {
            EnumChildWindows(w.handle, findCore, reinterpret_cast<LPARAM>(&w));
            if (w.core) id = &process(w.pid);
            else {
                Ref<IPropertyStore> props;
                if (FAILED(SHGetPropertyStoreForWindow(w.handle, IID_IPropertyStore, props.out()))) return;
                frameApp.aumid = readPackagedAppId(props.v);
                if (frameApp.aumid.empty()) return;
                id = &frameApp;
            }
        }
        auto path = id->launch();
        auto key = path.empty() ? fmt(L"pid:%lu", w.pid) : launcherKey(path);
        if (!id->path.empty()) aliases[canonical(id->path)] = key;
        auto i = std::find_if(groups.begin(), groups.end(), [&](auto &a) { return a.key == key; });
        if (i == groups.end()) {
            DockApp app;
            app.key = key;
            app.path = path;
            app.name = id->path.empty() ? w.title : baseName(id->launcher.empty() ? id->path : id->launcher);
            if (app.name.empty()) app.name = tr(L"Приложение", L"Application");
            groups.push_back(std::move(app));
            i = groups.end() - 1;
        }
        if (w.handle == foreground) i->foreground = w.handle;
        i->windows.push_back(std::move(w));
    }
    static BOOL CALLBACK window(HWND h, LPARAM param) {
        AppWindow w;
        if (taskWindow(h, w)) reinterpret_cast<Enumeration *>(param)->add(std::move(w));
        return TRUE;
    }
};

// ShowWindowAsync can fail with ERROR_ACCESS_DENIED for elevated windows and
// console hosts. Ask the window to handle its own system-menu command instead.
enum class WindowStateRequest { Restore, Minimize };
bool requestWindowState(const AppWindow &w, WindowStateRequest request,
                        decltype(&ShowWindowAsync) show = ShowWindowAsync) {
    if (!w.valid()) return false;
    const bool restore = request == WindowStateRequest::Restore;
    if (show(w.handle, restore ? SW_RESTORE : SW_MINIMIZE)) return true;
    if (!w.valid()) return false;
    return PostMessageW(w.handle, WM_SYSCOMMAND, restore ? SC_RESTORE : SC_MINIMIZE, 0) != FALSE;
}

// Only send one asynchronous close request. A successful post is not consent
// to destroy an app that is still asking about unsaved changes.
enum class CloseResult { Posted, Stale, Dialog, Denied, Failed };
inline CloseResult requestClose(const AppWindow &w, decltype(&PostMessageW) post = PostMessageW) {
    if (!w.valid()) return CloseResult::Stale;
    if (!IsWindowEnabled(w.handle)) return CloseResult::Dialog;
    SetLastError(ERROR_SUCCESS);
    if (post(w.handle,WM_SYSCOMMAND,SC_CLOSE,0)) return CloseResult::Posted;
    if (GetLastError()==ERROR_ACCESS_DENIED) return CloseResult::Denied;
    return w.valid()?CloseResult::Failed:CloseResult::Stale;
}

// The UI revalidates both the frame PID and the hosted UWP process at the point of use.
bool activateWindow(const AppWindow &w) {
    if (!w.valid()) return false;
    if (IsIconic(w.handle) && !requestWindowState(w, WindowStateRequest::Restore)) {
        notify(tr(L"Не удалось развернуть окно", L"Could not restore window"));
        return false;
    }
    if (SetForegroundWindow(w.handle)) return true;
    FLASHWINFO flash{sizeof(flash), w.handle, FLASHW_TRAY | FLASHW_CAPTION, 3, 0};
    FlashWindowEx(&flash);
    return false;
}

enum class Click { Launch, Minimize, Focus, Cycle };
Click clickAction(size_t count, bool active, bool forceNew, bool minimized = false) {
    if (!count || forceNew) return Click::Launch;
    if (count > 1) return Click::Cycle;
    return active && !minimized ? Click::Minimize : Click::Focus;
}

// EnumWindows follows Z order. Keep a ring across foreground changes or three
// successive clicks on a group of three could merely alternate the first two.
struct Cycle {
    wstring key;
    vector<HWND> order;
    HWND next(const DockApp &app, HWND current) {
        if (key != app.key) {
            order.clear();
            key = app.key;
        }
        order.erase(std::remove_if(order.begin(), order.end(), [&](HWND h) {
            return std::none_of(app.windows.begin(), app.windows.end(), [&](auto &w) { return w.handle == h; });
        }), order.end());
        for (auto &w : app.windows)
            if (std::find(order.begin(), order.end(), w.handle) == order.end()) order.push_back(w.handle);
        if (order.empty()) return nullptr;
        auto it = std::find(order.begin(), order.end(), current);
        if (it == order.end()) return app.windows.front().handle;
        return ++it == order.end() ? order.front() : *it;
    }
};

// Resolve real shell icons off-thread, including modern app tiles. Windows may
// return borrowed HICONs from WM_GETICON, so copy those before taking ownership.
Pic copyIconPixels(const Surface &surface, int sx = 0, int sy = 0, int sw0 = -1, int sh0 = -1, bool forceOpaque = false) {
    // Materialize an independent image before the temporary DIB is released.
    // A GDI+ clone can still reference the original caller-owned scan lines.
    if (sw0 <= 0) sw0 = surface.w - sx;
    if (sh0 <= 0) sh0 = surface.h - sy;
    if (sw0 <= 0 || sh0 <= 0 || sx < 0 || sy < 0 || sx + sw0 > surface.w || sy + sh0 > surface.h) return {};
    Pic result(new Bitmap(sw0, sh0, PixelFormat32bppPARGB));
    Rect area(0, 0, sw0, sh0);
    BitmapData data{};
    if (result->LockBits(&area, ImageLockModeWrite, PixelFormat32bppPARGB, &data) != Ok) return {};
    for (int y = 0; y < sh0; ++y) {
        auto *dst = static_cast<BYTE *>(data.Scan0) + y * data.Stride;
        const auto *src = surface.data + ((sy + y) * surface.w + sx) * 4;
        memcpy(dst, src, size_t(sw0) * 4);
        if (forceOpaque) {
            for (int x = 0; x < sw0; ++x) dst[x * 4 + 3] = 255;
        }
    }
    result->UnlockBits(&data);
    return result;
}

// Handles legacy 24-bit zero-alpha icon DIBs and Windows jumbo frames where a 32x32 icon sits
// inside a mostly empty 128x128 transparent canvas, while preserving normal icon safe-zones.
Pic normalizeIconSurface(const Surface &surface) {
    if (!surface.data || surface.w <= 0 || surface.h <= 0) return {};
    int minX = surface.w, minY = surface.h, maxX = -1, maxY = -1;
    bool anyAlpha = false, anyRgb = false;
    for (int y = 0; y < surface.h; ++y) {
        const BYTE *row = surface.data + size_t(y) * size_t(surface.w) * 4;
        for (int x = 0; x < surface.w; ++x) {
            const BYTE b = row[x * 4 + 0], g = row[x * 4 + 1], r = row[x * 4 + 2], a = row[x * 4 + 3];
            if (a > 8) {
                anyAlpha = true;
                if (x < minX) minX = x;
                if (y < minY) minY = y;
                if (x > maxX) maxX = x;
                if (y > maxY) maxY = y;
            } else if (r || g || b) {
                anyRgb = true;
            }
        }
    }
    if (!anyAlpha) {
        if (!anyRgb) return {};
        return copyIconPixels(surface, 0, 0, surface.w, surface.h, true);
    }
    int bw = maxX - minX + 1, bh = maxY - minY + 1;
    int bmax = max(bw, bh);
    int fullMin = min(surface.w, surface.h);
    if (fullMin >= 64 && bmax < int(fullMin * 0.55f)) {
        int side = clamp(int(ceilf(float(bmax) * 1.12f)), bmax, fullMin);
        int cx = (minX + maxX + 1) / 2;
        int cy = (minY + maxY + 1) / 2;
        int sx = clamp(cx - side / 2, 0, surface.w - side);
        int sy = clamp(cy - side / 2, 0, surface.h - side);
        return copyIconPixels(surface, sx, sy, side, side, false);
    }
    return copyIconPixels(surface, 0, 0, surface.w, surface.h, false);
}

// Render any HICON (32-bit ARGB or legacy masked 24-bit) cleanly to a PARGB bitmap with zero Explorer frame.
Pic bitmapFromIcon(HICON hIcon, int px = 128) {
    if (!hIcon || px <= 0) return {};
    Surface s(px, px);
    if (!s.bitmap || !DrawIconEx(s.dc, 0, 0, hIcon, px, px, 0, nullptr, DI_NORMAL)) return {};
    GdiFlush();
    bool anyAlpha = false, anyRgb = false;
    const size_t n = size_t(px) * size_t(px);
    for (size_t i = 0; i < n; ++i) {
        const BYTE *p0 = s.data + i * 4;
        if (p0[3] > 0) {
            anyAlpha = true;
            break;
        }
        if (p0[0] || p0[1] || p0[2]) anyRgb = true;
    }
    if (!anyAlpha) {
        if (!anyRgb) return {};
        // Legacy 1-bit AND-mask icon: recover exact pixel opacity from DI_MASK (0 = opaque, 255 = transparent).
        Surface mask(px, px);
        if (mask.bitmap) {
            memset(mask.data, 0xff, n * 4);
            if (DrawIconEx(mask.dc, 0, 0, hIcon, px, px, 0, nullptr, DI_MASK)) {
                GdiFlush();
                for (size_t i = 0; i < n; ++i) {
                    if (mask.data[i * 4] < 128) s.data[i * 4 + 3] = 255;
                }
            }
        }
    }
    return copyIconPixels(s, 0, 0, px, px, false);
}

// Extract native high-res PE/ICO icon directly (up to 128x128 from 256px Vista PNG resources)
// without Explorer's translucent gray jumbo-tile border around smaller 32/48px Win32 game icons.
Pic extractPeIcon(const wstring &source, int px = 128) {
    if (source.empty() || source.find(appsFolder) == 0) return {};
    wstring iconPath = source;
    int iconIndex = 0;
    if (PathMatchSpecW(source.c_str(), L"*.lnk")) {
        Ref<IShellLinkW> link;
        Ref<IPersistFile> file;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW, link.out())) &&
            SUCCEEDED(link->QueryInterface(IID_IPersistFile, file.out())) &&
            SUCCEEDED(file->Load(source.c_str(), STGM_READ))) {
            wchar_t rawLoc[4096]{};
            int idx = 0;
            if (SUCCEEDED(link->GetIconLocation(rawLoc, 4096, &idx)) && rawLoc[0]) {
                wchar_t expLoc[4096]{};
                DWORD len = ExpandEnvironmentStringsW(rawLoc, expLoc, 4096);
                iconPath = (len > 0 && len < 4096) ? expLoc : rawLoc;
                iconIndex = idx;
            } else {
                wchar_t target[4096]{};
                if (SUCCEEDED(link->GetPath(target, 4096, nullptr, 0)) && target[0]) {
                    iconPath = target;
                    iconIndex = 0;
                }
            }
        }
    }
    if (!PathMatchSpecW(iconPath.c_str(), L"*.exe;*.dll;*.ico")) return {};
    HICON hIcon = nullptr;
    UINT iconId = 0;
    UINT got = PrivateExtractIconsW(iconPath.c_str(), iconIndex, px, px, &hIcon, &iconId, 1, LR_DEFAULTCOLOR);
    if (got == 0 || got == UINT(-1) || !hIcon) return {};
    Pic out = bitmapFromIcon(hIcon, px);
    DestroyIcon(hIcon);
    return out;
}

Pic shellImage(const wstring &path, wstring &name, int px = 128) {
    Ref<IShellItemImageFactory> factory;
    Ref<IShellItem> item;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(item.put())))) return {};
    PWSTR label = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &label)) && label) {
        name = label;
        CoTaskMemFree(label);
    }
    if (FAILED(item->QueryInterface(__uuidof(IShellItemImageFactory), factory.out()))) return {};
    HBITMAP bitmap = nullptr;
    if (FAILED(factory->GetImage({px, px}, SIIGBF_ICONONLY, &bitmap)) || !bitmap) return {};
    BITMAP bm{};
    Pic result;
    if (GetObjectW(bitmap, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmHeight > 0) {
        Surface s(bm.bmWidth, bm.bmHeight);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = bm.bmWidth;
        bi.bmiHeader.biHeight = -bm.bmHeight;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        if (s.bitmap && GetDIBits(s.dc, bitmap, 0, bm.bmHeight, s.data, &bi, DIB_RGB_COLORS))
            result = normalizeIconSurface(s);
    }
    DeleteObject(bitmap);
    return result;
}

wstring friendlyName(const wstring &path, wstring name) {
    if (path.empty() || path.find(appsFolder) == 0) return name;
    auto stem = baseName(path);
    if (!PathMatchSpecW(path.c_str(), L"*.exe")) return name.empty() ? stem : name;
    if (!name.empty() && _wcsicmp(name.c_str(), stem.c_str()) &&
        _wcsicmp(name.c_str(), PathFindFileNameW(path.c_str()))) return name;
    wchar_t dir[MAX_PATH]{};
    if (GetWindowsDirectoryW(dir, MAX_PATH) && canonical(path) == canonical(dir) + L"\\explorer.exe")
        return tr(L"Проводник", L"File Explorer");
    // System.FileDescription is localized. Cache along with the icon, never on hover.
    constexpr PROPERTYKEY description = {
        {0x0cef7d53, 0xfa64, 0x11d1, {0xa2, 0x03, 0x00, 0x00, 0xf8, 0x1f, 0xed, 0xee}}, 3};
    Ref<IPropertyStore> props;
    if (SUCCEEDED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT,
                                                   IID_IPropertyStore, props.out()))) {
        PROPVARIANT v{};
        if (SUCCEEDED(props->GetValue(description, &v)) && v.vt == VT_LPWSTR && v.pwszVal && *v.pwszVal)
            stem = v.pwszVal;
        PropVariantClear(&v);
    }
    if (!stem.empty()) CharUpperBuffW(stem.data(), 1);
    return stem;
}

struct IconCache {
    struct Entry {
        std::shared_ptr<DockIcon> icon;
        Ticks retryAt = 0;
        wstring name;
        unsigned seen = 0;
    };
    std::unordered_map<wstring, Entry> entries;
    unsigned generation = 0;

    void load(DockApp &app, const wstring &source) {
        // Preserve a shortcut's own artwork and arguments, but group by its target.
        auto &e = entries[source.empty() ? app.key : canonical(source)];
        e.seen = generation;
        if (!e.icon || (!e.icon->img && now() >= e.retryAt)) {
            e.retryAt = now() + 5000;
            e.icon = std::make_shared<DockIcon>();
            auto &pic = *e.icon;
            bool modern = source.find(appsFolder) == 0;
            if (modern) {
                pic.img = shellImage(source, e.name, 128);
            } else if (!source.empty()) {
                pic.img = extractPeIcon(source, 128);
            }
            SHFILEINFOW info{};
            if (!modern && !source.empty()) {
                UINT shFlags = SHGFI_DISPLAYNAME | (pic.img ? 0u : (SHGFI_ICON | SHGFI_LARGEICON));
                if (SHGetFileInfoW(source.c_str(), 0, &info, sizeof(info), shFlags))
                    e.name = info.szDisplayName;
                if (!pic.img && PathMatchSpecW(source.c_str(), L"*.lnk")) {
                    wstring dummyName;
                    pic.img = shellImage(source, dummyName, 128);
                }
            }
            e.name = friendlyName(source, e.name);
            if (!pic.img && !info.hIcon && !app.windows.empty()) {
                auto &w = app.windows.front();
                HWND h = w.core ? w.core : w.handle;
                DWORD_PTR value = 0;
                if (SendMessageTimeoutW(h, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 40, &value)
                    && value)
                    info.hIcon = CopyIcon(reinterpret_cast<HICON>(value));
                if (!info.hIcon) {
                    auto icon = reinterpret_cast<HICON>(GetClassLongPtrW(h, GCLP_HICON));
                    if (icon) info.hIcon = CopyIcon(icon);
                }
            }
            if (!pic.img && info.hIcon) {
                pic.img = bitmapFromIcon(info.hIcon, 64);
            }
            if (info.hIcon) DestroyIcon(info.hIcon);
            if (pic.img && pic.img->GetWidth() && pic.img->GetHeight()) {
                int iw = int(pic.img->GetWidth()), ih = int(pic.img->GetHeight());
                Rect rc(0, 0, iw, ih);
                BitmapData bd{};
                if (pic.img->LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok) {
                    pic.dots.reset(new Bitmap(66, 66, PixelFormat32bppPARGB));
                    C c(pic.dots.get());
                    const BYTE *base = static_cast<const BYTE *>(bd.Scan0);
                    for (int x = 0; x < 11; ++x)
                        for (int y = 0; y < 11; ++y) {
                            int px = clamp((2 * x + 1) * iw / 22, 0, iw - 1);
                            int py = clamp((2 * y + 1) * ih / 22, 0, ih - 1);
                            const BYTE *p0 = base + int64_t(py) * int64_t(bd.Stride) + px * 4;
                            BYTE a = p0[3];
                            if (a <= 16) continue;
                            // Unpremultiply safely for dot luminance & tint
                            BYTE b = BYTE(min(255, int(p0[0]) * 255 / max(1, int(a))));
                            BYTE g = BYTE(min(255, int(p0[1]) * 255 / max(1, int(a))));
                            BYTE r = BYTE(min(255, int(p0[2]) * 255 / max(1, int(a))));
                            float lum = (.299f * r + .587f * g + .114f * b) / 255.f;
                            BYTE v = BYTE(120 + 135 * lum);
                            Color dot(a, v, v, BYTE(min(255, v + 6)));
                            Color orig(a, r, g, b);
                            c.circle(3 + 6 * x, 3 + 6 * y, 2.25f, mix(dot.GetValue(), orig.GetValue(), .16f));
                        }
                    pic.img->UnlockBits(&bd);
                }
            }
        }
        app.icon = e.icon;
        if (!e.name.empty()) app.name = e.name;
    }
    void prune() {
        for (auto it = entries.begin(); it != entries.end();) {
            if (it->second.seen + 2 < generation) it = entries.erase(it);
            else ++it;
        }
    }
};

// Match an application only when exactly one unexpired, single-process session
// belongs to one of its window PIDs. Never substitute the endpoint volume.
struct VolumeMatch {
    vector<DWORD> pids;
    int index = -1;
    bool ambiguous = false;
    void consider(int n, HRESULT status, DWORD pid) {
        if (!pid || std::find(pids.begin(), pids.end(), pid) == pids.end()) return;
        if (status != S_OK || index >= 0) ambiguous = true;
        else index = n;
    }
    bool unique() const { return !ambiguous && index >= 0; }
};

int setLevel(ISimpleAudioVolume *volume, int delta) {
    float before = 0;
    if (!volume || FAILED(volume->GetMasterVolume(&before)) || !std::isfinite(before)) return -1;
    float after = clamp(before + .01f * delta, 0.f, 1.f);
    if (FAILED(volume->SetMasterVolume(after, nullptr))) return -1;
    return int(lroundf(after * 100));
}
struct VolumeRequest {
    wstring key;
    vector<AppWindow> windows;
    int delta = 0;
};
int changeVolume(const VolumeRequest &request) {
    VolumeMatch match;
    vector<wstring> exePaths;
    for (auto &w : request.windows) {
        if (!w.valid()) continue;
        match.pids.push_back(w.pid);
        HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, w.pid);
        if (hp) {
            wstring ep = imagePath(hp);
            CloseHandle(hp);
            if (!ep.empty() &&
                std::none_of(exePaths.begin(), exePaths.end(), [&](const wstring &x) { return !_wcsicmp(x.c_str(), ep.c_str()); }))
                exePaths.push_back(std::move(ep));
        }
    }
    if (match.pids.empty() || !request.delta) return -1;
    Ref<IMMDeviceEnumerator> devices;
    Ref<IMMDevice> device;
    Ref<IAudioSessionManager2> manager;
    Ref<IAudioSessionEnumerator> sessions;
    int count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator), devices.out())) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, device.put())) ||
        FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, manager.out())) ||
        FAILED(manager->GetSessionEnumerator(sessions.put())) || FAILED(sessions->GetCount(&count)))
        return -1;
    Ref<IAudioSessionControl2> chosen;
    DWORD selectedPid = 0;
    struct PathMatch {
        Ref<IAudioSessionControl2> ctrl;
        bool active = false;
    };
    vector<PathMatch> byPath;
    for (int n = 0; n < count; ++n) {
        Ref<IAudioSessionControl> base;
        Ref<IAudioSessionControl2> ctrl;
        AudioSessionState state{};
        if (FAILED(sessions->GetSession(n, base.put())) ||
            FAILED(base->QueryInterface(__uuidof(IAudioSessionControl2), ctrl.out())) ||
            FAILED(ctrl->GetState(&state))) continue;
        if (state == AudioSessionStateExpired || ctrl->IsSystemSoundsSession() == S_OK) continue;
        DWORD pid = 0;
        HRESULT hr = ctrl->GetProcessId(&pid);
        if (FAILED(hr)) continue;
        match.consider(n, hr, pid);
        bool pathMatch = false;
        // Multi-process apps (Chrome, Edge, Discord, Spotify, Electron) often host audio in a
        // child utility/renderer process sharing the same executable path as the UI window.
        if (pid && !exePaths.empty()) {
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (hp) {
                wstring sp = imagePath(hp);
                CloseHandle(hp);
                pathMatch = !sp.empty() &&
                            std::any_of(exePaths.begin(), exePaths.end(),
                                        [&](const wstring &x) { return !_wcsicmp(x.c_str(), sp.c_str()); });
            }
        }
        if (match.index == n && !match.ambiguous) {
            selectedPid = pid;
            if (pathMatch) {
                ctrl->AddRef();
                Ref<IAudioSessionControl2> dup;
                dup.v = ctrl.v;
                byPath.push_back({std::move(dup), state == AudioSessionStateActive});
            }
            chosen = std::move(ctrl);
        } else if (pathMatch) {
            byPath.push_back({std::move(ctrl), state == AudioSessionStateActive});
        }
    }
    auto rememberVolume=[&](int level){
        if(level>=0 && exePaths.size()==1)mixMemory::save(mixMemory::file(),exePaths.front(),level);
        return level;
    };
    if (match.unique() && chosen) {
        Ref<ISimpleAudioVolume> level;
        DWORD pid = 0;
        if (chosen->GetProcessId(&pid) == S_OK && pid == selectedPid &&
            SUCCEEDED(chosen->QueryInterface(__uuidof(ISimpleAudioVolume), level.out()))) {
            for (auto &w : request.windows)
                if (w.pid == pid && w.valid()) return rememberVolume(setLevel(level.v, request.delta));
        }
        return -1;
    }
    // Fallback for multi-process / multi-session apps sharing the same executable path.
    if (!byPath.empty()) {
        bool hasActive = std::any_of(byPath.begin(), byPath.end(), [](const PathMatch &pm) { return pm.active; });
        int lastPct = -1;
        for (auto &pm : byPath) {
            if (hasActive && !pm.active) continue;
            Ref<ISimpleAudioVolume> level;
            if (SUCCEEDED(pm.ctrl->QueryInterface(__uuidof(ISimpleAudioVolume), level.out()))) {
                int r = setLevel(level.v, request.delta);
                if (r >= 0) lastPct = r;
            }
        }
        if (lastPct >= 0) return rememberVolume(lastPct);
    }
    return -1;
}

void mergeApps(DockSnapshot &s, vector<DockApp> &groups, const vector<wstring> &order) {
    std::unordered_set<wstring> pinned;
    for (auto &pin : s.pins) {
        auto found = std::find_if(groups.begin(), groups.end(), [&](auto &a) { return pin.key == a.key; });
        if (found != groups.end()) {
            pin.windows = found->windows;
            pin.foreground = found->foreground;
        }
        pinned.insert(pin.key);
    }
    // New groups append. Z-order changes update focus without shuffling the Dock.
    for (auto &key : order)
        for (auto &a : groups)
            if (a.key == key && !pinned.count(a.key)) {
                s.open.push_back(std::move(a));
                a.key.clear();
                break;
            }
    for (auto &a : groups)
        if (!a.key.empty() && !pinned.count(a.key)) s.open.push_back(std::move(a));
}

struct Tracker {
    // All work requests are small immutable copies. No lock is held across COM,
    // window enumeration, filesystem access, or posting a message.
    std::mutex lock;
    HANDLE thread = nullptr, wake = nullptr;
    HWND target = nullptr;
    std::atomic<bool> stopping{false};
    std::atomic<unsigned> scans{0};
    std::atomic<int> hookCount{0};
    DWORD threadId = 0;
    unsigned revision = 0;
    vector<wstring> requested;
    bool refresh = true, rescan = false;
    void afterClose() {
        std::lock_guard<std::mutex> guard(lock);
        rescan=true;
        if(wake) SetEvent(wake);
    }
    vector<VolumeRequest> volumeQueue;
    vector<wstring> launches;
    wstring settingsBuffer, settingsFile;
    std::unique_ptr<DockSnapshot> ready;
    wstring volumeKey;
    int volumeValue = -1;

    // Worker-thread state.
    static inline Tracker *receiver = nullptr;
    Ticks due = 0;
    IconCache icons;
    vector<wstring> order;
    wstring wallpaper;
    std::unordered_map<wstring, wstring> links;

    void requestPins(const vector<wstring> &paths) {
        std::lock_guard<std::mutex> guard(lock);
        requested = paths;
        ++revision;
        refresh = true;
        if (wake) SetEvent(wake);
    }
    void requestVolume(const DockApp &app, int delta) {
        if (!wake || app.windows.empty() || !delta) return;
#ifdef TETO_TEST
        for (auto &w : app.windows) if (!testAudioPid || w.pid != testAudioPid) return;
#endif
        std::lock_guard<std::mutex> guard(lock);
        if (!volumeQueue.empty() && volumeQueue.back().key == app.key)
            volumeQueue.back().delta = clamp(volumeQueue.back().delta + delta, -100, 100);
        else volumeQueue.push_back({app.key, app.windows, delta});
        SetEvent(wake);
    }
#ifdef TETO_TEST
    // Record requests instead of opening arbitrary user programs from test clicks.
    unsigned testLaunches = 0;
    wstring testLaunchPath;
    DWORD testAudioPid = 0;
#endif
    void launch(const wstring &path) {
        if (path.empty() || !wake) return;
#ifdef TETO_TEST
        testLaunchPath = path;
        ++testLaunches;
        return;
#endif
        std::lock_guard<std::mutex> guard(lock);
        launches.push_back(path);
        SetEvent(wake);
    }
    bool save(const wstring &file, const wstring &data) {
        if (!wake) return false;
        std::lock_guard<std::mutex> guard(lock);
        settingsFile = file;
        settingsBuffer = data;
        SetEvent(wake);
        return true;
    }
    std::unique_ptr<DockSnapshot> take() {
        std::lock_guard<std::mutex> guard(lock);
        if (ready && ready->revision != revision) ready.reset();
        return std::move(ready);
    }
    bool takeVolume(wstring &key, int &value) {
        std::lock_guard<std::mutex> guard(lock);
        if (volumeValue < 0) return false;
        key = std::move(volumeKey);
        value = std::exchange(volumeValue, -1);
        return true;
    }
    void publish(std::unique_ptr<DockSnapshot> s) {
        {
            std::lock_guard<std::mutex> guard(lock);
            if (s->revision != revision) return;
            ready = std::move(s);
        }
        PostMessageW(target, wmDockReady, 0, 0);
    }
    void scan() {
        auto s = std::make_unique<DockSnapshot>();
        vector<wstring> paths;
        {
            std::lock_guard<std::mutex> guard(lock);
            paths = requested;
            s->revision = revision;
        }
        Enumeration windows;
        EnumWindows(Enumeration::window, reinterpret_cast<LPARAM>(&windows));
        ++icons.generation;
        for (auto &path : paths) {
            auto it = links.try_emplace(path);
            if (it.second) it.first->second = pinTarget(path);
            auto &resolved = it.first->second;
            DockApp app;
            app.path = path;
            app.pin = int(s->pins.size());
            app.name = baseName(path);
            if (path.find(appsFolder) == 0) app.name = path.substr(wcslen(appsFolder));
            app.key = launcherKey(resolved);
            auto alias = windows.aliases.find(app.key);
            if (alias != windows.aliases.end()) app.key = alias->second;
            s->pins.push_back(std::move(app));
        }
        mergeApps(*s, windows.groups, order);
        order.clear();
        for (auto &a : s->open) order.push_back(a.key);
        s->wallpaper = wallpaper;
        for (auto &a : s->pins) {
            if (stopping) return;
            // Use the original pin artwork for .lnk files and native system launchers.
            icons.load(a, a.path);
        }
        for (auto &a : s->open) {
            if (stopping) return;
            icons.load(a, a.path);
        }
        icons.prune();
        ++scans;
        publish(std::move(s));
    }
    static void CALLBACK event(HWINEVENTHOOK, DWORD event, HWND h, LONG obj, LONG child, DWORD, DWORD) {
        if (!receiver || !h || (event >= EVENT_OBJECT_CREATE && (obj != OBJID_WINDOW || child != CHILDID_SELF)))
            return;
        // Bound the debounce even if events keep arriving continuously.
        if (!receiver->due) receiver->due = now() + 120;
    }
    bool launchApp(const wstring &path) {
        if (path.find(appsFolder) != 0) return run(path);
        Ref<IApplicationActivationManager> activation;
        DWORD pid = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                       __uuidof(IApplicationActivationManager), activation.out())))
            return SUCCEEDED(activation->ActivateApplication(path.c_str() + wcslen(appsFolder),
                                                             nullptr, AO_NONE, &pid));
        return run(path);
    }
    void work() {
        vector<VolumeRequest> requests;
        vector<wstring> paths;
        wstring data, file;
        bool reset = false;
        {
            std::lock_guard<std::mutex> guard(lock);
            reset = std::exchange(refresh, false);
            if(std::exchange(rescan,false)) due=now()+100;
            requests.swap(volumeQueue);
            paths.swap(launches);
            data.swap(settingsBuffer);
            file.swap(settingsFile);
        }
        // Drain pending preferences on shutdown before releasing the worker.
        if (!data.empty() && !writeSettingsSection(file, data))
            PostMessageW(target, wmDockError, 1, 0);
        if (stopping) return;
        if (reset) {
            links.clear();
            due = now();
        }
        for (auto &r : requests) {
            int level = changeVolume(r);
            if (level < 0) continue;
            {
                std::lock_guard<std::mutex> guard(lock);
                volumeKey = r.key;
                volumeValue = level;
            }
            PostMessageW(target, wmDockVolume, 0, 0);
        }
        for (auto &path : paths)
            if (!launchApp(path)) PostMessageW(target, wmDockError, 0, 0);
    }
    void loop() {
        auto hr = OleInitialize(nullptr);
        receiver = this;
        auto hook = [](DWORD from, DWORD to) {
            return SetWinEventHook(from, to, nullptr, event, 0, 0,
                                   WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        };
        HWINEVENTHOOK hooks[] = {hook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND),
                                hook(EVENT_OBJECT_CREATE, EVENT_OBJECT_HIDE),
                                hook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND),
                                hook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED)};
        for (auto h : hooks) if (h) ++hookCount;
        Ticks poll = 0, checkWallpaper = 0;
        while (!stopping) {
            work();
            if (stopping) break;
            Ticks time = now();
            if (time >= checkWallpaper) {
                wallpaper = wallpaperEngine();
                checkWallpaper = time + 3000;
            }
            if (time >= poll || (due && time >= due)) {
                due = 0;
                scan();
                poll = now() + (hookCount == 4 ? 3000 : 180);
            }
            Ticks next = due ? min(due, poll) : poll;
            time = now();
            MsgWaitForMultipleObjectsEx(1, &wake, DWORD(next > time ? next - time : 0),
                                        QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            MSG msg{};
            for (int i = 0; i < 256 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++i) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        for (auto h : hooks) if (h) UnhookWinEvent(h);
        receiver = nullptr;
        work();
        icons.entries.clear();
        if (SUCCEEDED(hr)) OleUninitialize();
    }
    bool start(HWND h) {
        target = h;
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!wake) return false;
        thread = CreateThread(nullptr, 0, [](void *ctx) -> DWORD {
            static_cast<Tracker *>(ctx)->loop();
            return 0;
        }, this, 0, &threadId);
        if (!thread) {
            CloseHandle(wake);
            wake = nullptr;
        }
        return thread != nullptr;
    }
    void stop() {
        if (!thread) return;
        stopping = true;
        SetEvent(wake);
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
        CloseHandle(wake);
        thread = wake = nullptr;
        ready.reset();
    }
};
inline Tracker tracker;
inline Cycle cycle;
} // namespace taskbar

void getPins() {
    taskbar::tracker.requestPins(p.pins);
}

void clickDockApp(DockApp app, bool forceNew = false) {
    HWND active = GetForegroundWindow();
    using namespace taskbar;
    // Windows can report an iconic window as foreground even after a failed restore.
    bool current = !app.windows.empty() && app.windows.front().handle == active;
    switch (clickAction(app.windows.size(), current, forceNew, current && IsIconic(active))) {
    case Click::Launch:
        tracker.launch(app.path);
        return;
    case Click::Minimize:
        if (!requestWindowState(app.windows.front(), WindowStateRequest::Minimize))
            notify(tr(L"Не удалось свернуть окно", L"Could not minimize window"));
        return;
    case Click::Focus:
        activateWindow(app.windows.front());
        return;
    case Click::Cycle: {
        HWND next = cycle.next(app, active);
        for (auto &w : app.windows)
            if (w.handle == next) activateWindow(w);
        return;
    }
    }
}
