#pragma once
#include <uiautomation.h>
#include <knownfolders.h>
#include <atomic>
#include <mutex>
#include <unordered_map>

// Windows 10 (ToolbarWindow32 + NotifyIconOverflowWindow) & Windows 11 (21H2-26H2 XAML)
// System Tray bridge + Smoked-Obsidian Teto Tray HUD (`TetoDesk.TrayFlyout.1`).
// All cross-process COM/UI Automation runs off-thread on a dedicated STA worker so
// the 60fps UI/Dock/Island loop never stalls and Shell_TrayWnd stays hidden (vis=0).

namespace systray {

struct TrayItem {
    wstring name;
    wstring tooltip;
    wstring rawName;
    wstring key;
    wstring exePath;
    bool promoted = false;
    bool win10Classic = false;
    int uiaIndex = -1;
    std::shared_ptr<const DockIcon> icon;
    wchar_t glyph = 0xe71d;
};

struct TraySnapshot {
    vector<TrayItem> items;
    int overflowCount = 0;
    int promotedCount = 0;
    bool hasChevron = false;
    bool win10Mode = false;
    unsigned revision = 0;
};

inline wstring trimWs(wstring s) {
    auto isSp = [](wchar_t ch) { return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n'; };
    while (!s.empty() && isSp(s.front())) s.erase(s.begin());
    while (!s.empty() && isSp(s.back())) s.pop_back();
    return s;
}

inline void parseTrayLabel(const wstring &raw, wstring &nameOut, wstring &tipOut) {
    wstring clean = trimWs(raw);
    if (clean.empty()) {
        nameOut = tr(L"Фоновое приложение", L"Background app");
        tipOut = tr(L"Фоновое приложение · ПКМ для системного меню", L"Background app · Right-click for system menu");
        return;
    }
    vector<wstring> lines;
    size_t pos = 0;
    while (pos <= clean.size()) {
        size_t nl = clean.find_first_of(L"\r\n", pos);
        wstring seg = trimWs(nl == wstring::npos ? clean.substr(pos) : clean.substr(pos, nl - pos));
        if (!seg.empty()) lines.push_back(std::move(seg));
        if (nl == wstring::npos) break;
        pos = nl + 1;
    }
    if (lines.empty()) {
        nameOut = tr(L"Фоновое приложение", L"Background app");
        tipOut = nameOut;
        return;
    }
    wstring first = lines[0];
    // Collapse duplicated "Telegram Desktop (123) Telegram Desktop (456)" tooltips cleanly.
    if (auto p1 = first.find(L" ("); p1 != wstring::npos && p1 >= 4) {
        wstring prefix = first.substr(0, p1);
        if (first.find(prefix, p1 + 2) != wstring::npos) first = prefix;
    }
    // Strip inline live stats from Task Manager ("Диспетчер задач ЦП 22%") for clean short title.
    if (first.rfind(L"Диспетчер задач ", 0) == 0) {
        nameOut = tr(L"Диспетчер задач", L"Task Manager");
    } else if (first.rfind(L"Task Manager ", 0) == 0) {
        nameOut = L"Task Manager";
    } else {
        nameOut = first;
    }
    tipOut.clear();
    for (size_t i = 0; i < lines.size() && i < 4; ++i) {
        if (i) tipOut += L" · ";
        tipOut += lines[i];
    }
    if (tipOut.size() > 120) tipOut = tipOut.substr(0, 117) + L"…";
}

inline wchar_t semanticGlyph(const wstring &lowerName) {
    if (lowerName.find(L"bluetooth") != wstring::npos) return 0xe702;
    if (lowerName.find(L"безопасность") != wstring::npos || lowerName.find(L"security") != wstring::npos ||
        lowerName.find(L"defender") != wstring::npos || lowerName.find(L"vanguard") != wstring::npos)
        return 0xea18;
    if (lowerName.find(L"диспетчер задач") != wstring::npos || lowerName.find(L"task manager") != wstring::npos)
        return 0xe9d9;
    if (lowerName.find(L"палитра команд") != wstring::npos || lowerName.find(L"command palette") != wstring::npos)
        return 0xe756;
    if (lowerName.find(L"извлечение") != wstring::npos || lowerName.find(L"safely remove") != wstring::npos ||
        lowerName.find(L"usb") != wstring::npos)
        return 0xe88e;
    if (lowerName.find(L"onedrive") != wstring::npos || lowerName.find(L"облак") != wstring::npos)
        return 0xe753;
    if (lowerName.find(L"vpn") != wstring::npos || lowerName.find(L"proxy") != wstring::npos ||
        lowerName.find(L"сеть") != wstring::npos || lowerName.find(L"network") != wstring::npos)
        return 0xe774;
    if (lowerName.find(L"звук") != wstring::npos || lowerName.find(L"audio") != wstring::npos ||
        lowerName.find(L"volume") != wstring::npos)
        return 0xe767;
    if (lowerName.find(L"powertoys") != wstring::npos || lowerName.find(L"awake") != wstring::npos)
        return 0xe945;
    return 0xe71d;
}

inline POINT clampPopupPos(int anchorCenterX, int anchorTopY, int pw, int ph, RECT mon, int gap = 8) {
    int margin = 8;
    int maxX = max(int(mon.left) + margin, int(mon.right) - pw - margin);
    int maxY = max(int(mon.top) + margin, int(mon.bottom) - ph - margin);
    int x = clamp(anchorCenterX - pw / 2, int(mon.left) + margin, maxX);
    int y = clamp(anchorTopY - ph - gap, int(mon.top) + margin, maxY);
    return {x, y};
}

inline bool isChevronGlyph(wchar_t ch) {
    return ch == 0xE971 || ch == 0xE972 || ch == 0xE70E || ch == 0xE70D;
}

inline bool isOverflowClass(const wchar_t *cls) {
    return cls && (!wcscmp(cls, L"TopLevelWindowForOverflowXamlIsland") ||
                   !wcscmp(cls, L"NotifyIconOverflowWindow"));
}

inline wstring expandKnownFolderPath(const wstring &raw) {
    if (raw.size() < 40 || raw[0] != L'{') return raw;
    size_t close = raw.find(L'}');
    if (close == wstring::npos || close > 40) return raw;
    wstring guidStr = raw.substr(0, close + 1);
    GUID kf{};
    if (FAILED(CLSIDFromString(guidStr.c_str(), &kf))) return raw;
    PWSTR folderPath = nullptr;
    wstring result = raw;
    if (SUCCEEDED(SHGetKnownFolderPath(kf, 0, nullptr, &folderPath)) && folderPath) {
        result = wstring(folderPath) + raw.substr(close + 1);
        CoTaskMemFree(folderPath);
    }
    return result;
}

struct RegistryHint {
    wstring lowerTip;
    wstring lowerBase;
    wstring exePath;
};

struct TrayIconResolver {
    vector<RegistryHint> regHints;
    std::unordered_map<wstring, wstring> procMap; // lower baseName -> full exe path
    std::unordered_map<wstring, std::shared_ptr<DockIcon>> cache;
    Ticks regLoadedAt = 0;

    static wstring lowerCopy(wstring s) {
        if (!s.empty()) CharLowerBuffW(s.data(), DWORD(s.size()));
        return s;
    }

    static bool fileExists(const wstring &path) {
        if (path.empty()) return false;
        DWORD attr = GetFileAttributesW(path.c_str());
        return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
    }

    void refreshRegistryIfNeeded() {
        Ticks n = now();
        if (regLoadedAt && n < regLoadedAt + 30000) return;
        regLoadedAt = n;
        regHints.clear();
        HKEY root = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &root) != ERROR_SUCCESS)
            return;
        wchar_t subName[128]{};
        for (DWORD idx = 0; ; ++idx) {
            DWORD subLen = 128;
            if (RegEnumKeyExW(root, idx, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;
            HKEY sub = nullptr;
            if (RegOpenKeyExW(root, subName, 0, KEY_READ, &sub) != ERROR_SUCCESS) continue;
            wchar_t exeBuf[1024]{}, tipBuf[512]{};
            DWORD exeLen = sizeof(exeBuf), tipLen = sizeof(tipBuf), type = 0;
            bool hasExe = RegQueryValueExW(sub, L"ExecutablePath", nullptr, &type, (BYTE *)exeBuf, &exeLen) == ERROR_SUCCESS &&
                          (type == REG_SZ || type == REG_EXPAND_SZ);
            bool hasTip = RegQueryValueExW(sub, L"InitialTooltip", nullptr, &type, (BYTE *)tipBuf, &tipLen) == ERROR_SUCCESS &&
                          (type == REG_SZ || type == REG_EXPAND_SZ);
            RegCloseKey(sub);
            if (!hasExe) continue;
            wstring expanded = expandKnownFolderPath(exeBuf);
            if (!fileExists(expanded)) continue;
            RegistryHint h;
            h.exePath = std::move(expanded);
            h.lowerBase = lowerCopy(baseName(h.exePath));
            if (hasTip) h.lowerTip = lowerCopy(trimWs(tipBuf));
            regHints.push_back(std::move(h));
        }
        RegCloseKey(root);
    }

    void refreshProcesses() {
        procMap.clear();
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return;
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                wstring bn = lowerCopy(baseName(pe.szExeFile));
                if (bn.empty() || procMap.count(bn)) continue;
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                if (!hp) continue;
                wstring path = taskbar::imagePath(hp);
                CloseHandle(hp);
                if (!path.empty()) procMap.emplace(std::move(bn), std::move(path));
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    wstring matchExe(const wstring &displayName, const wstring &rawName) {
        wstring ln = lowerCopy(displayName);
        wstring lr = lowerCopy(trimWs(rawName));
        if (ln.empty()) return {};

        // 1. High-confidence known aliases for popular tray processes
        static const struct { const wchar_t *needle; const wchar_t *proc; } kAliases[] = {
            {L"teto desk", L"tetodesk"},
            {L"диспетчер задач", L"taskmgr"},
            {L"task manager", L"taskmgr"},
            {L"riot vanguard", L"vgtray"},
            {L"wallpaper engine", L"wallpaper64"},
            {L"telegram", L"telegram"},
            {L"discord", L"discord"},
            {L"steam", L"steam"},
            {L"powertoys", L"powertoys"},
            {L"translucenttb", L"translucenttb"},
            {L"proxifier", L"proxifier"},
            {L"overwolf", L"overwolf"},
            {L"signalrgb", L"signalrgb"},
            {L"chatgpt", L"chatgpt"},
            {L"tg ws proxy", L"tgwsproxy_windows"},
            {L"msi center", L"msi center"},
            {L"nvidia", L"nvidia overlay"},
            {L"happ", L"happ"},
            {L"spotify", L"spotify"},
            {L"obs", L"obs64"},
        };
        for (auto &a : kAliases) {
            if (ln.find(a.needle) != wstring::npos || lr.find(a.needle) != wstring::npos) {
                auto it = procMap.find(a.proc);
                if (it != procMap.end() && fileExists(it->second)) return it->second;
            }
        }

        // 2. Exact or prefix InitialTooltip match in NotifyIconSettings
        for (auto &h : regHints) {
            if (!h.lowerTip.empty() && (h.lowerTip == ln || ln.rfind(h.lowerTip, 0) == 0 ||
                                        h.lowerTip.rfind(ln, 0) == 0)) {
                return h.exePath;
            }
        }

        // 3. Running process basename match
        if (auto it = procMap.find(ln); it != procMap.end()) return it->second;
        wstring firstTok = ln;
        if (auto sp = firstTok.find(L' '); sp != wstring::npos) firstTok.resize(sp);
        if (firstTok.size() >= 3) {
            if (auto it = procMap.find(firstTok); it != procMap.end()) return it->second;
            for (auto &kv : procMap) {
                if (kv.first.size() >= 4 && (ln.find(kv.first) != wstring::npos || kv.first.find(firstTok) != wstring::npos))
                    return kv.second;
            }
        }

        // 4. NotifyIconSettings exe basename match
        for (auto &h : regHints) {
            if (h.lowerBase.size() >= 4 &&
                (ln.find(h.lowerBase) != wstring::npos || h.lowerBase.find(firstTok) != wstring::npos))
                return h.exePath;
        }
        return {};
    }

    std::shared_ptr<const DockIcon> loadIcon(const wstring &exePath) {
        if (exePath.empty()) return {};
        wstring key = taskbar::canonical(exePath);
        if (auto it = cache.find(key); it != cache.end()) return it->second;
        SHFILEINFOW sfi{};
        if (!SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) || !sfi.hIcon)
            return {};
        auto icon = std::make_shared<DockIcon>();
        Surface s(32, 32);
        if (s.bitmap && DrawIconEx(s.dc, 0, 0, sfi.hIcon, 32, 32, 0, nullptr, DI_NORMAL)) {
            GdiFlush();
            icon->img = taskbar::copyIconPixels(s);
        }
        DestroyIcon(sfi.hIcon);
        if (!icon->img) return {};
        cache.emplace(std::move(key), icon);
        return icon;
    }

    void clear() {
        cache.clear();
        regHints.clear();
        procMap.clear();
        regLoadedAt = 0;
    }
};

struct Engine {
    enum class CmdKind { None, Scan, HydrateAndScan, OpenOverflow, CloseOverflow, InvokeItem, RightClickItem };
    struct Command {
        CmdKind kind = CmdKind::None;
        int anchorX = 0, anchorTopY = 0;
        bool promoted = false;
        bool win10Classic = false;
        int uiaIndex = -1;
        wstring expectedName;
    };

    std::mutex lock;
    HANDLE thread = nullptr, wake = nullptr;
    HWND target = nullptr;
    std::atomic<bool> stopping{false};
    std::atomic<bool> overflowOpen{false};
    std::atomic<bool> hydrating{false};
    std::atomic<bool> hasChevronFlag{false};
    std::atomic<bool> win10TrayMode{false};
    std::atomic<int> totalCount{0};
    std::atomic<int> overflowItemCount{0};
    std::atomic<int> promotedItemCount{0};
    std::atomic<Ticks> lastOverflowHideAt{0};
    vector<Command> queue;
    std::unique_ptr<TraySnapshot> latest;
    unsigned revision = 0;

    // Worker-thread only state
    static inline Engine *instance = nullptr;
    IUIAutomation *uia = nullptr;
    TrayIconResolver resolver;
    bool anchorActive = false;
    int anchorX = 0, anchorTopY = 0;
    Ticks anchorUntil = 0;
    bool needRescan = false;

    static HWND findTrayBridge(HWND top) {
        if (!top || !IsWindow(top)) return nullptr;
        return FindWindowExW(top, nullptr, L"Windows.UI.Composition.DesktopWindowContentBridge", nullptr);
    }

    static bool hasWin11XamlTray() {
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        return findTrayBridge(tray) != nullptr;
    }

    static HWND findOverflowHwnd() {
        if (HWND ov11 = FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr)) return ov11;
        return FindWindowW(L"NotifyIconOverflowWindow", nullptr);
    }

    // Classic Windows 10 (1903-22H2) notification toolbars:
    // Visible bar:  Shell_TrayWnd -> TrayNotifyWnd -> SysPager -> ToolbarWindow32
    // Overflow bar: NotifyIconOverflowWindow -> ToolbarWindow32
    static HWND findWin10Toolbar(bool overflow) {
        if (overflow) {
            HWND ov = FindWindowW(L"NotifyIconOverflowWindow", nullptr);
            return ov ? FindWindowExW(ov, nullptr, L"ToolbarWindow32", nullptr) : nullptr;
        }
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!tray) return nullptr;
        HWND notify = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
        if (!notify) return nullptr;
        HWND pager = FindWindowExW(notify, nullptr, L"SysPager", nullptr);
        if (pager) {
            if (HWND tb = FindWindowExW(pager, nullptr, L"ToolbarWindow32", nullptr)) return tb;
        }
        return FindWindowExW(notify, nullptr, L"ToolbarWindow32", nullptr);
    }

    static HWND findWin10ChevronBtn() {
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!tray) return nullptr;
        HWND notify = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
        return notify ? FindWindowExW(notify, nullptr, L"Button", nullptr) : nullptr;
    }

    bool isOverflowOpen() const {
        if (overflowOpen.load()) {
            HWND ov = findOverflowHwnd();
            if (ov && IsWindowVisible(ov)) return true;
        }
        HWND ov = findOverflowHwnd();
        return ov && IsWindowVisible(ov);
    }

    Ticks lastHideAt() const { return lastOverflowHideAt.load(); }

    void positionOverflowWindow(HWND ov) {
        if (!ov || !IsWindow(ov) || !IsWindowVisible(ov)) return;
        RECT r{};
        if (!GetWindowRect(ov, &r)) return;
        int ow = r.right - r.left, oh = r.bottom - r.top;
        if (ow < 40 || oh < 40) return;
        HMONITOR mon = MonitorFromPoint(POINT{anchorX, anchorTopY}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        RECT bounds{0, 0, sw > 0 ? sw : GetSystemMetrics(SM_CXSCREEN), sh > 0 ? sh : GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(mon, &mi)) bounds = mi.rcMonitor;
        POINT dst = clampPopupPos(anchorX, anchorTopY, ow, oh, bounds, 8);
        if (abs(r.left - dst.x) > 1 || abs(r.top - dst.y) > 1) {
            SetWindowPos(ov, HWND_TOPMOST, dst.x, dst.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }

    static void CALLBACK onWinEvent(HWINEVENTHOOK, DWORD ev, HWND hwnd, LONG idObj, LONG idChild, DWORD, DWORD) {
        if (!instance || !hwnd || idObj != OBJID_WINDOW || idChild != CHILDID_SELF) return;
        wchar_t cls[64]{};
        if (!GetClassNameW(hwnd, cls, 64) || !isOverflowClass(cls)) return;
        if (ev == EVENT_OBJECT_SHOW || ev == EVENT_OBJECT_LOCATIONCHANGE) {
            if (IsWindowVisible(hwnd)) {
                if (instance->hydrating.load()) {
                    SetWindowPos(hwnd, HWND_BOTTOM, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
                    return;
                }
                instance->overflowOpen = true;
                if (instance->anchorActive && now() <= instance->anchorUntil) {
                    instance->positionOverflowWindow(hwnd);
                } else {
                    instance->anchorActive = false;
                }
                if (ev == EVENT_OBJECT_SHOW) {
                    instance->needRescan = true;
                    if (instance->target) PostMessageW(instance->target, wmSysTray, 1, 0);
                }
            }
        } else if (ev == EVENT_OBJECT_HIDE) {
            if (instance->hydrating.load()) return;
            instance->overflowOpen = false;
            instance->anchorActive = false;
            instance->lastOverflowHideAt = now();
            if (instance->target) PostMessageW(instance->target, wmSysTray, 0, 0);
        }
    }

    IUIAutomationElement *findChevronElement() {
        if (!uia) return nullptr;
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        HWND bridge = findTrayBridge(tray);
        if (!bridge) return nullptr;

        IUIAutomationElement *root = nullptr;
        if (FAILED(uia->ElementFromHandle(bridge, &root)) || !root) return nullptr;

        IUIAutomationTreeWalker *raw = nullptr;
        uia->get_RawViewWalker(&raw);

        IUIAutomationCondition *cond = nullptr;
        VARIANT v{};
        v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(L"SystemTrayIcon");
        uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, &cond);
        SysFreeString(v.bstrVal);

        IUIAutomationElement *best = nullptr;
        IUIAutomationElement *fallback = nullptr;
        LONG fallbackLeft = LONG_MAX;

        IUIAutomationElementArray *arr = nullptr;
        if (cond && SUCCEEDED(root->FindAll(TreeScope_Descendants, cond, &arr)) && arr) {
            int len = 0;
            arr->get_Length(&len);
            for (int i = 0; i < len && !best; ++i) {
                IUIAutomationElement *el = nullptr;
                if (FAILED(arr->GetElement(i, &el)) || !el) continue;
                BSTR cls = nullptr;
                el->get_CurrentClassName(&cls);
                bool isNormalBtn = cls && !wcscmp(cls, L"SystemTray.NormalButton");
                if (cls) SysFreeString(cls);
                if (!isNormalBtn) {
                    el->Release();
                    continue;
                }
                if (raw) {
                    IUIAutomationElement *ch = nullptr;
                    if (SUCCEEDED(raw->GetFirstChildElement(el, &ch))) {
                        while (ch && !best) {
                            BSTR nm = nullptr;
                            ch->get_CurrentName(&nm);
                            if (nm && nm[0] && !nm[1] && isChevronGlyph(nm[0])) {
                                best = el;
                                best->AddRef();
                            }
                            if (nm) SysFreeString(nm);
                            IUIAutomationElement *nxt = nullptr;
                            raw->GetNextSiblingElement(ch, &nxt);
                            ch->Release();
                            ch = nxt;
                        }
                        if (ch) ch->Release();
                    }
                }
                if (!best) {
                    RECT rc{};
                    BSTR nm = nullptr;
                    el->get_CurrentBoundingRectangle(&rc);
                    el->get_CurrentName(&nm);
                    bool multiLine = nm && (wcschr(nm, L'\n') || wcschr(nm, L'\r'));
                    if (nm) SysFreeString(nm);
                    if (!multiLine && rc.right > rc.left && rc.left < fallbackLeft) {
                        if (fallback) fallback->Release();
                        fallback = el;
                        fallback->AddRef();
                        fallbackLeft = rc.left;
                    }
                }
                el->Release();
            }
            arr->Release();
        }
        if (cond) cond->Release();
        if (raw) raw->Release();
        root->Release();

        if (best) {
            if (fallback) fallback->Release();
            return best;
        }
        return fallback;
    }

    void appendResolvedItem(const wstring &rawName, bool promoted, bool win10Classic, int idx, vector<TrayItem> &out) {
        TrayItem item;
        item.rawName = rawName;
        parseTrayLabel(item.rawName, item.name, item.tooltip);
        item.promoted = promoted;
        item.win10Classic = win10Classic;
        item.uiaIndex = idx;
        item.key = (promoted ? L"p:" : L"o:") + num(idx) + L":" + item.name;
        wstring lowerN = TrayIconResolver::lowerCopy(item.name + L" " + item.rawName);
        item.glyph = semanticGlyph(lowerN);
        item.exePath = resolver.matchExe(item.name, item.rawName);
        item.icon = resolver.loadIcon(item.exePath);
        out.push_back(std::move(item));
    }

    void collectWin11NotifyItems(HWND containerHwnd, bool promoted, vector<TrayItem> &out) {
        if (!uia || !containerHwnd || !IsWindow(containerHwnd)) return;
        HWND bridge = findTrayBridge(containerHwnd);
        IUIAutomationElement *root = nullptr;
        if (FAILED(uia->ElementFromHandle(bridge ? bridge : containerHwnd, &root)) || !root) return;

        IUIAutomationCondition *cond = nullptr;
        VARIANT v{};
        v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(L"NotifyItemIcon");
        uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, &cond);
        SysFreeString(v.bstrVal);

        IUIAutomationElementArray *arr = nullptr;
        if (cond && SUCCEEDED(root->FindAll(TreeScope_Descendants, cond, &arr)) && arr) {
            int len = 0;
            arr->get_Length(&len);
            for (int i = 0; i < len; ++i) {
                if (stopping) break;
                IUIAutomationElement *el = nullptr;
                if (FAILED(arr->GetElement(i, &el)) || !el) continue;
                BSTR nm = nullptr;
                el->get_CurrentName(&nm);
                wstring raw = nm ? wstring(nm) : wstring();
                if (nm) SysFreeString(nm);
                appendResolvedItem(raw, promoted, false, i, out);
                el->Release();
            }
            arr->Release();
        }
        if (cond) cond->Release();
        root->Release();
    }

    // Pure UIA enumeration of Windows 10 ToolbarWindow32 notification buttons (zero ReadProcessMemory).
    void collectWin10ToolbarItems(HWND toolbarHwnd, bool promoted, vector<TrayItem> &out) {
        if (!uia || !toolbarHwnd || !IsWindow(toolbarHwnd)) return;
        IUIAutomationElement *root = nullptr;
        if (FAILED(uia->ElementFromHandle(toolbarHwnd, &root)) || !root) return;

        IUIAutomationCondition *cond = nullptr;
        VARIANT v{};
        v.vt = VT_I4;
        v.lVal = UIA_ButtonControlTypeId;
        uia->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &cond);

        IUIAutomationElementArray *arr = nullptr;
        if (cond && SUCCEEDED(root->FindAll(TreeScope_Children, cond, &arr)) && arr) {
            int len = 0;
            arr->get_Length(&len);
            for (int i = 0; i < len; ++i) {
                if (stopping) break;
                IUIAutomationElement *el = nullptr;
                if (FAILED(arr->GetElement(i, &el)) || !el) continue;
                BSTR nm = nullptr;
                el->get_CurrentName(&nm);
                wstring raw = nm ? wstring(nm) : wstring();
                if (nm) SysFreeString(nm);
                appendResolvedItem(raw, promoted, true, i, out);
                el->Release();
            }
            arr->Release();
        }
        if (cond) cond->Release();
        root->Release();
    }

    void hydrateWin11OverflowOffscreen() {
        if (!uia || !hasWin11XamlTray() || FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr)) return;
        IUIAutomationElement *chev = findChevronElement();
        if (!chev) return;
        IUIAutomationInvokePattern *inv = nullptr;
        if (SUCCEEDED(chev->GetCurrentPatternAs(UIA_InvokePatternId, IID_IUIAutomationInvokePattern, (void **)&inv)) && inv) {
            hydrating = true;
            if (SUCCEEDED(inv->Invoke())) {
                HWND ov = nullptr;
                Ticks end = now() + 260;
                while (!stopping && now() < end) {
                    MSG msg{};
                    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                    ov = FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr);
                    if (ov && IsWindowVisible(ov)) {
                        SetWindowPos(ov, HWND_BOTTOM, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
                        break;
                    }
                    Sleep(5);
                }
                if (ov) {
                    // Close cleanly so Explorer keeps TopLevelWindowForOverflowXamlIsland cached in hidden state.
                    inv->Invoke();
                    Ticks closeEnd = now() + 220;
                    while (!stopping && IsWindowVisible(ov) && now() < closeEnd) {
                        MSG msg{};
                        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                            TranslateMessage(&msg);
                            DispatchMessageW(&msg);
                        }
                        Sleep(6);
                    }
                }
            }
            inv->Release();
            hydrating = false;
        }
        chev->Release();
    }

    void doScan(bool afterHydrate = false) {
        if (!uia || stopping) return;
        resolver.refreshRegistryIfNeeded();
        resolver.refreshProcesses();

        auto snap = std::make_unique<TraySnapshot>();
        bool xaml11 = hasWin11XamlTray();
        snap->win10Mode = !xaml11;

        if (xaml11) {
            IUIAutomationElement *chev = findChevronElement();
            snap->hasChevron = (chev != nullptr);
            if (chev) chev->Release();

            HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
            collectWin11NotifyItems(tray, true, snap->items);
            snap->promotedCount = int(snap->items.size());

            HWND ov = FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr);
            if (ov) collectWin11NotifyItems(ov, false, snap->items);
            snap->overflowCount = int(snap->items.size()) - snap->promotedCount;
        } else {
            HWND btn = findWin10ChevronBtn();
            snap->hasChevron = (btn != nullptr);

            HWND promTb = findWin10Toolbar(false);
            if (promTb) collectWin10ToolbarItems(promTb, true, snap->items);
            snap->promotedCount = int(snap->items.size());

            HWND ovTb = findWin10Toolbar(true);
            if (ovTb) collectWin10ToolbarItems(ovTb, false, snap->items);
            snap->overflowCount = int(snap->items.size()) - snap->promotedCount;
        }

        win10TrayMode = snap->win10Mode;
        hasChevronFlag = snap->hasChevron;
        promotedItemCount = snap->promotedCount;
        overflowItemCount = snap->overflowCount;
        totalCount = int(snap->items.size());
        {
            std::lock_guard<std::mutex> g(lock);
            snap->revision = ++revision;
            latest = std::move(snap);
        }
        if (target) PostMessageW(target, wmSysTray, afterHydrate ? 4 : 3, 0);
    }

    void doOpenOverflow(int ax, int ay) {
        HWND ov = findOverflowHwnd();
        anchorX = ax;
        anchorTopY = ay;
        anchorActive = true;
        anchorUntil = now() + 1000;
        if (ov && IsWindowVisible(ov)) {
            overflowOpen = true;
            positionOverflowWindow(ov);
            if (target) PostMessageW(target, wmSysTray, 1, 0);
            return;
        }

        bool invoked = false;
        if (hasWin11XamlTray()) {
            IUIAutomationElement *chev = findChevronElement();
            if (chev) {
                IUIAutomationInvokePattern *inv = nullptr;
                if (SUCCEEDED(chev->GetCurrentPatternAs(UIA_InvokePatternId, IID_IUIAutomationInvokePattern, (void **)&inv)) && inv) {
                    invoked = SUCCEEDED(inv->Invoke());
                    inv->Release();
                }
                chev->Release();
            }
        } else {
            if (HWND btn = findWin10ChevronBtn()) {
                SendMessageTimeoutW(btn, BM_CLICK, 0, 0, SMTO_ABORTIFHUNG, 150, nullptr);
                invoked = true;
            }
        }

        if (!invoked) {
            anchorActive = false;
            doScan();
            if (target) PostMessageW(target, wmSysTray, 2, MAKELPARAM(ax, ay));
            return;
        }
        Ticks end = now() + 260;
        while (!stopping && now() < end) {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            ov = findOverflowHwnd();
            if (ov && IsWindowVisible(ov)) {
                overflowOpen = true;
                positionOverflowWindow(ov);
                if (target) PostMessageW(target, wmSysTray, 1, 0);
                break;
            }
            Sleep(6);
        }
    }

    void doCloseOverflow() {
        anchorActive = false;
        HWND ov = findOverflowHwnd();
        if (!ov || !IsWindowVisible(ov)) {
            overflowOpen = false;
            if (target) PostMessageW(target, wmSysTray, 0, 0);
            return;
        }
        if (hasWin11XamlTray()) {
            IUIAutomationElement *chev = findChevronElement();
            if (chev) {
                IUIAutomationInvokePattern *inv = nullptr;
                if (SUCCEEDED(chev->GetCurrentPatternAs(UIA_InvokePatternId, IID_IUIAutomationInvokePattern, (void **)&inv)) && inv) {
                    inv->Invoke();
                    inv->Release();
                }
                chev->Release();
                return;
            }
        } else if (HWND btn = findWin10ChevronBtn()) {
            SendMessageTimeoutW(btn, BM_CLICK, 0, 0, SMTO_ABORTIFHUNG, 150, nullptr);
            return;
        }
        ShowWindow(ov, SW_HIDE);
    }

    void doActivateWin10Item(bool promoted, int uiaIndex, const wstring &expectedName, bool rightClick) {
        if (!uia) return;
        HWND tb = findWin10Toolbar(!promoted);
        if (!tb || !IsWindow(tb)) return;
        IUIAutomationElement *root = nullptr;
        if (FAILED(uia->ElementFromHandle(tb, &root)) || !root) return;

        IUIAutomationCondition *cond = nullptr;
        VARIANT v{};
        v.vt = VT_I4;
        v.lVal = UIA_ButtonControlTypeId;
        uia->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &cond);

        IUIAutomationElementArray *arr = nullptr;
        if (cond && SUCCEEDED(root->FindAll(TreeScope_Children, cond, &arr)) && arr) {
            int len = 0;
            arr->get_Length(&len);
            IUIAutomationElement *chosen = nullptr;
            if (!expectedName.empty()) {
                for (int i = 0; i < len && !chosen; ++i) {
                    IUIAutomationElement *el = nullptr;
                    if (FAILED(arr->GetElement(i, &el)) || !el) continue;
                    BSTR nm = nullptr;
                    el->get_CurrentName(&nm);
                    if (nm && expectedName == nm) {
                        chosen = el;
                        chosen->AddRef();
                    }
                    if (nm) SysFreeString(nm);
                    el->Release();
                }
            }
            if (!chosen && uiaIndex >= 0 && uiaIndex < len) arr->GetElement(uiaIndex, &chosen);
            if (chosen) {
                RECT rc{};
                bool hasRect = SUCCEEDED(chosen->get_CurrentBoundingRectangle(&rc)) && rc.right > rc.left && rc.bottom > rc.top;
                if (rightClick && hasRect) {
                    POINT pt{(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2};
                    POINT client = pt;
                    ScreenToClient(tb, &client);
                    LPARAM lp = MAKELPARAM(client.x, client.y);
                    PostMessageW(tb, WM_RBUTTONDOWN, MK_RBUTTON, lp);
                    PostMessageW(tb, WM_RBUTTONUP, 0, lp);
                } else {
                    IUIAutomationInvokePattern *inv = nullptr;
                    bool did = false;
                    if (SUCCEEDED(chosen->GetCurrentPatternAs(UIA_InvokePatternId, IID_IUIAutomationInvokePattern, (void **)&inv)) && inv) {
                        did = SUCCEEDED(inv->Invoke());
                        inv->Release();
                    }
                    if (!did && hasRect) {
                        POINT client{(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2};
                        ScreenToClient(tb, &client);
                        LPARAM lp = MAKELPARAM(client.x, client.y);
                        PostMessageW(tb, WM_LBUTTONDOWN, MK_LBUTTON, lp);
                        PostMessageW(tb, WM_LBUTTONUP, 0, lp);
                    }
                }
                chosen->Release();
            }
            arr->Release();
        }
        if (cond) cond->Release();
        root->Release();
    }

    void doInvokeItem(bool promoted, bool win10Classic, int uiaIndex, const wstring &expectedName,
                      bool rightClick, int ax, int ay) {
        if (!uia) return;
        if (win10Classic || !hasWin11XamlTray()) {
            doActivateWin10Item(promoted, uiaIndex, expectedName, rightClick);
            return;
        }
        if (rightClick) {
            // Win11 XAML NotifyItemIcon exposes InvokePattern (left-click) only; open native overflow
            // anchored at the same spot so the user gets full genuine right-click context menus.
            doOpenOverflow(ax, ay);
            return;
        }
        HWND container = promoted ? FindWindowW(L"Shell_TrayWnd", nullptr)
                                  : FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr);
        if (!container) return;
        HWND bridge = findTrayBridge(container);
        IUIAutomationElement *root = nullptr;
        if (FAILED(uia->ElementFromHandle(bridge ? bridge : container, &root)) || !root) return;

        IUIAutomationCondition *cond = nullptr;
        VARIANT v{};
        v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(L"NotifyItemIcon");
        uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, &cond);
        SysFreeString(v.bstrVal);

        IUIAutomationElementArray *arr = nullptr;
        if (cond && SUCCEEDED(root->FindAll(TreeScope_Descendants, cond, &arr)) && arr) {
            int len = 0;
            arr->get_Length(&len);
            IUIAutomationElement *chosen = nullptr;
            if (!expectedName.empty()) {
                for (int i = 0; i < len && !chosen; ++i) {
                    IUIAutomationElement *el = nullptr;
                    if (FAILED(arr->GetElement(i, &el)) || !el) continue;
                    BSTR nm = nullptr;
                    el->get_CurrentName(&nm);
                    if (nm && expectedName == nm) {
                        chosen = el;
                        chosen->AddRef();
                    }
                    if (nm) SysFreeString(nm);
                    el->Release();
                }
            }
            if (!chosen && uiaIndex >= 0 && uiaIndex < len) {
                arr->GetElement(uiaIndex, &chosen);
            }
            if (chosen) {
                IUIAutomationInvokePattern *inv = nullptr;
                if (SUCCEEDED(chosen->GetCurrentPatternAs(UIA_InvokePatternId, IID_IUIAutomationInvokePattern, (void **)&inv)) && inv) {
                    inv->Invoke();
                    inv->Release();
                }
                chosen->Release();
            }
            arr->Release();
        }
        if (cond) cond->Release();
        root->Release();
    }

    void loop() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_IUIAutomation, (void **)&uia))) {
            CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_IUIAutomation, (void **)&uia);
        }
        instance = this;
        HWINEVENTHOOK hkShow = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_HIDE, nullptr, onWinEvent,
                                               0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        HWINEVENTHOOK hkLoc = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, onWinEvent,
                                              0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

        Ticks nextPoll = now() + 350;
        while (!stopping) {
            vector<Command> batch;
            {
                std::lock_guard<std::mutex> g(lock);
                batch.swap(queue);
            }
            for (auto &cmd : batch) {
                if (stopping) break;
                switch (cmd.kind) {
                case CmdKind::Scan:
                    doScan(false);
                    break;
                case CmdKind::HydrateAndScan: {
                    bool didNeed = hasWin11XamlTray() && !FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr);
                    if (didNeed) hydrateWin11OverflowOffscreen();
                    doScan(didNeed);
                    break;
                }
                case CmdKind::OpenOverflow:
                    doOpenOverflow(cmd.anchorX, cmd.anchorTopY);
                    break;
                case CmdKind::CloseOverflow:
                    doCloseOverflow();
                    break;
                case CmdKind::InvokeItem:
                    doInvokeItem(cmd.promoted, cmd.win10Classic, cmd.uiaIndex, cmd.expectedName,
                                 false, cmd.anchorX, cmd.anchorTopY);
                    break;
                case CmdKind::RightClickItem:
                    doInvokeItem(cmd.promoted, cmd.win10Classic, cmd.uiaIndex, cmd.expectedName,
                                 true, cmd.anchorX, cmd.anchorTopY);
                    break;
                default:
                    break;
                }
            }
            if (stopping) break;
            Ticks t = now();
            if (needRescan || t >= nextPoll) {
                needRescan = false;
                doScan();
                nextPoll = now() + 8000;
            }
            Ticks waitMs = nextPoll > now() ? min<Ticks>(nextPoll - now(), 2000) : 0;
            MsgWaitForMultipleObjectsEx(1, &wake, DWORD(waitMs), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            MSG msg{};
            for (int i = 0; i < 64 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++i) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (hkShow) UnhookWinEvent(hkShow);
        if (hkLoc) UnhookWinEvent(hkLoc);
        instance = nullptr;
        resolver.clear();
        if (uia) {
            uia->Release();
            uia = nullptr;
        }
        if (SUCCEEDED(hr)) CoUninitialize();
    }

    void push(Command cmd) {
        if (!wake || stopping) return;
        {
            std::lock_guard<std::mutex> g(lock);
            queue.push_back(std::move(cmd));
        }
        SetEvent(wake);
    }

    void requestScan(bool allowHydrate = false) {
        push({allowHydrate ? CmdKind::HydrateAndScan : CmdKind::Scan});
    }
    void openOverflow(int ax, int ay) { push({CmdKind::OpenOverflow, ax, ay}); }
    void closeOverflow() { push({CmdKind::CloseOverflow}); }
    void invokeItem(const TrayItem &item) {
        push({CmdKind::InvokeItem, 0, 0, item.promoted, item.win10Classic, item.uiaIndex, item.rawName});
    }
    void rightClickItem(const TrayItem &item, int ax, int ay) {
        push({CmdKind::RightClickItem, ax, ay, item.promoted, item.win10Classic, item.uiaIndex, item.rawName});
    }

    std::unique_ptr<TraySnapshot> takeSnapshot() {
        std::lock_guard<std::mutex> g(lock);
        return std::move(latest);
    }

    bool start(HWND h) {
        if (thread) return true;
        target = h;
        stopping = false;
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!wake) return false;
        thread = CreateThread(nullptr, 0, [](void *ctx) -> DWORD {
            static_cast<Engine *>(ctx)->loop();
            return 0;
        }, this, 0, nullptr);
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
        WaitForSingleObject(thread, 3000);
        CloseHandle(thread);
        CloseHandle(wake);
        thread = wake = nullptr;
        overflowOpen = false;
        std::lock_guard<std::mutex> g(lock);
        queue.clear();
        latest.reset();
    }
};

inline Engine engine;
inline vector<TrayItem> items;
inline bool hasChevron = false;

inline void receiveSnapshot() {
    auto snap = engine.takeSnapshot();
    if (!snap) return;
    items.swap(snap->items);
    hasChevron = snap->hasChevron;
}

// Smoked-Obsidian Teto Desk Tray HUD geometry & pure GDI+ painter (testable offscreen + zero-leak).
struct FlyoutMetrics {
    static constexpr int COLS = 5;
    static constexpr int PAD = 14;
    static constexpr int CELL = 48;
    static constexpr int GAP = 6;
    static constexpr int HEADER_H = 42;
    static constexpr int FOOTER_H = 30;
    static constexpr int MAX_SHOW = 30;

    static int width() { return PAD * 2 + COLS * CELL + (COLS - 1) * GAP; } // 292px
    static int height(int itemCount) {
        int shown = clamp(itemCount, 0, MAX_SHOW);
        int rows = shown > 0 ? (shown + COLS - 1) / COLS : 1;
        int bodyH = shown > 0 ? (rows * CELL + (rows - 1) * GAP + 12) : 64;
        return HEADER_H + bodyH + FOOTER_H + 8;
    }
};

inline void paintFlyout(C &c, const vector<TrayItem> &list, int w, int h, int hotId,
                        bool demo = false, float anim = 1.f) {
    float prevAlpha = c.alpha;
    c.alpha = clamp(anim, 0.f, 1.f);

    // Smoked obsidian glass matching Teto Desk Dynamic Island & Dock.
    int a = clamp(int(p.opacity * 2.45f), 216, 248);
    U topC = op(0xff14161c, min(a + 6, 250));
    U botC = op(0xff0b0c10, a);
    c.fade(1.f, 1.f, float(w - 2), float(h - 2), 16.f, topC, botC, true);
    c.box(1.f, 1.f, float(w - 2), float(h - 2), 16.f, 0, 0x32ffffff, 1.f);
    c.hairlineTop(1.f, 1.f, float(w - 2), 16.f, 0x2effffff);

    // Header: Teto mark + title + live count pill + native overflow button + settings gear
    c.tetoMark(16.f, 13.f, 15.f, ac);
    c.tx(tr(L"Трей", L"Tray"), 38.f, 8.f, 64.f, 26.f, 13.5f, fg, 1);

    int total = int(list.size());
    wstring cnt = num(total);
    float cw = max(24.f, ceilf(c.measureW(cnt, 10.5f, FONT_MONO)) + 12.f);
    c.box(80.f, 11.f, cw, 20.f, 6.f, surfRaised, edge);
    c.mono(cnt, 80.f, 11.f, cw, 20.f, 10.5f, muted, 1);

    // Right header actions: native overflow fallback + Windows taskbar settings gear
    float gearX = float(w - 40);
    c.hit(A_TRAY_SETTINGS, gearX, 8.f, 26.f, 26.f);
    bool gearHot = (hotId == A_TRAY_SETTINGS);
    if (gearHot) c.box(gearX, 8.f, 26.f, 26.f, 7.f, op(fg, 22), edgeHi);
    c.ic(0xe713, gearX + 13.f, 21.f, 12.5f, gearHot ? fg : muted);

    float natW = 104.f;
    float natX = gearX - natW - 6.f;
    c.hit(A_TRAY_NATIVE, natX, 8.f, natW, 26.f);
    bool natHot = (hotId == A_TRAY_NATIVE);
    c.box(natX, 8.f, natW, 26.f, 7.f, natHot ? surfRaisedHi : surfRaised, natHot ? edgeHi : edge);
    c.ic(0xe8a7, natX + 14.f, 21.f, 11.f, natHot ? ac : muted);
    c.tx(tr(L"Меню трея", L"Tray menu"), natX + 24.f, 8.f, natW - 28.f, 26.f, 11.f, natHot ? fg : muted, 1);

    c.line(14.f, float(FlyoutMetrics::HEADER_H), float(w - 14), float(FlyoutMetrics::HEADER_H), 0x18ffffff, 1.f);

    // Body: 5-column icon grid
    int shown = min(total, FlyoutMetrics::MAX_SHOW);
    int hoveredItem = -1;
    if (shown == 0) {
        c.tx(tr(L"Значки трея ещё не загружены", L"Tray icons are still loading"), 16.f, float(FlyoutMetrics::HEADER_H + 14), float(w - 32), 20.f, 12.5f, muted, 0, 1);
        c.tx(tr(L"Нажмите «Меню трея» или откройте настройки", L"Choose Tray menu or open Settings"), 16.f, float(FlyoutMetrics::HEADER_H + 36), float(w - 32), 18.f, 11.f, dim, 0, 1);
    } else {
        float y0 = float(FlyoutMetrics::HEADER_H + 8);
        for (int i = 0; i < shown; ++i) {
            int col = i % FlyoutMetrics::COLS;
            int row = i / FlyoutMetrics::COLS;
            float cx = float(FlyoutMetrics::PAD + col * (FlyoutMetrics::CELL + FlyoutMetrics::GAP));
            float cy = y0 + float(row * (FlyoutMetrics::CELL + FlyoutMetrics::GAP));
            int id = A_TRAY_ITEM + i;
            c.hit(id, cx, cy, float(FlyoutMetrics::CELL), float(FlyoutMetrics::CELL));
            bool hot = (hotId == id) || (demo && i == 1);
            if (hot) hoveredItem = i;
            float mx = cx + FlyoutMetrics::CELL * .5f;
            float my = cy + FlyoutMetrics::CELL * .5f;
            if (hot) c.radialGlow(mx, my, 24.f, op(ac, 40));
            c.box(cx, cy, float(FlyoutMetrics::CELL), float(FlyoutMetrics::CELL), 10.f,
                  hot ? 0x26ffffff : 0x0cffffff,
                  hot ? 0x3cffffff : 0x10ffffff);
            const auto &it = list[i];
            if (it.icon && it.icon->img) {
                c.img(it.icon->img.get(), mx - 12.f, my - 12.f, 24.f, 24.f);
            } else {
                c.ic(it.glyph, mx, my, 17.f, hot ? fg : muted);
            }
            if (it.promoted) {
                c.circle(cx + FlyoutMetrics::CELL - 7.f, cy + 7.f, 2.2f, ac);
            }
        }
    }

    // Footer: hovered item tooltip or usage hint
    float footY = float(h - FlyoutMetrics::FOOTER_H - 2);
    c.line(14.f, footY, float(w - 14), footY, 0x16ffffff, 1.f);
    if (hoveredItem >= 0 && hoveredItem < shown) {
        c.circle(20.f, footY + FlyoutMetrics::FOOTER_H * .5f, 2.5f, ac);
        c.tx(list[hoveredItem].tooltip, 30.f, footY, float(w - 44), float(FlyoutMetrics::FOOTER_H), 11.5f, fg, 1);
    } else if (hotId == A_TRAY_NATIVE) {
        c.tx(tr(L"Открыть системный трей Windows", L"Open the Windows system tray"), 16.f, footY, float(w - 32), float(FlyoutMetrics::FOOTER_H), 11.f, muted);
    } else if (hotId == A_TRAY_SETTINGS) {
        c.tx(tr(L"Настройки значков трея Windows", L"Windows tray icon settings"), 16.f, footY, float(w - 32), float(FlyoutMetrics::FOOTER_H), 11.f, muted);
    } else {
        c.tx(tr(L"ЛКМ — открыть · ПКМ — меню приложения", L"Click to open · Right-click for app menu"), 16.f, footY, float(w - 32), float(FlyoutMetrics::FOOTER_H), 11.f, dim);
    }
    c.alpha = prevAlpha;
}

struct FlyoutWindow {
    static constexpr float OPEN_DUR_MS = 140.f;
    HWND hwnd = nullptr;
    Surface surf;
    Buttons btns;
    bool visible = false;
    bool animating = false;
    Ticks openAt = 0;
    int anchorX = 0, anchorTopY = 0;
    int lw = 0, lh = 0;
    float z = 1.f;
    Ticks lastHiddenAt = 0;

    float popT() const {
        if (!animating || motion.instant) return 1.f;
        float raw = clamp(float(now() - openAt) / OPEN_DUR_MS, 0.f, 1.f);
        return MotionEngine::easeOut(raw);
    }

    void paint() {
        if (!hwnd || !visible) return;
        z = max(0.75f, ds);
        lw = FlyoutMetrics::width();
        lh = FlyoutMetrics::height(int(items.size()));
        int pw = int(ceilf(lw * z)), ph = int(ceilf(lh * z));
        HMONITOR mon = MonitorFromPoint(POINT{anchorX, anchorTopY}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        RECT bounds{0, 0, sw > 0 ? sw : GetSystemMetrics(SM_CXSCREEN), sh > 0 ? sh : GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(mon, &mi)) bounds = mi.rcMonitor;
        POINT pos = clampPopupPos(anchorX, anchorTopY, pw, ph, bounds, 8);
        float t = popT();
        int riseY = int(roundf((1.f - t) * 8.f * z));
        surf.reset(pw, ph);
        if (!surf.bitmap) return;
        {
            C c(surf.bitmap.get(), z, &btns, 0, DOCK);
            paintFlyout(c, items, lw, lh, btns.hot, false, t);
        }
        surf.present(hwnd, pos.x, pos.y + riseY, -1);
        if (!IsWindowVisible(hwnd)) {
            SetWindowPos(hwnd, HWND_TOPMOST, pos.x, pos.y + riseY, pw, ph, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        }
        if (animating && t >= 0.998f) {
            animating = false;
            KillTimer(hwnd, 1);
        }
    }

    void show(int ax, int ay) {
        if (testing || closing) return;
        anchorX = ax;
        anchorTopY = ay;
        engine.closeOverflow();
        engine.requestScan(true);
        if (!hwnd) {
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                   L"TetoDesk.TrayFlyout.1", L"Teto Desk Tray", WS_POPUP,
                                   0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
        }
        if (!hwnd) return;
        btns = Buttons{};
        visible = true;
        openAt = now();
        animating = !motion.instant;
        paint();
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        if (animating) SetTimer(hwnd, 1, 16, nullptr);
        SetForegroundWindow(hwnd);
        motion.dockNeedsPaint = true;
    }

    void hide() {
        if (!visible) return;
        visible = false;
        animating = false;
        lastHiddenAt = now();
        btns = Buttons{};
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 1);
            ShowWindow(hwnd, SW_HIDE);
        }
        surf.reset();
        motion.dockNeedsPaint = true;
    }

    void destroy() {
        visible = false;
        animating = false;
        btns = Buttons{};
        surf.reset();
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
        }
        hwnd = nullptr;
    }
};

inline FlyoutWindow flyout;

// --- Custom Smoked-Obsidian Right-Click HUD Context Menu for Tray Items (`TetoDesk.TrayCtx.1`) ---
inline bool isProtectedSystemProcess(const wstring &lowerBase) {
    static const wchar_t *kProtected[] = {
        L"explorer", L"dwm", L"csrss", L"lsass", L"wininit", L"winlogon",
        L"services", L"smss", L"system", L"svchost", L"sihost",
        L"shellexperiencehost", L"startmenuexperiencehost", L"runtimebroker",
        L"applicationframehost", L"securityhealthsystray", L"ctfmon",
        L"searchhost", L"textinputhost"
    };
    for (auto *pName : kProtected) {
        if (lowerBase == pName) return true;
    }
    return false;
}

inline wstring inferTrayProcBase(const TrayItem &item) {
    if (!item.exePath.empty()) return TrayIconResolver::lowerCopy(baseName(item.exePath));
    wstring ln = TrayIconResolver::lowerCopy(item.name);
    wstring lr = TrayIconResolver::lowerCopy(item.rawName);
    static const struct { const wchar_t *needle; const wchar_t *proc; } kAliases[] = {
        {L"teto desk", L"tetodesk"},
        {L"диспетчер задач", L"taskmgr"},
        {L"task manager", L"taskmgr"},
        {L"riot vanguard", L"vgtray"},
        {L"wallpaper engine", L"wallpaper64"},
        {L"telegram", L"telegram"},
        {L"discord", L"discord"},
        {L"steam", L"steam"},
        {L"powertoys", L"powertoys"},
        {L"translucenttb", L"translucenttb"},
        {L"proxifier", L"proxifier"},
        {L"overwolf", L"overwolf"},
        {L"signalrgb", L"signalrgb"},
        {L"chatgpt", L"chatgpt"},
        {L"tg ws proxy", L"tgwsproxy_windows"},
        {L"msi center", L"msi center"},
        {L"nvidia", L"nvidia overlay"},
        {L"happ", L"happ"},
        {L"spotify", L"spotify"},
        {L"obs", L"obs64"},
        {L"onedrive", L"onedrive"},
    };
    for (auto &a : kAliases) {
        if (ln.find(a.needle) != wstring::npos || lr.find(a.needle) != wstring::npos) return a.proc;
    }
    return {};
}

inline vector<DWORD> findTrayPids(const TrayItem &item, bool &isSystemOut) {
    vector<DWORD> pids;
    isSystemOut = false;
    wstring targetExe = TrayIconResolver::lowerCopy(item.exePath);
    wstring targetBase = inferTrayProcBase(item);
    if (targetBase.empty() && targetExe.empty()) {
        wstring ln = TrayIconResolver::lowerCopy(item.name);
        if (ln.find(L"безопасность") != wstring::npos || ln.find(L"security") != wstring::npos ||
            ln.find(L"bluetooth") != wstring::npos || ln.find(L"извлечение") != wstring::npos ||
            ln.find(L"safely remove") != wstring::npos)
            isSystemOut = true;
        return pids;
    }
    if (!targetBase.empty() && isProtectedSystemProcess(targetBase)) {
        isSystemOut = true;
        return pids;
    }
    DWORD selfPid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == 0 || pe.th32ProcessID == selfPid) continue;
            wstring bn = TrayIconResolver::lowerCopy(baseName(pe.szExeFile));
            bool matched = (!targetBase.empty() && bn == targetBase);
            if (matched && !targetExe.empty()) {
                matched=false;
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                if (hp) {
                    wstring ip = TrayIconResolver::lowerCopy(taskbar::imagePath(hp));
                    CloseHandle(hp);
                    matched = ip == targetExe;
                }
            }
            if (matched) pids.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pids;
}

constexpr UINT wmTrayCloseResult=WM_APP+114;
inline void closeTrayAppAsync(const TrayItem &item, bool forceKill) {
    if (testing) return;
    struct CloseJob { TrayItem item; bool forceKill; HWND owner; };
    auto *job = new CloseJob{item, forceKill, mainWnd};
    HANDLE th = CreateThread(nullptr, 0, [](void *raw) -> DWORD {
        std::unique_ptr<CloseJob> j(static_cast<CloseJob *>(raw));
        bool system=false, sent=false;
        auto pids=findTrayPids(j->item,system);
        if (!system && !pids.empty() && !j->forceKill) {
            // "Close" must leave save dialogs, user cancellation and tray preferences intact.
            struct Targets {const vector<DWORD> &ids; bool sent=false;} targets{pids};
            EnumWindows([](HWND h,LPARAM lp)->BOOL {
                auto &ctx=*reinterpret_cast<Targets*>(lp);
                DWORD pid=0;
                GetWindowThreadProcessId(h,&pid);
                if (std::find(ctx.ids.begin(),ctx.ids.end(),pid)==ctx.ids.end()) return TRUE;
                AppWindow win;
                if(taskbar::taskWindow(h,win) && win.ownerPid==pid &&
                   taskbar::requestClose(win)==taskbar::CloseResult::Posted)ctx.sent=true;
                return TRUE;
            },LPARAM(&targets));
            sent=targets.sent;
        } else if (!system && j->forceKill && !j->item.exePath.empty()) {
            // Explicit End task only, after confirmation. Recheck the path on the same handle.
            for(DWORD pid:pids) {
                HANDLE hp=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_TERMINATE,FALSE,pid);
                if(!hp)continue;
                if(!_wcsicmp(taskbar::imagePath(hp).c_str(),j->item.exePath.c_str()))
                    sent |= TerminateProcess(hp,0)!=FALSE;
                CloseHandle(hp);
            }
        }
        PostMessageW(j->owner,wmTrayCloseResult,sent,0);
        return 0;
    }, job, 0, nullptr);
    if (th) CloseHandle(th);
    else {delete job;PostMessageW(mainWnd,wmTrayCloseResult,0,0);}
}

struct ContextMenuMetrics {
    static constexpr int W = 248;
    static constexpr int PAD = 10;
    static constexpr int HEADER_H = 44;
    static constexpr int ROW_H = 34;
    static constexpr int ROW_GAP = 3;
    static constexpr int SEP_H = 11;

    static int height(bool isTeto, bool canClose, bool isSystem) {
        int rows = isTeto ? 4 : (canClose && !isSystem ? 4 : 3);
        return HEADER_H + PAD + rows * ROW_H + (rows - 1) * ROW_GAP + SEP_H + PAD;
    }
};

inline void paintContextMenu(C &c, const TrayItem &item, bool isTeto, bool canClose, bool isSystem,
                             bool pausedState, bool zenState, int w, int h, int hotId, float anim = 1.f) {
    float prevA = c.alpha;
    c.alpha = clamp(anim, 0.f, 1.f);

    int a = clamp(int(p.opacity * 2.48f), 226, 252);
    U topC = op(0xff161820, min(a + 6, 254));
    U botC = op(0xff0b0c10, a);
    c.fade(1.f, 1.f, float(w - 2), float(h - 2), 14.f, topC, botC, true);
    c.box(1.f, 1.f, float(w - 2), float(h - 2), 14.f, 0, 0x38ffffff, 1.f);
    c.hairlineTop(1.f, 1.f, float(w - 2), 14.f, 0x30ffffff);

    // Header: app icon + name + status badge
    if (isTeto) {
        c.tetoMark(14.f, 14.f, 15.f, ac);
    } else if (item.icon && item.icon->img) {
        c.img(item.icon->img.get(), 14.f, 13.f, 18.f, 18.f);
    } else {
        c.ic(item.glyph, 23.f, 22.f, 14.f, ac);
    }
    wstring badge = isTeto ? L"Teto" : (isSystem ? tr(L"Система", L"System") : tr(L"В трее", L"In tray"));
    float bw = max(46.f, ceilf(c.measureW(badge, 10.f, FONT_MONO)) + 12.f);
    c.tx(item.name.empty() ? tr(L"Приложение", L"Application") : item.name, 39.f, 10.f, float(w) - 52.f - bw, 24.f, 12.5f, fg, 1);
    c.box(float(w) - bw - 12.f, 13.f, bw, 18.f, 6.f, isTeto ? op(ac, 40) : surfRaised,
          isTeto ? op(ac, 140) : edge);
    c.mono(badge, float(w) - bw - 12.f, 13.f, bw, 18.f, 9.5f, isTeto ? ac : muted, 1);

    c.line(12.f, float(ContextMenuMetrics::HEADER_H), float(w - 12), float(ContextMenuMetrics::HEADER_H),
           0x18ffffff, 1.f);

    float y = float(ContextMenuMetrics::HEADER_H + ContextMenuMetrics::PAD - 2);
    auto drawRow = [&](int id, wchar_t glyph, const wstring &label, bool danger = false, bool disabled = false) {
        float rx = float(ContextMenuMetrics::PAD);
        float rw = float(w - ContextMenuMetrics::PAD * 2);
        float rh = float(ContextMenuMetrics::ROW_H);
        if (!disabled) c.hit(id, rx, y, rw, rh);
        bool hot = !disabled && (hotId == id);
        if (hot) {
            if (danger) {
                c.radialGlow(rx + rw * .5f, y + rh * .5f, rw * .45f, op(ac, 36));
                c.box(rx, y, rw, rh, 9.f, op(ac, 54), op(ac, 168));
            } else {
                c.box(rx, y, rw, rh, 9.f, 0x22ffffff, 0x36ffffff);
            }
        }
        U icCol = disabled ? dim : (danger ? (hot ? fg : ac) : (hot ? ac : muted));
        U txCol = disabled ? dim : (danger ? (hot ? fg : mix(fg, ac, 0.45f)) : (hot ? fg : 0xe4ededed));
        c.ic(glyph, rx + 17.f, y + rh * .5f, 13.5f, icCol);
        c.tx(label, rx + 34.f, y, rw - 42.f, rh, 12.5f, txCol, hot ? 1 : 0);
        y += rh + float(ContextMenuMetrics::ROW_GAP);
    };
    auto drawSep = [&]() {
        y += 3.f;
        c.line(14.f, y, float(w - 14), y, 0x1affffff, 1.f);
        y += float(ContextMenuMetrics::SEP_H - 3);
    };

    if (isTeto) {
        drawRow(A_TRAY_CTX_OPEN, 0xe8a7, tr(L"Открыть студию", L"Open studio"));
        drawRow(A_TRAY_CTX_TETO_PAUSE, pausedState ? 0xe768 : 0xe769,
                pausedState ? tr(L"Возобновить эффекты", L"Resume effects") : tr(L"Пауза эффектов", L"Pause effects"));
        drawRow(A_TRAY_CTX_TETO_ZEN, 0xe708, zenState ? tr(L"Выйти из режима дзен", L"Exit Zen mode") : tr(L"Режим дзен", L"Zen mode"));
        drawSep();
        drawRow(A_TRAY_CTX_TETO_EXIT, 0xe7e8, tr(L"Выйти из Teto Desk", L"Quit TetoDesk"), true);
    } else {
        drawRow(A_TRAY_CTX_OPEN, 0xe8a7, tr(L"Открыть приложение", L"Open app"));
        drawRow(A_TRAY_CTX_NATIVE, 0xe712, tr(L"Меню приложения (Win)", L"Windows app menu"));
        drawSep();
        drawRow(A_TRAY_CTX_CLOSE, 0xe8bb, tr(L"Закрыть приложение", L"Close app"), true, !canClose || isSystem);
        if (canClose && !isSystem && !item.exePath.empty()) {
            drawRow(A_TRAY_CTX_KILL, 0xe7e8, tr(L"Завершить процесс", L"End task"), true);
        }
    }
    c.alpha = prevA;
}

struct ContextMenuWindow {
    static constexpr float OPEN_DUR_MS = 110.f;
    HWND hwnd = nullptr;
    Surface surf;
    Buttons btns;
    TrayItem item;
    bool visible = false;
    bool animating = false;
    bool isTeto = false;
    bool canClose = false;
    bool isSystem = false;
    Ticks openAt = 0;
    int screenX = 0, screenY = 0;
    int flyoutAnchorX = 0, flyoutAnchorY = 0;
    int lw = 0, lh = 0;
    float z = 1.f;

    float popT() const {
        if (!animating || motion.instant) return 1.f;
        return MotionEngine::easeOut(clamp(float(now() - openAt) / OPEN_DUR_MS, 0.f, 1.f));
    }

    void paint() {
        if (!hwnd || !visible) return;
        z = max(0.75f, ds);
        lw = ContextMenuMetrics::W;
        lh = ContextMenuMetrics::height(isTeto, canClose && !item.exePath.empty(), isSystem);
        int pw = int(ceilf(lw * z)), ph = int(ceilf(lh * z));
        HMONITOR mon = MonitorFromPoint(POINT{screenX, screenY}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        RECT bounds{0, 0, sw > 0 ? sw : GetSystemMetrics(SM_CXSCREEN), sh > 0 ? sh : GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(mon, &mi)) bounds = mi.rcMonitor;
        int px = clamp(screenX + 6, int(bounds.left) + 8, max(int(bounds.left) + 8, int(bounds.right) - pw - 8));
        int py = screenY - ph + 12;
        if (py < int(bounds.top) + 8) py = screenY + 6;
        py = clamp(py, int(bounds.top) + 8, max(int(bounds.top) + 8, int(bounds.bottom) - ph - 8));

        float t = popT();
        int riseY = int(roundf((1.f - t) * 6.f * z));
        surf.reset(pw, ph);
        if (!surf.bitmap) return;
        {
            C c(surf.bitmap.get(), z, &btns, 0, DOCK);
            paintContextMenu(c, item, isTeto, canClose, isSystem, paused, zenMode, lw, lh, btns.hot, t);
        }
        surf.present(hwnd, px, py + riseY, -1);
        if (!IsWindowVisible(hwnd)) {
            SetWindowPos(hwnd, HWND_TOPMOST, px, py + riseY, pw, ph, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        }
        if (animating && t >= 0.998f) {
            animating = false;
            KillTimer(hwnd, 1);
        }
    }

    void show(const TrayItem &chosen, int sx, int sy, int fAx, int fAy) {
        if (testing || closing) return;
        item = chosen;
        screenX = sx;
        screenY = sy;
        flyoutAnchorX = fAx;
        flyoutAnchorY = fAy;
        isTeto = !_wcsicmp(chosen.name.c_str(), L"Teto Desk");
        isSystem = false;
        canClose = isTeto;
        if (!isTeto) {
            auto pids = findTrayPids(chosen, isSystem);
            canClose = !pids.empty() && !isSystem;
        }
        HWND owner = (flyout.hwnd && IsWindow(flyout.hwnd)) ? flyout.hwnd : nullptr;
        if (!hwnd) {
            // Strictly WDA_NONE (never SetWindowDisplayAffinity) so NVIDIA Instant Replay stays unbroken.
            // Owned by flyout.hwnd so Win32 Z-order ALWAYS keeps the context menu strictly above the tray flyout.
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                   L"TetoDesk.TrayCtx.1", L"Teto Desk Tray Menu", WS_POPUP,
                                   0, 0, 1, 1, owner, nullptr, inst, nullptr);
        } else if (owner && GetWindow(hwnd, GW_OWNER) != owner) {
            SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner));
        }
        if (!hwnd) return;
        btns = Buttons{};
        visible = true;
        openAt = now();
        animating = !motion.instant;
        paint();
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        if (animating) SetTimer(hwnd, 1, 16, nullptr);
        SetForegroundWindow(hwnd);
    }

    void hide() {
        if (!visible) return;
        visible = false;
        animating = false;
        btns = Buttons{};
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 1);
            ShowWindow(hwnd, SW_HIDE);
        }
        surf.reset();
    }

    void destroy() {
        visible = false;
        animating = false;
        btns = Buttons{};
        surf.reset();
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
        }
        hwnd = nullptr;
    }
};

inline ContextMenuWindow ctxMenu;

inline void hideAll() {
    ctxMenu.hide();
    flyout.hide();
}

inline bool isAnyOpen() {
    return flyout.visible || ctxMenu.visible || engine.isOverflowOpen();
}

inline int cachedCount() {
    int n = int(items.size());
    if (n > 0) return n;
    return engine.totalCount.load();
}

inline wstring buttonTooltip() {
    int n = cachedCount();
    if (n > 0) return fmt(tr(L"Приложения в трее · %d", L"Tray apps · %d"), n);
    return tr(L"Приложения в трее", L"Tray apps");
}

} // namespace systray
