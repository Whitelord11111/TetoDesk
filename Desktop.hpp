#pragma once
#include "Studio.hpp"
#include "Compositor.hpp"
#include "Video.hpp"

constexpr auto mainClass = L"TetoDesk.Studio.1";
constexpr auto tileClass = L"TetoDesk.Layer.1";
constexpr auto screenClass = L"TetoDesk.Stage.1";

HWND desktop = nullptr, defView = nullptr, workerW = nullptr;
bool desktopMenuVisible = false;
struct ScopedModal {
    bool &state;
    bool previous;
    explicit ScopedModal(bool &value) : state(value), previous(std::exchange(value, true)) {}
    ~ScopedModal() { state = previous; }
};

bool raised = false, wallFailed = false, game = false, hiddenDock = false, locked = false, modal = false;
bool dockOverlapped = false;
Ticks dockEdgeSince = 0;
bool lastIconsVisible = false;
Ticks lastSelfWorkAreaAt = 0;
Ticks islandOpenAt = 0;
bool particlesShown = false;
int paintedBg = -1;
wstring paintedPath, paintedVideoPath;
Ticks nextCheck = 0, slowTime = 0, imageTime = 0, soundTime = 0, fxTime = 0, wakeDock = 0, entered = 0, leaving = 0;
int timerRate = 0;
HWND dragging = nullptr;
POINT orig{}, origin{};
bool moved = false;
Surface mainBuf, stageBuf, fxBuf;
Pic stageArt;
bool stageWall = false;
Ticks screenLast = 0, showHint = 0;
int screenIndex = 0;

// DirectComposition per-layer state (owned by desktop-engineer)
LayerTarget layerTargets[WALL];
bool tileUseDComp[NWIN]{};
WallCompositor wallComp;
bool wallUseDComp = false;
bool wallDCompBroken = false;
bool batchingDComp = false;
bool dcompNeedsRebuild = false;
bool bridgeAttached = false;
uint64_t lastWallVideoSeq = 0;
uint64_t lastPreviewVideoSeq = 0;
Ticks wallFadeStart = 0;
bool wallFading = false;
int lastTileX[NWIN]{}, lastTileY[NWIN]{}, lastTileW[NWIN]{}, lastTileH[NWIN]{};
inline volatile LONG gTaskbarHiddenFlag = 0;
inline volatile LONG gWorkAreaExpandedFlag = 0;
inline RECT gOrigWorkArea{};
bool safetyHooksInstalled = false;
inline wchar_t gTaskbarFlagFile[MAX_PATH]{};
inline LPTOP_LEVEL_EXCEPTION_FILTER gPrevExceptionFilter = nullptr;

inline RECT expandedBounds{};
inline HMONITOR expandedPrimary=nullptr;
inline HWND hiddenPrimaryTray=nullptr;

inline const wchar_t *taskbarHiddenFlagPath() {
    if (testing) return nullptr;
    if (gTaskbarFlagFile[0]) return gTaskbarFlagFile;
    if (!folder.empty() && folder.size() + 21 <= std::size(gTaskbarFlagFile)) {
        swprintf(gTaskbarFlagFile, std::size(gTaskbarFlagFile), L"%s\\taskbar-hidden.flag", folder.c_str());
        return gTaskbarFlagFile;
    }
    return nullptr;
}

inline void markTaskbarHiddenFile(bool hidden) {
    const wchar_t *path = taskbarHiddenFlagPath();
    if (!path) return;
    if (hidden) {
        HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    } else {
        DeleteFileW(path);
    }
}

inline bool hasTaskbarHiddenFile() {
    const wchar_t *path = taskbarHiddenFlagPath();
    return path && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// A stored rectangle belongs to the old primary. Never write it into a changed display topology.
bool canRestoreWorkArea(const RECT &original,const RECT &expanded,const RECT &current) {
    return EqualRect(&expanded,&current) && original.right>original.left && original.bottom>original.top &&
        original.left>=current.left && original.top>=current.top &&
        original.right<=current.right && original.bottom<=current.bottom;
}

void restoreWorkArea() {
    if (!InterlockedExchange(&gWorkAreaExpandedFlag,0)) return;
    MONITORINFO mi{sizeof(mi)};
    auto primary=MonitorFromPoint(POINT{},MONITOR_DEFAULTTOPRIMARY);
    if(primary==expandedPrimary && GetMonitorInfoW(primary,&mi) && canRestoreWorkArea(gOrigWorkArea,expandedBounds,mi.rcMonitor) &&
       EqualRect(&expandedBounds,&mi.rcWork)) {
        lastSelfWorkAreaAt=now();
        if(SystemParametersInfoW(SPI_SETWORKAREA,0,&gOrigWorkArea,SPIF_SENDCHANGE))
            area=gOrigWorkArea;
    }
    expandedBounds={};
    expandedPrimary=nullptr;
}
void restoreTaskbarWindows(bool forceShow = false) {
    bool didTray = InterlockedExchange(&gTaskbarHiddenFlag, 0) != 0;
    bool hadMarker = hasTaskbarHiddenFile();
    restoreWorkArea();
    HWND currentTray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (currentTray && ((didTray && hiddenPrimaryTray == currentTray) || (!testing && (forceShow || hadMarker)))) {
        ShowWindow(currentTray, SW_SHOWNA);
    }
    if (didTray || hadMarker || (!testing && forceShow)) markTaskbarHiddenFile(false);
    hiddenPrimaryTray = nullptr;
    gOrigWorkArea = {};
}

void restoreTaskbarOnExit() {
    restoreTaskbarWindows(false);
}

LONG WINAPI taskbarCrashFilter(EXCEPTION_POINTERS *ep) {
    restoreTaskbarWindows(false);
    if (gPrevExceptionFilter && gPrevExceptionFilter != taskbarCrashFilter)
        return gPrevExceptionFilter(ep);
    return EXCEPTION_CONTINUE_SEARCH;
}

struct TaskbarSafetyGuard {
    ~TaskbarSafetyGuard() { restoreTaskbarWindows(false); }
};
inline TaskbarSafetyGuard taskbarSafetyGuard;

bool shellOpen = false;
bool shellYield = false;
HWND lastPanelForeground = nullptr;

// Tracks whether an open Start/Search/Shell menu originated from a fullscreen game.
// Normal desktop / maximized app -> Start keeps TetoDesk Dock active (no Explorer handoff).
// Fullscreen game -> Win / Start / Search yields taskbar & Dock to Windows until the menu closes.
struct ShellYieldState {
    bool yielded = false;
    bool lastGame = false;
    Ticks lastGameAt = 0;
    Ticks nullFgSince = 0;
    static constexpr Ticks GAME_GRACE_MS = 1800;
    static constexpr Ticks NULL_FG_GRACE_MS = 350;

    bool update(bool fullscreen, bool systemMenu, bool onDesktop, bool nullForeground, Ticks nowTick) {
        if (fullscreen) {
            lastGame = true;
            lastGameAt = nowTick;
            yielded = false;
            nullFgSince = 0;
            return false;
        }
        if (systemMenu) {
            nullFgSince = 0;
            if (yielded || lastGame ||
                (lastGameAt && nowTick >= lastGameAt && nowTick - lastGameAt <= GAME_GRACE_MS)) {
                yielded = true;
            }
            lastGame = false;
            return yielded;
        }
        // Hold game-yielded state across brief null-HWND focus gaps (e.g., Start -> Search handoff
        // or fullscreen game -> Alt+Tab / Win-key transition where foreground momentarily becomes NULL).
        if ((yielded || lastGame) && nullForeground) {
            if (!nullFgSince) nullFgSince = nowTick;
            if (nowTick >= nullFgSince && nowTick - nullFgSince <= NULL_FG_GRACE_MS) {
                yielded = true;
                return true;
            }
        }
        nullFgSince = 0;
        yielded = false;
        lastGame = false;
        if (!onDesktop && !nullForeground) lastGameAt = 0;
        return false;
    }

    void reset() {
        yielded = false;
        lastGame = false;
        lastGameAt = 0;
        nullFgSince = 0;
    }
};
inline ShellYieldState shellYieldState;

bool isStartMenuForeground(HWND fgWnd) {
    if (!fgWnd) return false;
    wchar_t cls[64]{};
    GetClassNameW(fgWnd, cls, 64);
    if (!wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"TopLevelWindowForOverflowXamlIsland") ||
        !wcscmp(cls, L"NotifyIconOverflowWindow") || !wcscmp(cls, L"XamlExplorerHostIslandWindow") ||
        !wcscmp(cls, L"MultitaskingViewFrame") || !wcscmp(cls, L"TaskSwitcherWnd") ||
        !wcscmp(cls, L"TaskSwitcherOverlayWnd")) return true;
    if (!wcscmp(cls, L"Windows.UI.Core.CoreWindow")) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fgWnd, &pid);
        if (HANDLE pr = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t path[512]{};
            DWORD n = 512;
            bool isStart = false;
            if (QueryFullProcessImageNameW(pr, 0, path, &n)) {
                wstring bn = baseName(path);
                isStart = !_wcsicmp(bn.c_str(), L"StartMenuExperienceHost") ||
                          !_wcsicmp(bn.c_str(), L"SearchHost") ||
                          !_wcsicmp(bn.c_str(), L"SearchApp") ||
                          !_wcsicmp(bn.c_str(), L"SearchUI") ||
                          !_wcsicmp(bn.c_str(), L"ShellExperienceHost");
            }
            CloseHandle(pr);
            return isStart;
        }
    }
    return false;
}

bool yieldDockToShell() {
    return shellYield && displays::active.primary && replaceBar();
}

void repairDockOrder(HWND h, HWND active, bool changed) {
    if (!h || !dockAbove() || game || locked || showWnd || shellOpen || shellYield || modal) return;
    if (desktopMenuVisible || systray::isAnyOpen() || winPeek.visible || dockOverflowMenu.visible) return;
    if (GetWindowLongPtrW(h,GWL_EXSTYLE) & WS_EX_TOPMOST) {
        // Only challenge an overlapping normal app once on a foreground switch.
        DWORD pid = 0;
        RECT r{};
        if (!changed || !active || !GetWindowThreadProcessId(active,&pid) || pid == GetCurrentProcessId() ||
            !GetWindowRect(h,&r))
            return;
        LONG_PTR activeEx = GetWindowLongPtrW(active, GWL_EXSTYLE);
        if (activeEx & WS_EX_TOOLWINDOW) return;
        wchar_t activeCls[64]{};
        if (GetClassNameW(active, activeCls, 64) && (!wcscmp(activeCls, L"#32768") || !wcscmp(activeCls, L"TetoDesk.Quick.1")))
            return;
        // Sample inside the actual visible bottom pill/bar strip, not the transparent upper tooltip zone.
        int sampleY = max<int>(r.top, r.bottom - max(10, min(22, int(r.bottom - r.top) / 4)));
        HWND hit = WindowFromPoint({(r.left + r.right) / 2, sampleY});
        if (!hit || GetAncestor(hit, GA_ROOT) != active) return;
    }
    SetWindowPos(h, HWND_TOPMOST, 0,0,0,0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER);
}

// Unified ownership predicate: fullscreen game or game-originated Start/Search yields taskbar to Explorer;
// normal Start Menu on desktop or maximized app keeps TetoDesk Dock active.
bool allowReplacement(bool fullscreen, bool gameSystemMenu) {
    return !fullscreen && !gameSystemMenu;
}

bool wantDockSuppressed() {
    return !deskOn() || !p.dock || yieldDockToShell() || (dockAbove() && (game || showWnd || locked));
}

bool wantDockBarFill() {
    return !testing && deskOn() && p.dock && dockAbove() && !dockAuto() && displays::active.primary &&
           replaceBar() && dockOverlapped && !game && !showWnd && !locked && !yieldDockToShell();
}

void syncTaskbar(bool forceRestore = false, bool dockReady = false) {
    diagnostics::Scope trace(diagnostics::Phase::TaskbarSync);
    if (forceRestore || testing || closing) {
        if (forceRestore) shellYieldState.reset();
        shellOpen = false;
        shellYield = false;
        restoreTaskbarWindows(forceRestore && !testing);
        return;
    }
    bool dockAvailable = IsWindow(tiles[DOCK].handle) &&
                         (dockReady || IsWindowVisible(tiles[DOCK].handle) || dockAuto() || showWnd || locked);
    bool wantHide = allowReplacement(game, shellYield) && deskOn() && p.dock &&
                    displays::active.primary && replaceBar() && dockAvailable;
    if (wantHide) {
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!tray) return; // Explorer may not be ready during early login.
        if (gOrigWorkArea.bottom <= gOrigWorkArea.top) {
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &gOrigWorkArea, 0);
            const RECT &mon = displays::active.rect;
            if (tray && gOrigWorkArea.bottom >= mon.bottom) {
                RECT tr{};
                // Ignore 2px auto-hidden taskbar slivers so we never shrink the work area by 2px.
                if (GetWindowRect(tray, &tr) && (tr.bottom - tr.top) >= 20 &&
                    tr.top > mon.top + sh / 2 && tr.top < mon.bottom) {
                    gOrigWorkArea = {mon.left, mon.top, mon.right, tr.top};
                }
            }
        }
        if (IsWindowVisible(tray)) {
            hiddenPrimaryTray = tray;
            InterlockedExchange(&gTaskbarHiddenFlag, 1);
            markTaskbarHiddenFile(true);
            ShowWindow(tray, SW_HIDE);
        }
        // Only change the work area when this instance owns the hidden primary taskbar.
        if(dockAuto() && hiddenPrimaryTray==tray) {
            if(!gWorkAreaExpandedFlag && sw>0 && sh>0 && gOrigWorkArea.bottom>gOrigWorkArea.top) {
                RECT full{0,0,sw,sh};
                lastSelfWorkAreaAt=now();
                if(!EqualRect(&gOrigWorkArea,&full) && SystemParametersInfoW(SPI_SETWORKAREA,0,&full,SPIF_SENDCHANGE)) {
                    expandedBounds=area=full;
                    expandedPrimary=displays::active.h;
                    InterlockedExchange(&gWorkAreaExpandedFlag,1);
                }
            }
        } else restoreWorkArea();
    } else {
        restoreTaskbarWindows(false);
    }
}

// Lightweight focus/panel state diagnostic log (written only on real state transitions; capped at ~64KB).
struct PanelDiagLog {
    HWND lastActive = nullptr, lastCover = nullptr, lastOverlap = nullptr;
    int lastQuns = -1;
    bool lastOnDesk = false, lastGame = false, lastShellOpen = false, lastShellYield = false;
    bool lastCovered = false, lastOverlapped = false, lastBarFill = false, lastPauseNow = false;
    bool initialized = false;

    void record(HWND active, const wchar_t *activeCls, bool sameMon, int quns, bool onDesk,
                HWND coverHwnd, const wchar_t *coverCls, HWND overlapHwnd, const wchar_t *overlapCls,
                bool isGame, bool isShellOpen, bool isShellYield, bool isCovered, bool isOverlapped,
                bool barFill, bool pauseNow, uint64_t videoSeq) {
        if (testing || folder.empty()) return;
        bool changed = !initialized || active != lastActive || quns != lastQuns || onDesk != lastOnDesk ||
                       coverHwnd != lastCover || overlapHwnd != lastOverlap || isGame != lastGame ||
                       isShellOpen != lastShellOpen || isShellYield != lastShellYield ||
                       isCovered != lastCovered || isOverlapped != lastOverlapped ||
                       barFill != lastBarFill || pauseNow != lastPauseNow;
        if (!changed) return;
        initialized = true;
        lastActive = active; lastCover = coverHwnd; lastOverlap = overlapHwnd; lastQuns = quns;
        lastOnDesk = onDesk; lastGame = isGame; lastShellOpen = isShellOpen; lastShellYield = isShellYield;
        lastCovered = isCovered; lastOverlapped = isOverlapped; lastBarFill = barFill; lastPauseNow = pauseNow;

        wstring logPath = folder + L"\\panel-diag.log";
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(logPath.c_str(), GetFileExInfoStandard, &fad) && fad.nFileSizeLow > 65536) {
            wstring oldPath = folder + L"\\panel-diag.prev.log";
            MoveFileExW(logPath.c_str(), oldPath.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        if (FILE *fp = _wfopen(logPath.c_str(), L"a")) {
            SYSTEMTIME st{};
            GetLocalTime(&st);
            fprintf(fp, "%02u:%02u:%02u.%03u active=%p(%s) mon=%d quns=%d desk=%d cov=%p(%s) ovl=%p(%s) "
                        "game=%d shell=%d yield=%d covered=%d overlap=%d bar=%d pause=%d vseq=%llu\n",
                    st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                    active, utf8(activeCls ? activeCls : L"").c_str(), int(sameMon), quns, int(onDesk),
                    coverHwnd, utf8(coverCls ? coverCls : L"").c_str(),
                    overlapHwnd, utf8(overlapCls ? overlapCls : L"").c_str(),
                    int(isGame), int(isShellOpen), int(isShellYield), int(isCovered),
                    int(isOverlapped), int(barFill), int(pauseNow), (unsigned long long)videoSeq);
            fclose(fp);
        }
    }
};
inline PanelDiagLog panelDiag;

// Bottom-right corner "Show Desktop / Minimize All Windows" hot-sliver (matches classic Windows corner).
struct ShowDeskCorner {
    HWND hwnd = nullptr;
    Surface surf;
    bool hovered = false;
    int lastX = INT_MIN, lastY = INT_MIN;
    bool lastHoverPainted = false;
    U lastAccentPainted = 0;
    static constexpr int W = 14, H = 56;

    void paint() {
        if (!hwnd) return;
        int x = displays::active.rect.right - W;
        int y = displays::active.rect.bottom - H;
        surf.reset(W, H);
        if (!surf.bitmap) return;
        {
            C c(surf.bitmap.get(), 1.f, nullptr, 0, DOCK);
            // Alpha=1 keeps the corner click-active while 100% invisible at rest; glows softly on hover.
            c.box(0, 0, float(W), float(H), 0, 0x01000000);
            if (hovered) {
                c.box(float(W - 6), 8.f, 4.f, float(H - 16), 2.f, op(ac, 235));
                c.radialGlow(float(W - 4), float(H) * 0.5f, 12.f, op(ac, 110));
            }
        }
        surf.present(hwnd, x, y, DOCK);
        lastX = x;
        lastY = y;
        lastHoverPainted = hovered;
        lastAccentPainted = ac;
    }

    void sync(bool want) {
        if (testing || closing || !want) {
            if (hwnd && IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            hovered = false;
            return;
        }
        int x = displays::active.rect.right - W;
        int y = displays::active.rect.bottom - H;
        if (!hwnd) {
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                   L"TetoDesk.Corner.1", L"", WS_POPUP, x, y, W, H, nullptr, nullptr,
                                   inst, nullptr);
            // Never set WDA_EXCLUDEFROMCAPTURE/WDA_MONITOR: DWM flags the desktop as protected content
            // and triggers NVFBC_ERROR_PROTECTED_CONTENT, disabling NVIDIA Instant Replay / ShadowPlay.
        }
        if (hwnd) {
            RECT r{};
            bool sameRect = IsWindowVisible(hwnd) && GetWindowRect(hwnd, &r) &&
                            r.left == x && r.top == y && (r.right - r.left) == W && (r.bottom - r.top) == H;
            if (sameRect && lastX == x && lastY == y && lastHoverPainted == hovered &&
                (!hovered || lastAccentPainted == ac))
                return;
            paint();
            SetWindowPos(hwnd, HWND_TOPMOST, x, y, W, H, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        }
    }

    void destroy() {
        hovered = false;
        lastX = lastY = INT_MIN;
        lastHoverPainted = false;
        lastAccentPainted = 0;
        surf.reset();
        if (hwnd && IsWindow(hwnd)) DestroyWindow(hwnd);
        hwnd = nullptr;
    }
};
inline ShowDeskCorner deskCorner;

bool desktopIconsVisible() {
    if (!defView || !IsWindow(defView)) return false;
    HWND lv = FindWindowExW(defView, nullptr, L"SysListView32", nullptr);
    return lv && IsWindowVisible(lv);
}

HWND ensureRaisedWorkerW(HWND prog) {
    if (!prog || !IsWindow(prog)) return nullptr;
    HWND ww = FindWindowExW(prog, nullptr, L"WorkerW", nullptr);
    if (!ww) {
        DWORD_PTR res = 0;
        SendMessageTimeoutW(prog, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &res);
        ww = FindWindowExW(prog, nullptr, L"WorkerW", nullptr);
        if (!ww) {
            SendMessageTimeoutW(prog, 0x052C, 0, 0, SMTO_NORMAL, 1000, &res);
            ww = FindWindowExW(prog, nullptr, L"WorkerW", nullptr);
        }
    }
    return ww;
}

void enforceZOrder() {
    diagnostics::Scope trace(diagnostics::Phase::ShellOrder);
    if (!deskOn() || !wallRenderActive() || !desktop || !IsWindow(desktop)) return;
    auto &wt = tiles[WALL];
    if (!wt.visible || !wt.handle || !IsWindow(wt.handle)) return;
    if (!raised) {
        // Windows 10 / pre-24H2 Win11 sibling WorkerW: keep FX strictly above WALL inside WorkerW.
        auto &ft = tiles[FX];
        if (ft.visible && ft.handle && IsWindow(ft.handle) && GetParent(ft.handle) == desktop &&
            GetParent(wt.handle) == desktop) {
            if (GetTopWindow(desktop) != ft.handle)
                SetWindowPos(ft.handle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (GetWindow(ft.handle, GW_HWNDNEXT) != wt.handle)
                SetWindowPos(wt.handle, ft.handle, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return;
    }
    if (!defView || !IsWindow(defView)) return;

    if (!workerW || !IsWindow(workerW)) workerW = ensureRaisedWorkerW(desktop);
    bool iconsVis = desktopIconsVisible();
    lastIconsVisible = iconsVis;
    HWND wall = wt.handle;

    auto isDesktopWidget = [&](HWND h) -> bool {
        for (int k = 0; k < WALL; ++k)
            if (tiles[k].handle == h && tiles[k].visible && GetParent(h) == desktop) return true;
        return false;
    };

    // Always keep Progman-parented desktop widgets above both WALL and SHELLDLL_DefView,
    // regardless of whether desktop icons are visible or hidden (prevents widget burial
    // behind WALL whenever Explorer raises SHELLDLL_DefView).
    HWND lowestWidget = nullptr;
    bool wallSeen = false, defSeen = false, widgetBelow = false;
    for (HWND c = GetTopWindow(desktop); c; c = GetWindow(c, GW_HWNDNEXT)) {
        if (c == wall)
            wallSeen = true;
        else if (c == defView)
            defSeen = true;
        else if (isDesktopWidget(c)) {
            lowestWidget = c;
            if (wallSeen || defSeen) widgetBelow = true;
        }
    }
    if (widgetBelow) {
        for (int k = 0; k < WALL; ++k) {
            auto &t = tiles[k];
            if (t.handle && t.visible && GetParent(t.handle) == desktop)
                SetWindowPos(t.handle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        lowestWidget = nullptr;
        for (HWND c = GetTopWindow(desktop); c; c = GetWindow(c, GW_HWNDNEXT))
            if (isDesktopWidget(c)) lowestWidget = c;
    }

    if (!iconsVis) {
        // Hidden desktop icons: place WALL directly ABOVE SHELLDLL_DefView and strictly BELOW all widgets.
        // Because WALL has WS_EX_TRANSPARENT + HTTRANSPARENT, desktop right-clicks still reach SHELLDLL_DefView.
        bool wallAboveDef = false;
        for (HWND c = GetTopWindow(desktop); c; c = GetWindow(c, GW_HWNDNEXT)) {
            if (c == wall) {
                wallAboveDef = true;
                break;
            }
            if (c == defView) break;
        }
        bool ok = wallAboveDef &&
                  (lowestWidget ? (GetWindow(lowestWidget, GW_HWNDNEXT) == wall) : (GetTopWindow(desktop) == wall));
        if (!ok) {
            SetWindowPos(wall, lowestWidget ? lowestWidget : HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    } else {
        // Desktop icons visible: keep WALL strictly below SHELLDLL_DefView and above WorkerW.
        if (GetWindow(defView, GW_HWNDNEXT) != wall) {
            SetWindowPos(wall, defView, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        if (workerW && IsWindow(workerW)) {
            bool workerAboveWall = false;
            for (HWND c = GetTopWindow(desktop); c; c = GetWindow(c, GW_HWNDNEXT)) {
                if (c == workerW) {
                    workerAboveWall = true;
                    break;
                }
                if (c == wall) break;
            }
            if (workerAboveWall)
                SetWindowPos(workerW, wall, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        }
    }
}

int chosenFx() {
    return p.effect;
}
void useAction(int id, int kind = -1);
void trayMenu(int k, int id = -1);
void showStudio(int tab = -1);
void finishShow();
void hideStudio();
void setTimerRate(int v, bool allowHighHz = true);
void drops(HDROP files, int from);
void updateDesk(bool hard = false);

void commitIfImmediate() {
    if (batchingDComp) return;
    if (dcompNeedsRebuild) {
        dcompNeedsRebuild = false;
        if (compositor.isDeviceLost()) compositor.recover();
        updateDesk(true);
        return;
    }
    if (compositor.ready && compositor.dirty) {
        if (!compositor.commit() && compositor.isDeviceLost()) {
            compositor.recover();
            updateDesk(true);
        }
    }
}

void dropLayer(Tile &t) {
    int k = t.kind;
    if (k == ISLAND) islandOpenAt = 0;
    if (k >= 0 && k < WALL) {
        layerTargets[k].reset();
        tileUseDComp[k] = false;
        lastTileX[k] = lastTileY[k] = lastTileW[k] = lastTileH[k] = 0;
    } else if (k == WALL) {
        wallComp.reset();
        wallUseDComp = false;
        wallFading = false;
        lastWallVideoSeq = 0;
        fxBuf.reset();
        tileUseDComp[WALL] = false;
        lastTileX[WALL] = lastTileY[WALL] = lastTileW[WALL] = lastTileH[WALL] = 0;
    } else if (k == FX) {
        tileUseDComp[FX] = false;
    }
    HWND h = t.handle;
    t.handle = nullptr;
    t.visible = false;
    t.s.reset();
    t.last = 0;
    t.b = Buttons{};
    if (h && IsWindow(h)) DestroyWindow(h);
    commitIfImmediate();
}

void freeTiles() {
    dockOverflowMenu.hide();
    bool prevBatch = batchingDComp;
    batchingDComp = true;
    for (int k = 0; k < NWIN; ++k) {
        tiles[k].kind = k;
        dropLayer(tiles[k]);
    }
    wallComp.reset();
    fxBuf.reset();
    wallUseDComp = false;
    wallFading = false;
    lastWallVideoSeq = 0;
    desktop = defView = workerW = nullptr;
    paintedBg = -1;
    paintedPath.clear();
    paintedVideoPath.clear();
    raised = false;
    wallFailed = false;
    batchingDComp = prevBatch;
    if (compositor.ready) compositor.commit();
    if (closing || !deskOn() || !p.dock || !replaceBar()) syncTaskbar(true);
    if (closing) {
        videoMgr.shutdown();
        compositor.shutdown();
    }
}

bool findDesktop() {
    HWND prog = FindWindowW(L"Progman", nullptr);
    if (!prog) return false;
    defView = FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr);
    if (defView && (GetWindowLongPtrW(prog, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP)) {
        // Windows 11 24H2 / 25H2 / 26H2 Raised Desktop: ensure child WorkerW is initialized via 0x052C
        // so Explorer separates its wallpaper surface cleanly from SHELLDLL_DefView.
        raised = true;
        desktop = prog;
        workerW = ensureRaisedWorkerW(prog);
        lastIconsVisible = desktopIconsVisible();
        return true;
    }

    // Legacy Windows 10 / pre-24H2 Windows 11 Explorer desktop with separate top-level WorkerW.
    raised = false;
    workerW = nullptr;
    auto locateLegacy = [&]() -> bool {
        for (HWND x = GetTopWindow(nullptr); x; x = GetWindow(x, GW_HWNDNEXT)) {
            HWND view = FindWindowExW(x, nullptr, L"SHELLDLL_DefView", nullptr);
            if (!view) continue;
            HWND ww = FindWindowExW(nullptr, x, L"WorkerW", nullptr);
            while (ww && !IsWindowVisible(ww))
                ww = FindWindowExW(nullptr, ww, L"WorkerW", nullptr);
            if (ww) {
                desktop = ww;
                defView = view;
                workerW = ww;
                return true;
            }
            break;
        }
        return false;
    };

    if (locateLegacy()) return true;
    DWORD_PTR res = 0;
    SendMessageTimeoutW(prog, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &res);
    if (locateLegacy()) return true;
    SendMessageTimeoutW(prog, 0x052C, 0, 0, SMTO_NORMAL, 1000, &res);
    return locateLegacy();
}

void dimensions() {
    initFonts();
    if (!bridgeAttached) {
        bridgeAttached = true;
        attachVideoBridge();
    }
    if (!testing && !safetyHooksInstalled) {
        safetyHooksInstalled = true;
        taskbarHiddenFlagPath();
        if (hasTaskbarHiddenFile()) restoreTaskbarWindows(true);
        atexit(restoreTaskbarOnExit);
        gPrevExceptionFilter = SetUnhandledExceptionFilter(taskbarCrashFilter);
    }
    displays::refresh();
    const auto &screen=displays::active;
    sw=screen.rect.right-screen.rect.left;
    sh=screen.rect.bottom-screen.rect.top;
    area=screen.work;
    dpi=screen.scale;
    if(!mainWnd) uiScale=displays::studioScale(screen);
    float baseDs = max(dpi, sh / 1080.f);
    ds = min(baseDs * p.scale * .01f, min(sw / 1110.f, sh / 650.f));
    layoutDock();
}

Ticks volPollTime = 0;

bool islandHasLiveLyric() {
    if (testing || !p.lyrics || !song.playing || paused) return false;
    wstring cur, nxt;
    float fa = 1.f;
    return lyrics::engine.activeLine(song.elapsed(), cur, nxt, fa);
}

int islandCollapsedCanvasW() {
    if (testing) return widths[ISLAND];
    return island2::state.collapsedCanvasW(now(), islandHasLiveLyric());
}

bool islandLarge() {
    return expanded || (!motion.instant && motion.islandT > 0.001f);
}

// Position keys store horizontal center and top in ten-thousandths of the work area.
// Use nearest in BOTH directions, otherwise a repaint can subtract one pixel per drag.
inline int layoutFraction(int pixels, int span) {
    return clamp(MulDiv(pixels,10000,max(1,span)),0,10000);
}
inline int layoutPixels(int value, int span) {return MulDiv(value,span,10000);}

void place(int k, Tile &a) {
    a.kind = k;
    if (k == WALL || k == FX) {
        a.x = displays::active.rect.left; a.y = displays::active.rect.top;
        a.w = sw;
        a.h = sh;
        a.z = 1;
        return;
    }
    int l = area.left, r = area.right, u = area.top, d = area.bottom;
    float z = a.z = ds * p.size[k] * .01f;
    bool exp = (k == ISLAND) && islandLarge();
    int width = k == DOCK ? dockWidth() : exp ? ISLAND_EXP_W : (k == ISLAND ? islandCollapsedCanvasW() : widths[k]);
    int height = exp ? ISLAND_EXP_H : (k == NOTES ? notesCanvasHeight() : (k == CALENDAR ? calCanvasHeight() : heights[k]));
    if ((k == NOTES || k == CALENDAR) && height * z > float(d - u - 8))
        height = max(heights[k], int(floorf(float(max(1, d - u - 8)) / max(0.25f, z))));
    if (width * z > r - l) z = a.z = float(r - l) / width;
    int w = a.w = int(ceilf(width * z)), h = a.h = int(ceilf(height * z));
    int x = l + int(30 * ds), y = u + int(92 * ds), right = r - int(30 * ds);
    switch (k) {
    case CLOCK:
        x = right - w;
        break;
    case WEATHER:
        break;
    case GLOBE:
        if (p.widgets & (1 << WEATHER)) x += int(ds * 224);
        break;
    case MUSIC:
        y += int(ds * 172);
        break;
    case FACE:
        x = right - w;
        y += int(ds * 172);
        break;
    case SYSTEMINFO:
        y += int(ds * 348);
        break;
    case WORLD:
        y += int(ds * 488);
        break;
    case CALENDAR:
        x = right - w;
        y += int(ds * 400);
        break;
    case FOCUS:
        x += int(ds * 340);
        y += int(ds * 348);
        break;
    case NOTES:
        x = right - int(ds * 336) - w;
        y += int(ds * 400);
        break;
    case BARL:
        x = l + int(16 * ds);
        y = u + int(12 * ds);
        break;
    case BARR:
        x = r - w - int(16 * ds);
        y = u + int(12 * ds);
        break;
    case ISLAND:
        x = (r + l - w) / 2;
        y = u; // Flush to very top monitor bezel (area.top = 0), zero top gap.
        break;
    case DOCK: {
        int monBottom = int(displays::active.rect.bottom);
        if (dockBarFill && !testing && displays::active.primary) {
            x = displays::active.rect.left;
            w = a.w = sw;
            y = monBottom - h;
            break;
        }
        bool trayHidden = !testing && deskOn() && p.dock && displays::active.primary && replaceBar();
        int dockBottom = trayHidden ? (monBottom - int(4 * ds)) : d;
        x = (r + l - w) / 2;
        y = dockBottom - h;
        break;
    }
    }
    int maxBottom = (k == DOCK && !testing && deskOn() && p.dock && displays::active.primary && replaceBar())
                        ? int(displays::active.rect.bottom)
                        : d;
    if (p.px[k] >= 0 && k != DOCK) {
        x = l + layoutPixels(p.px[k],r-l) - w / 2;
        y = (k == ISLAND) ? u : (u + layoutPixels(p.py[k],maxBottom-u));
    }
    a.x = clamp(x, l, max(l, r - w));
    a.y = (k == ISLAND) ? islandY(u) : clamp(y, u, max(u, maxBottom - h));
}

void remember(Tile &t) {
    if (t.kind == DOCK) return;
    p.px[t.kind] = layoutFraction(t.x+t.w/2-area.left, area.right-area.left);
    p.py[t.kind] = (t.kind == ISLAND)
                       ? 0
                       : layoutFraction(t.y-area.top, area.bottom-area.top);
}

namespace widgetGrid {
struct Box { int x,y,w,h,pad; };
inline Box box(const Tile &t) {return {t.x,t.y,t.w,t.h,widgetInset(t.z)};}

// Measure the previous contact when scaling, and the raw pointer intent when moving.
// Never feed a snapped result back into the next mouse delta.
struct Axis {
    int pos, lo, hi, best, radius;
    void offer(int delta, int target) {
        if (target<lo || target>hi || abs(delta)>radius || abs(delta)>=best) return;
        best=abs(delta);
        pos=target;
    }
    void align(int a,int b,int c,int d,int size,int pad,int gap) {
        offer(a-d,d-pad);                  // touching after
        offer(b-c,c-size+pad);             // touching before
        offer(a-d-gap,d+gap-pad);          // one grid step between panels
        offer(b-c+gap,c-gap-size+pad);
        lineUp(a,b,c,d,size,pad);
    }
    void lineUp(int a,int b,int c,int d,int size,int pad) {
        offer(a-c,c-pad);                  // common left/top
        offer(b-d,d-size+pad);             // common right/bottom
        int center=c+(d-c)/2;
        offer(a+(b-a)/2-center,center-size/2);
    }
};
inline POINT solve(Box next,Box ref,const Box *peers,int count,RECT bounds,float scale,bool resize,bool tidy=false) {
    const int gap=max(1,int(lroundf(12.f*scale)));
    const int radius=resize ? 1 : max(2,int(lroundf(8.f*scale)));
    const int l=bounds.left,u=bounds.top,r=max(l,int(bounds.right)-next.w),d=max(u,int(bounds.bottom)-next.h);
    Axis x{gridPosition(next.x,l,r,scale,!resize && !tidy),l,r,radius+1,radius};
    Axis y{gridPosition(next.y,u,d,scale,!resize && !tidy),u,d,radius+1,radius};
    int left=ref.x+ref.pad,right=ref.x+ref.w-ref.pad,top=ref.y+ref.pad,bottom=ref.y+ref.h-ref.pad;
    for(int i=0;i<count;++i) {
        const Box &o=peers[i];
        const int a=o.x+o.pad,b=o.x+o.w-o.pad,c=o.y+o.pad,f=o.y+o.h-o.pad;
        // Nearby rows/columns only. A distant panel must not attract a free edge.
        if (max(top-f,c-bottom)<=gap+radius) x.align(left,right,a,b,next.w,next.pad,gap);
        if (max(left-b,a-right)<=gap+radius) y.align(top,bottom,c,f,next.h,next.pad,gap);
    }
    if (!resize && !tidy) {
        x.offer(next.x-l,l); x.offer(next.x-r,r);
        y.offer(next.y-u,u); y.offer(next.y-d,d);
    }
    // A row or column can span the whole monitor. Prefer an actual nearby joint
    // and only use distant guides on axes without a nearby match.
    bool freeX=x.best>radius,freeY=y.best>radius;
    for(int i=0;i<count && (freeX || freeY);++i) {
        const Box &o=peers[i];
        if(freeX) x.lineUp(left,right,o.x+o.pad,o.x+o.w-o.pad,next.w,next.pad);
        if(freeY) y.lineUp(top,bottom,o.y+o.pad,o.y+o.h-o.pad,next.h,next.pad);
    }
    return {x.pos,y.pos};
}

inline void apply(Tile &t,const Box *previous=nullptr) {
    Box peers[COUNT];
    int n=0;
    for(int i=0;i<COUNT;++i) {
        const Tile &o=tiles[i];
        if (i!=t.kind && o.visible && o.w>0 && o.h>0) peers[n++]=box(o);
    }
    Box next=box(t);
    POINT result=solve(next,previous?*previous:next,peers,n,area,ds,previous!=nullptr);
    t.x=result.x; t.y=result.y;
}
// Explicit one-shot tidy. Larger cards are anchors. Preserve distant positions,
// individual sizes and disabled widgets. No changes until requested in Studio.
inline int tidyVisible() {
    int order[COUNT]{},n=0,movedCount=0;
    for(int i=0;i<COUNT;i++)
        if(tiles[i].visible && tiles[i].w>0 && tiles[i].h>0) order[n++]=i;
    std::stable_sort(order,order+n,[](int a,int b){
        return tiles[a].w*tiles[a].h>tiles[b].w*tiles[b].h;
    });
    Box peers[COUNT]{};
    for(int i=0;i<n;++i){
        Tile &tile=tiles[order[i]];
        Box ref=box(tile);
        auto q=solve(ref,ref,peers,i,area,ds,false,true);
        if(q.x!=ref.x || q.y!=ref.y){
            tile.x=q.x;tile.y=q.y;
            remember(tile);
            ++movedCount;
        }
        peers[i]=box(tile);
    }
    return movedCount;
}
} // namespace widgetGrid

bool layer(int k) {
    Tile &t = tiles[k];
    t.kind = k;
    bool back = (k == WALL || k == FX);
    bool top = (k == ISLAND && p.top) || (k == DOCK && dockAbove());
    HWND parent = (back || (!top && raised)) ? desktop : nullptr;
    if (back && !desktop) return false;

    // On Windows 11 24H2-26H2 (raised) and for desktop WALL, DirectComposition is mandatory:
    // WS_CHILD|WS_EX_NOREDIRECTIONBITMAP without WS_CLIPSIBLINGS renders with full hardware alpha.
    // Top-level WS_POPUP (topmost ISLAND or legacy non-raised widgets) uses WS_EX_LAYERED ULW for
    // cross-process alpha hit-testing over arbitrary app windows.
    bool wantDComp = (parent != nullptr) && !(back && wallDCompBroken) && (compositor.ready || compositor.init());

    if (t.handle && (!IsWindow(t.handle) || GetParent(t.handle) != parent || tileUseDComp[k] != wantDComp))
        dropLayer(t);

    if (!t.handle) {
        tileUseDComp[k] = wantDComp;
        DWORD style = parent ? WS_CHILD : WS_POPUP; // Deliberately NO WS_CLIPSIBLINGS!
        DWORD ex = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                   (wantDComp ? WS_EX_NOREDIRECTIONBITMAP : WS_EX_LAYERED) |
                   (back ? WS_EX_TRANSPARENT : 0) |
                   (top ? WS_EX_TOPMOST : 0);
        int initW = max(1, t.w), initH = max(1, t.h);
        POINT initPos{t.x, t.y};
        if (parent) ScreenToClient(parent, &initPos);
        t.handle = CreateWindowExW(ex, tileClass, L"Teto Desk", style,
                                   initPos.x, initPos.y, initW, initH,
                                   parent, nullptr, inst, &t);
        if (!t.handle && wantDComp && !raised) {
            // Windows 10 WorkerW fallback: retry classic WS_EX_LAYERED if NOREDIRECTIONBITMAP is rejected.
            wantDComp = false;
            tileUseDComp[k] = false;
            if (back) wallDCompBroken = true;
            ex = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED |
                 (back ? WS_EX_TRANSPARENT : 0) | (top ? WS_EX_TOPMOST : 0);
            t.handle = CreateWindowExW(ex, tileClass, L"Teto Desk", style,
                                       initPos.x, initPos.y, initW, initH,
                                       parent, nullptr, inst, &t);
        }
        if (!t.handle) {
            tileUseDComp[k] = false;
            return false;
        }
        if (k == DOCK) DragAcceptFiles(t.handle, TRUE);
        if (!parent && !top)
            SetWindowPos(t.handle, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    return true;
}

void pushLayer(Tile &t, BYTE layerAlpha = 255) {
    if (!t.handle || !t.s.dc || !t.s.data) return;
    int k = t.kind;
    POINT pos{t.x, t.y};
    HWND parent = GetParent(t.handle);
    if (parent) ScreenToClient(parent, &pos);

    if (tileUseDComp[k] && k >= 0 && k < WALL) {
        HWND targetZ = parent ? HWND_TOP
                              : ((k == ISLAND && p.top) || (k == DOCK && dockAbove())
                                     ? HWND_TOPMOST
                                     : HWND_BOTTOM);
        bool geomChanged = !t.visible || !IsWindowVisible(t.handle) ||
                           lastTileX[k] != pos.x || lastTileY[k] != pos.y ||
                           lastTileW[k] != t.w || lastTileH[k] != t.h;
        if (geomChanged) {
            UINT swp = SWP_NOACTIVATE | (!t.visible || !IsWindowVisible(t.handle) ? SWP_SHOWWINDOW : SWP_NOZORDER);
            SetWindowPos(t.handle, targetZ, pos.x, pos.y, t.w, t.h, swp);
            lastTileX[k] = pos.x;
            lastTileY[k] = pos.y;
            lastTileW[k] = t.w;
            lastTileH[k] = t.h;
            t.visible = true;
        }
        if (!layerTargets[k].presentBgra(t.handle, t.s.data, t.s.w, t.s.h, t.s.w * 4)) {
            if (compositor.isDeviceLost() && compositor.recover()) {
                dcompNeedsRebuild = true;
                layerTargets[k].presentBgra(t.handle, t.s.data, t.s.w, t.s.h, t.s.w * 4);
            }
        }
        commitIfImmediate();
    } else {
        t.s.present(t.handle, pos.x, pos.y, k, k == FX ? layerAlpha : BYTE(255));
        if (!t.visible || !IsWindowVisible(t.handle)) {
            HWND targetZ = k >= WALL ? (raised ? defView : HWND_TOP)
                           : parent  ? HWND_TOP
                           : ((k == ISLAND && p.top) || (k == DOCK && dockAbove()))
                               ? HWND_TOPMOST
                               : HWND_BOTTOM;
            SetWindowPos(t.handle, targetZ, pos.x, pos.y, t.w, t.h, SWP_SHOWWINDOW | SWP_NOACTIVATE);
            t.visible = true;
        }
    }
    t.last = now();
}

void hideTile(Tile &t) {
    if (!t.handle) return;
    int k = t.kind;
    if (t.visible) {
        ShowWindow(t.handle, SW_HIDE);
        t.visible = false;
    }
    if (k >= 0 && k < WALL && tileUseDComp[k]) {
        layerTargets[k].reset();
        commitIfImmediate();
    }
    t.s.reset();
}

void paintContents(C &c, int k, bool demo = false) {
    if (k < COUNT)
        widget(c, k, demo);
    else if (k == ISLAND) {
        bool big = demo ? expanded : islandLarge();
        float t = demo ? (expanded ? 1.f : 0.f) : motion.islandT;
        island(c, t, big ? ISLAND_EXP_W : (demo ? widths[ISLAND] : islandCollapsedCanvasW()), demo);
    } else if (k == DOCK) {
        dock(c, dockWidth(), heights[DOCK], demo);
    } else if (k == BARL || k == BARR)
        topBar(c, k);
}

// Cache only settled, non-interactive art. Rebuild on DPI, lighting, accent or glass changes.
void paintGlobeLayer(Surface &dst, float z, Buttons &buttons){
    struct Cache {
        vector<BYTE> pixels;
        float light=-1, scale=0;
        int opacity=-1,w=0,h=0;
        U accent=0;
    };
    static Cache cache;
    float lt=motion.instant ? (lit?1.f:0.f) : motion.globeLitT;
    size_t count=size_t(dst.w)*dst.h*4;
    if(cache.scale!=z || cache.light!=lt || cache.w!=dst.w || cache.h!=dst.h ||
       cache.opacity!=p.opacity || cache.accent!=ac || cache.pixels.size()!=count){
        { C c(dst.bitmap.get(),z,nullptr,0,GLOBE); widget(c,GLOBE,false,true); }
        cache.pixels.assign(dst.data,dst.data+count);
        cache.scale=z;cache.light=lt;cache.w=dst.w;cache.h=dst.h;cache.opacity=p.opacity;cache.accent=ac;
    }else memcpy(dst.data,cache.pixels.data(),count);
    C c(dst.bitmap.get(),z,&buttons,1,GLOBE);
    c.hit(A_GLOBE,0,0,widths[GLOBE],heights[GLOBE]);
    globeSnow(c,false);
}

void repaint(int k) {
    diagnostics::Scope trace(diagnostics::Phase::WidgetDraw);
    if (k < 0 || k >= WALL) return;
    Tile &t = tiles[k];
    if (!t.handle) return;
    if (k == ISLAND && p.top && (game || showWnd || locked)) {
        if (t.visible) hideTile(t);
        return;
    }
    if (dragging != t.handle) place(k, t);
    t.s.reset(t.w, t.h);
    if (!t.s.bitmap) return;
    if(k==GLOBE)paintGlobeLayer(t.s,t.z,t.b);
    else {
        C c(t.s.bitmap.get(), t.z, &t.b, 0, k);
        paintContents(c, k);
    }
    pushLayer(t);
}

bool inTile(Tile &t, POINT v, int grow = 0) {
    return t.visible && v.x >= t.x - grow && v.x < t.x + t.w + grow && v.y >= t.y - grow &&
           v.y < t.y + t.h + grow;
}

bool isEnabled(int k) {
    if (!deskOn()) return false;
    if (zenMode) {
        if (k == ISLAND) return p.island != 0;
        if (k == DOCK) return p.dock != 0;
        return (k == WALL || k == FX) ? wallRenderActive() : false;
    }
    if (k < COUNT) return (p.widgets & (1 << k)) != 0;
    if (k == DOCK) return p.dock;
    if (k == ISLAND) return p.island;
    if (k == BARR || k == BARL) return p.bar;
    return wallRenderActive();
}

bool sparse() {
    return p.effect == 1 || p.effect == 2;
}

void showWallWindow(Tile &t) {
    POINT pos{t.x, t.y};
    if (HWND parent = GetParent(t.handle)) ScreenToClient(parent, &pos);
    HWND zTarget = raised ? (desktopIconsVisible() ? defView : HWND_TOP) : HWND_TOP;
    bool needPos = !t.visible || !IsWindowVisible(t.handle) ||
                   lastTileX[WALL] != pos.x || lastTileY[WALL] != pos.y ||
                   lastTileW[WALL] != t.w || lastTileH[WALL] != t.h;
    if (needPos) {
        SetWindowPos(t.handle, zTarget, pos.x, pos.y, t.w, t.h, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        lastTileX[WALL] = pos.x;
        lastTileY[WALL] = pos.y;
        lastTileW[WALL] = t.w;
        lastTileH[WALL] = t.h;
        t.visible = true;
    }
    enforceZOrder();
}

void uploadStaticWallToDComp(Tile &t, Bitmap *bmp) {
    if (!bmp) return;
    int bw = int(bmp->GetWidth()), bh = int(bmp->GetHeight());
    if (bw <= 0 || bh <= 0) return;
    BitmapData bd{};
    Rect rc(0, 0, bw, bh);
    if (bmp->LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok) {
        if (!wallComp.presentMediaBgra(t.handle, static_cast<const uint8_t *>(bd.Scan0), bw, bh, int(bd.Stride),
                                       sw, sh) &&
            compositor.isDeviceLost()) {
            dcompNeedsRebuild = true;
            if (compositor.recover()) {
                wallComp.presentMediaBgra(t.handle, static_cast<const uint8_t *>(bd.Scan0), bw, bh, int(bd.Stride),
                                          sw, sh);
            }
        }
        bmp->UnlockBits(&bd);
    }
}

void setWall(bool backing = false) {
    diagnostics::Scope trace(diagnostics::Phase::Wallpaper);
    if (!wallRenderActive() || !desktop) {
        dropLayer(tiles[WALL]);
        dropLayer(tiles[FX]);
        videoMgr.desk.close();
        paintedBg = -1;
        paintedPath.clear();
        paintedVideoPath.clear();
        return;
    }
    auto &t = tiles[WALL];
    wstring curVidPath = videoMgr.resolveSlotPath(wallLib::desktopSlot());
    bool sameTheme = t.visible && IsWindow(t.handle) && paintedBg == p.bg &&
                     (p.bg != CUSTOM_BG || paintedPath == wallLib::pathFor(wallLib::desktopSlot())) && paintedVideoPath == curVidPath &&
                     t.w == sw && t.h == sh && t.x==displays::active.rect.left && t.y==displays::active.rect.top;
    if (sameTheme && (!backing || t.s.dc || wallUseDComp)) return;

    bool wantCrossfade = t.visible && IsWindow(t.handle) && wallUseDComp && paintedBg != -1 &&
                         (paintedBg != p.bg || (p.bg == CUSTOM_BG && paintedPath != wallLib::pathFor(wallLib::desktopSlot())) ||
                          paintedVideoPath != curVidPath);

    dropLayer(tiles[FX]);
    place(WALL, t);
    if (!layer(WALL)) {
        wallFailed = true;
        return;
    }

    wallUseDComp = tileUseDComp[WALL];
    if (wallUseDComp) {
        showWallWindow(t);
        bool bound = wallComp.bind(t.handle, sw, sh);
        if (!bound && compositor.isDeviceLost() && compositor.recover()) {
            dcompNeedsRebuild = true;
            bound = wallComp.bind(t.handle, sw, sh);
        }
        if (!bound && !raised) {
            // Windows 10 cross-process WorkerW rejected DComp target -> fall back cleanly to ULW + live CPU video.
            wallDCompBroken = true;
            dropLayer(t);
            place(WALL, t);
            if (!layer(WALL)) {
                wallFailed = true;
                return;
            }
            wallUseDComp = tileUseDComp[WALL];
        }
    }

    if (wallUseDComp) {
        if (wantCrossfade) {
            wallComp.beginCrossfade();
            wallFadeStart = now();
            wallFading = true;
        }

        lastWallVideoSeq = 0;
        bool hasVid = !curVidPath.empty();
        if (hasVid) {
            const int slot = wallLib::desktopSlot();
            // Upload cached poster frame immediately so theme switches never flash black while frame 0 decodes.
            Bitmap *poster = videoMgr.posterFrame(slot);
            if (!poster && p.bg < BUILTIN_BG) {
                auto fallback = artwork(slot, max(sw, sh));
                if (fallback) uploadStaticWallToDComp(t, fallback.get());
            } else if (poster) {
                uploadStaticWallToDComp(t, poster);
            }
            // Start/switch desktop live video player right away.
            bool pauseNow = paused || locked || showWnd || (p.eco && deskCovered);
            const bool bundled = slot >= 0 && slot < BUILTIN_BG && curVidPath == videoMgr.extractedPaths[slot];
            videoMgr.desk.setMaxFps(displays::fps());
            videoMgr.desk.open(curVidPath, true, pauseNow, bundled);
        } else {
            videoMgr.desk.close();
            auto b = artwork(wallLib::desktopSlot(), max(sw, sh));
            if (!b) {
                notify(tr(L"Не удалось прочитать обои — показываю первую тему", L"Wallpaper unavailable. Showing the first scene."));
                p.bg = 0;
                curVidPath = videoMgr.resolveSlotPath(0);
                b = artwork(0, max(sw, sh));
            }
            if (!b) {
                dropLayer(t);
                return;
            }
            uploadStaticWallToDComp(t, b.get());
        }
        t.s.reset(); // VRAM holds the surface; release CPU DIB immediately!
        t.last = now();
        commitIfImmediate();
    } else {
        // Non-DComp ULW/CPU fallback (e.g. Windows 10 WorkerW without child DComp): supports BOTH live video/GIF & static art!
        lastWallVideoSeq = 0;
        bool hasVid = !curVidPath.empty();
        if (hasVid) {
            Bitmap *poster = videoMgr.posterFrame(wallLib::desktopSlot());
            Pic fallback;
            if (!poster && p.bg < BUILTIN_BG) fallback = artwork(wallLib::desktopSlot(), max(sw, sh));
            Bitmap *initBmp = poster ? poster : fallback.get();
            t.s.reset(sw, sh);
            if (t.s.bitmap) {
                C c(t.s.bitmap.get(), 1, nullptr, ink, WALL);
                if (initBmp) c.img(initBmp, 0, 0, float(sw), float(sh));
            }
            pushLayer(t);
            bool pauseNow = paused || locked || showWnd || (p.eco && deskCovered);
            videoMgr.desk.setMaxFps(displays::fps());
            videoMgr.desk.open(curVidPath, false, pauseNow);
        } else {
            videoMgr.desk.close();
            auto b = artwork(wallLib::desktopSlot(), max(sw, sh));
            if (!b) {
                notify(tr(L"Не удалось прочитать обои — показываю первую тему", L"Wallpaper unavailable. Showing the first scene."));
                p.bg = 0;
                curVidPath = videoMgr.resolveSlotPath(0);
                b = artwork(0, max(sw, sh));
            }
            t.s.reset(sw, sh);
            if (!b || !t.s.bitmap) {
                dropLayer(t);
                return;
            }
            {
                C c(t.s.bitmap.get(), 1, nullptr, ink, WALL);
                c.img(b.get(), 0, 0, float(sw), float(sh));
            }
            pushLayer(t);
            if (!sparse() && !backing) t.s.reset();
        }
    }

    paintedBg = p.bg;
    paintedPath = wallLib::pathFor(wallLib::desktopSlot());
    paintedVideoPath = curVidPath;
    particlesShown = false;
}

void drawEffect() {
    diagnostics::Scope trace(diagnostics::Phase::EffectDraw);
    if (!wallRenderActive() || !desktopEffectActive() || !tiles[WALL].visible) {
        particlesShown = false;
        if (wallUseDComp) {
            wallComp.clearFx();
            fxBuf.reset();
            commitIfImmediate();
        } else {
            dropLayer(tiles[FX]);
        }
        return;
    }

    const bool isMusicFx = (p.effect == 5);
    const MusicPlacement musicMp = isMusicFx ? activeMusicPlacement(p.mode) : MusicPlacement{};
    const float musicOpacity = isMusicFx ? (musicMp.opacityPct * 0.01f) : 1.f;

    if (wallUseDComp) {
        // Render ambient FX onto premultiplied overlay visual directly on top of live video or static art!
        // Soft atmospheric overlays (Aurora/Glow) upscale seamlessly via DComp linear filtering at 1280p,
        // cutting FX DIB/VRAM footprint by ~56% and CPU raster time by >2x without visible softness.
        float maxEdge = sparse() ? 1600.f : (p.effect == 4 || p.effect == 6) ? 1280.f : 1920.f;
        float cap = min(1.f, maxEdge / float(max(sw, sh)));
        int fw = max(1, int(lroundf(sw * cap))), fh = max(1, int(lroundf(sh * cap)));
        fxBuf.reset(fw, fh);
        if (!fxBuf.bitmap || !fxBuf.data) return;
        if(sparse()) particleOverlay(fxBuf,p.effect,phase());
        else {
            fxBuf.sparseValid=false;
            C c(fxBuf.bitmap.get(), 1, nullptr, 0, FX);
            ambient(c, p.effect, 0, 0, float(fw), float(fh), phase(), !p.audio, nullptr, false,
                    isMusicFx ? &musicMp : nullptr);
        }
        if (!wallComp.bind(tiles[WALL].handle, sw, sh) && compositor.isDeviceLost()) {
            dcompNeedsRebuild = true;
            compositor.recover();
        }
        if (isMusicFx) {
            if (!wallComp.setFxOpacity(musicOpacity)) {
                musicLayout::scalePremulBgraAlpha(fxBuf.data, fw, fh, fw * 4, musicOpacity);
            }
        } else {
            wallComp.setFxOpacity(1.f);
        }
        if (!wallComp.presentFxBgra(tiles[WALL].handle, fxBuf.data, fw, fh, fw * 4, sw, sh) &&
            compositor.isDeviceLost()) {
            dcompNeedsRebuild = true;
            compositor.recover();
        }
        commitIfImmediate();
        particlesShown = true;
        return;
    }

    // Legacy non-DComp fallback (use separate FX layer when live video is active so video frames never clobber particles)
    if (sparse() && !videoMgr.hasVideo(wallLib::desktopSlot())) {
        auto &w = tiles[WALL];
        if (!w.s.dc) setWall(true);
        if (!w.s.dc) return;
        Backing dirty(&w.s);
        {
            C c(w.s.bitmap.get(), 1, nullptr, 1, WALL);
            ambient(c, p.effect, 0, 0, sw, sh, phase(), false, &dirty);
        }
        pushLayer(w);
        GdiFlush();
        dirty.restore();
        particlesShown = true;
        return;
    }
    auto &t = tiles[FX];
    place(FX, t);
    if (!layer(FX)) return;
    t.s.reset(sw, sh);
    if (!t.s.bitmap) return;
    if(sparse()) particleOverlay(t.s,p.effect,phase());
    else {
        t.s.sparseValid=false;
        C c(t.s.bitmap.get(), 1, nullptr, 0, FX);
        ambient(c, p.effect, 0, 0, float(sw), float(sh), phase(), !p.audio, nullptr, false,
                isMusicFx ? &musicMp : nullptr);
    }
    BYTE alphaByte = isMusicFx ? BYTE(clamp(int(lroundf(musicOpacity * 255.f)), 0, 255)) : BYTE(255);
    pushLayer(t, alphaByte);
    enforceZOrder();
    particlesShown = true;
}

// Lightweight live redraw for Music Layout Editor changes without triggering full updateDesk(true) or INI writes.
void refreshDesktopMusicOverlay() {
    if (!deskOn() || !wallRenderActive() || p.effect != 5 || !tiles[WALL].visible) return;
    // Coalesce pointer updates into the next paced FX frame.
    if (!desktopEffectActive()) {
        if (particlesShown) drawEffect();
    } else if (!deskCovered && !showWnd) setTimerRate(16, true);
}
void cancelMusicEditor();
void commitMusicEditor();
#include "MusicDrag.hpp"

// Win+D can give Progman QUNS_BUSY even with every application minimized, and exclusive D3D games
// can leave stale QUNS_RUNNING_D3D_FULL_SCREEN after Alt+Tab to the desktop.
// Only an active non-desktop fullscreen window / D3D session or presentation mode should hide panels.
bool fullscreenForPanels(QUERY_USER_NOTIFICATION_STATE state, bool desktopFocused, bool fullscreenWindow) {
    if (state == QUNS_PRESENTATION_MODE) return true;
    if (desktopFocused) return false;
    return state == QUNS_RUNNING_D3D_FULL_SCREEN || fullscreenWindow;
}

bool desktopSurface(HWND h, HWND root, HWND shell) {
    if (!h) return false;
    if (h == root || h == desktop || h == shell || h == workerW) return true;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    return !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW");
}

// Pure geometry & visibility classifier for a candidate window above the desktop plane.
struct WindowCoverage {
    bool fullscreen = false;
    bool covered = false;
    bool dockOverlap = false;
};

bool matchesMonitorEdges(const RECT &r, const RECT &screen) {
    return abs(r.left-screen.left)<=2 && abs(r.top-screen.top)<=2 &&
           abs(r.right-screen.right)<=2 && abs(r.bottom-screen.bottom)<=2;
}

WindowCoverage classifyWindowOnScreen(const RECT &wr, const RECT &screen, const RECT &workArea,
                                      int dockZoneTop, bool isActive, bool isZoomed,
                                      bool hasFrameStyle, bool clientCoversScreen,
                                      bool sameMonitor, bool multiMonitor,
                                      bool allowUnfocusedFullscreen = false) {
    WindowCoverage out{};
    RECT inter{};
    if (!IntersectRect(&inter, &wr, &screen)) return out;
    int interW = inter.right - inter.left;
    int interH = inter.bottom - inter.top;
    // Ignore thin DWM shadow/frame bleed from an app living on another monitor.
    if (multiMonitor && !sameMonitor && (interW < 48 || interH < 48)) return out;

    int scrW = screen.right - screen.left;
    bool full = wr.left <= screen.left && wr.top <= screen.top &&
                wr.right >= screen.right && wr.bottom >= screen.bottom;
    bool eligibleFocus = isActive || (allowUnfocusedFullscreen && multiMonitor && sameMonitor);
    if (eligibleFocus && (sameMonitor || !multiMonitor) && (full || matchesMonitorEdges(wr, screen)) &&
        ((!hasFrameStyle && !isZoomed) || clientCoversScreen)) {
        out.fullscreen = true;
    }
    bool cov = inter.left <= workArea.left + 3 && inter.top <= workArea.top + 3 &&
               inter.right >= workArea.right - 3 && inter.bottom >= workArea.bottom - 3;
    if (cov) out.covered = true;
    bool zoomedHere = isZoomed && (!multiMonitor || sameMonitor);
    if (cov || zoomedHere ||
        (inter.bottom >= dockZoneTop && inter.right > screen.left + scrW / 4 &&
         inter.left < screen.left + scrW * 3 / 4)) {
        out.dockOverlap = true;
    }
    return out;
}

void checkForeground() {
    diagnostics::Scope trace(diagnostics::Phase::ForegroundScan);
    bool prevGame = game;
    bool prevCovered = deskCovered;
    bool prevOverlap = dockOverlapped;
    bool prevYield = shellYield;

    HWND active = GetForegroundWindow();
    DWORD pid = 0;
    if (active) GetWindowThreadProcessId(active, &pid);
    DWORD myPid = GetCurrentProcessId();
    auto root = defView ? GetAncestor(defView, GA_ROOT) : nullptr;
    HWND shell = GetShellWindow();
    bool onDesktop = desktopSurface(active, root, shell);
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (!testing && FAILED(SHQueryUserNotificationState(&state))) state = QUNS_ACCEPTS_NOTIFICATIONS;

    bool multiMonitor = displays::screens.size() > 1;
    bool activeSameMon = !active || !multiMonitor ||
                         MonitorFromWindow(active, MONITOR_DEFAULTTONULL) == displays::active.h;

    // EnumWindows walks strictly top-to-bottom in Z-order. Stop as soon as we reach the visible
    // desktop host (Progman/WorkerW) so background/borderless games pushed behind Show Desktop (Win+D)
    // never freeze live wallpapers or pin the Dock in full-width bar mode.
    struct ScanCtx {
        DWORD myPid;
        HWND root, desk, shell, active;
        int dockZoneTop;
        bool multiMonitor;
        bool activeSameMon;
        bool anyNormalAbove = false;
        bool anyFullscreen = false;
        bool anyCovered = false;
        bool anyDockOverlap = false;
        HWND coverHwnd = nullptr;
        HWND overlapHwnd = nullptr;
    } scan{myPid, root, desktop, shell, active, displays::active.rect.bottom - int(72 * ds),
           multiMonitor, activeSameMon};

    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            auto &s = *(ScanCtx *)lp;
            if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
            // Visible desktop host marks the bottom of the visible window stack; everything below it
            // is occluded behind the desktop wallpaper/icons (e.g., after Win+D / Show Desktop).
            if (h == s.root || h == s.desk || h == s.shell) return FALSE;
            DWORD wpid = 0;
            GetWindowThreadProcessId(h, &wpid);
            if (wpid == s.myPid) return TRUE;
            LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
            if (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) return TRUE;
            if (ex & WS_EX_LAYERED) {
                BYTE alpha = 255;
                DWORD lflags = 0;
                if (GetLayeredWindowAttributes(h, nullptr, &alpha, &lflags) && (lflags & LWA_ALPHA) && alpha == 0)
                    return TRUE;
            }
            DWORD cloaked = 0;
            if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
                return TRUE;
            wchar_t cls[64]{};
            GetClassNameW(h, cls, 64);
            if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW")) {
                // Another visible desktop host hosting SHELLDLL_DefView also ends the scan.
                if (FindWindowExW(h, nullptr, L"SHELLDLL_DefView", nullptr)) return FALSE;
                return TRUE;
            }
            if (!wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd") ||
                !wcscmp(cls, L"Windows.UI.Core.CoreWindow") ||
                !wcscmp(cls, L"TopLevelWindowForOverflowXamlIsland") ||
                !wcscmp(cls, L"NotifyIconOverflowWindow"))
                return TRUE;
            RECT wr{};
            if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr))))
                GetWindowRect(h, &wr);
            if (wr.right - wr.left < 120 || wr.bottom - wr.top < 80) return TRUE;
            LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE);
            const RECT &screen = displays::active.rect;
            HMONITOR hMon = MonitorFromWindow(h, MONITOR_DEFAULTTONULL);
            bool sameMon = (hMon == displays::active.h);
            // When focus moves to another monitor, an unoccluded borderless fullscreen window on
            // displays::active must still keep Dock/Island suppressed instead of popping over it.
            bool allowUnfocusedFs = s.multiMonitor && !s.activeSameMon && sameMon && !s.anyNormalAbove;
            bool hasFrame = (st & (WS_CAPTION | WS_THICKFRAME)) != 0;
            bool clientFull = false;
            if (h == s.active || allowUnfocusedFs) {
                RECT client{}, raw{};
                POINT origin{};
                // Chromium can retain WS_MAXIMIZE in fullscreen. Ordinary maximized
                // windows have invisible resize borders extending beyond the display.
                if (GetClientRect(h, &client) && ClientToScreen(h, &origin)) {
                    OffsetRect(&client, origin.x, origin.y);
                    clientFull = matchesMonitorEdges(client, screen) &&
                        (!IsZoomed(h) || (GetWindowRect(h, &raw) && matchesMonitorEdges(raw, screen)));
                }
            }
            auto cov = classifyWindowOnScreen(wr, screen, area, s.dockZoneTop, h == s.active,
                                              IsZoomed(h) != FALSE, hasFrame, clientFull, sameMon,
                                              s.multiMonitor, allowUnfocusedFs);
            if (cov.fullscreen) {
                s.anyFullscreen = true;
            } else if (sameMon && !(ex & WS_EX_TOPMOST)) {
                RECT inter{};
                if (IntersectRect(&inter, &wr, &screen) &&
                    (inter.right - inter.left) >= 48 && (inter.bottom - inter.top) >= 48) {
                    s.anyNormalAbove = true;
                }
            }
            if (cov.covered) {
                s.anyCovered = true;
                if (!s.coverHwnd) s.coverHwnd = h;
            }
            if (cov.dockOverlap) {
                s.anyDockOverlap = true;
                if (!s.overlapHwnd) s.overlapHwnd = h;
            }
            return TRUE;
        },
        (LPARAM)&scan);

    if (!activeSameMon) state = QUNS_ACCEPTS_NOTIFICATIONS;

    // Guard against stale QUNS_RUNNING_D3D_FULL_SCREEN lingering after Alt+Tab from an exclusive
    // DX11/DX12 game (e.g., Fortnite) to Studio or a normal framed/frameless windowed/maximized app.
    if (state == QUNS_RUNNING_D3D_FULL_SCREEN && !onDesktop && active && !scan.anyFullscreen) {
        if (active == mainWnd || pid == myPid) {
            state = QUNS_ACCEPTS_NOTIFICATIONS;
        } else {
            RECT ar{};
            if (FAILED(DwmGetWindowAttribute(active, DWMWA_EXTENDED_FRAME_BOUNDS, &ar, sizeof(ar))))
                GetWindowRect(active, &ar);
            const RECT &screen = displays::active.rect;
            bool activeFull = (ar.left <= screen.left && ar.top <= screen.top &&
                               ar.right >= screen.right && ar.bottom >= screen.bottom) ||
                              matchesMonitorEdges(ar, screen);
            if (!activeFull || IsZoomed(active))
                state = QUNS_ACCEPTS_NOTIFICATIONS;
        }
    }

    bool ownOverflow = active && systray::engine.isRequestedOverflow(active);
    game = !testing && fullscreenForPanels(state, onDesktop, scan.anyFullscreen);
    shellOpen = !testing && !ownOverflow && isStartMenuForeground(active);
    shellYield = !testing && shellYieldState.update(game, shellOpen, onDesktop, active == nullptr, now());
    deskCovered = locked || scan.anyCovered || game;
    dockOverlapped = scan.anyDockOverlap || game;

    // Immediate state-change recovery when returning from fullscreen/covered/overlapped to free desktop:
    // update Dock geometry, clear automatic eco-pause (preserving manual pause & lock), and schedule FX/video.
    bool stateChanged = (game != prevGame) || (deskCovered != prevCovered) ||
                        (dockOverlapped != prevOverlap) || (shellYield != prevYield);
    if (stateChanged && !testing) {
        bool wantBar = wantDockBarFill();
        if (!motion.dockReordering && wantBar != dockBarFill) {
            if (dockOverflowMenu.visible) dockOverflowMenu.hide();
            dockBarFill = wantBar;
            layoutDock();
            motion.dockNeedsPaint = true;
        }
        bool recoveredDesktop = (prevGame && !game) || (prevCovered && !deskCovered) ||
                                (prevOverlap && !dockOverlapped) || (prevYield && !shellYield);
        if (recoveredDesktop) {
            bool autoPausedNow = paused || locked || showWnd || (p.eco && deskCovered);
            if (!autoPausedNow) {
                if (videoMgr.desk.isOpen()) {
                    videoMgr.desk.setPaused(false);
                } else if (videoMgr.desk.failedFlag.load()) {
                    // Allow clean reopen after transient exclusive-fullscreen DXGI/MF hiccup.
                    videoMgr.clearDeskFailure();
                }
                fxTime = 0;
                imageTime = 0;
            }
            setTimerRate(16, true);
        }
    }

    wchar_t activeCls[64]{}, coverCls[64]{}, overlapCls[64]{};
    if (active) GetClassNameW(active, activeCls, 64);
    if (p.panelDiagnostics) {
        if (scan.coverHwnd) GetClassNameW(scan.coverHwnd, coverCls, 64);
        if (scan.overlapHwnd) GetClassNameW(scan.overlapHwnd, overlapCls, 64);
        bool pauseNow = paused || locked || showWnd || (p.eco && deskCovered);
        panelDiag.record(active, activeCls, activeSameMon, int(state), onDesktop,
                         scan.coverHwnd, coverCls, scan.overlapHwnd, overlapCls,
                         game, shellOpen, shellYield, deskCovered, dockOverlapped,
                         dockBarFill, pauseNow, videoMgr.desk.frameSeq.load());
    }

    bool isTrayPopup = !wcscmp(activeCls, L"Shell_TrayWnd") ||
                       !wcscmp(activeCls, L"TopLevelWindowForOverflowXamlIsland") ||
                       !wcscmp(activeCls, L"NotifyIconOverflowWindow") ||
                       !wcscmp(activeCls, L"TetoDesk.TrayFlyout.1") ||
                       !wcscmp(activeCls, L"TetoDesk.TrayCtx.1") ||
                       !wcscmp(activeCls, L"TetoDesk.WinPeek.1") ||
                       !wcscmp(activeCls, L"TetoDesk.DockOverflow.1");
    if (isTrayPopup) {
        // Keep current app label when interacting with the Windows tray or Teto tray flyout.
    } else if (active && pid != myPid && !onDesktop) {
        if (deskOn() && (p.bar || p.dock)) {
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (process) {
                wchar_t file[1024]{};
                DWORD n = 1024;
                if (QueryFullProcessImageNameW(process, 0, file, &n)) foreName = baseName(file);
                CloseHandle(process);
            }
        }
    } else {
        foreName = active == mainWnd ? L"Teto Desk" : tr(L"Рабочий стол", L"Desktop");
    }
}

// Unified atomic Dock + Windows taskbar reconciliation used by both updateDesk() and tick().
// Guarantees Explorer Shell_TrayWnd is hidden BEFORE Dock reveals (zero double-bar overlap) and
// rolls back Explorer immediately if Dock fails to appear.
bool reconcileDockPanel(bool allowCreate, bool &didReveal) {
    didReveal = false;
    auto &d = tiles[DOCK];
    if (!deskOn() || !p.dock) {
        if (d.handle) hideTile(d);
        syncTaskbar(false, false);
        return false;
    }

    bool wantBar = wantDockBarFill();
    if (!motion.dockReordering && wantBar != dockBarFill) {
        if (dockOverflowMenu.visible) dockOverflowMenu.hide();
        dockBarFill = wantBar;
        layoutDock();
        motion.dockNeedsPaint = true;
    }

    if (allowCreate && !d.handle) {
        place(DOCK, d);
        layer(DOCK);
    }

    if (wantDockSuppressed()) {
        if (systray::ctxMenu.visible) systray::ctxMenu.hide();
        if (systray::flyout.visible) systray::flyout.hide();
        if (systray::engine.isOverflowOpen()) systray::engine.closeOverflow();
        if (winPeek.visible) winPeek.hide();
        if (dockOverflowMenu.visible) dockOverflowMenu.hide();
        hiddenDock = true;
        dockEdgeSince = 0;
        motion.dockHiddenTarget = true;
        motion.dockHideT = 1.f;
        motion.dockNeedsPaint = false;
        if (d.visible) hideTile(d);
        syncTaskbar(false, false);
        return false;
    }

    // Not suppressed: TetoDesk owns the taskbar if replaceBar() & primary.
    if (dockAuto()) {
        syncTaskbar(false, d.handle != nullptr);
        return true;
    }

    dockEdgeSince = 0;
    hiddenDock = false;
    motion.dockHiddenTarget = false;
    if (!d.visible && d.handle) {
        motion.dockHideT = 0.f;
        motion.dockNeedsPaint = false;
        // Hide Windows taskbar first, then paint & show Dock in the same atomic pass.
        syncTaskbar(false, true);
        repaint(DOCK);
        if (dockAbove() && d.handle)
            SetWindowPos(d.handle, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER);
        else
            enforceZOrder();
        if (!d.visible || !IsWindowVisible(d.handle)) {
            restoreTaskbarWindows();
            return false;
        }
        didReveal = true;
    } else {
        syncTaskbar(false, d.handle != nullptr && d.visible);
    }
    return true;
}

void updateDesk(bool hard) {
    diagnostics::Scope trace(diagnostics::Phase::DesktopLayout);
    dimensions();
    bool prevBatch = batchingDComp;
    batchingDComp = true;

    if (hard) {
        freeTiles();
        wallDCompBroken = false;
    }
    if (!deskOn()) {
        freeTiles();
        syncTaskbar(true);
        videoMgr.desk.close();
        expanded = false;
        motion.snapIsland(false);
        batchingDComp = prevBatch;
        return;
    }
    if (!desktop || !IsWindow(desktop) || !IsWindow(defView)) {
        if (!findDesktop() && !wallFailed) {
            wallFailed = true;
            notify(tr(L"Слой обоев недоступен — виджеты работают отдельно", L"Wallpaper layer unavailable. Widgets are still active."));
        }
    }
    if (!wallUseDComp && (!sparse() || !particlesEnabled()) && particlesShown) {
        paintedBg = -1;
        particlesShown = false;
    }
    if (!wallUseDComp && sparse()) dropLayer(tiles[FX]);

    setWall();
    for (int k = 0; k < WALL; k++) {
        if (k == DOCK) continue; // Handled atomically with taskbar ownership below.
        auto &t = tiles[k];
        place(k, t);
        if (!isEnabled(k)) {
            dropLayer(t);
            continue;
        }
        if (!layer(k)) continue;
        if (k == ISLAND && p.top && (game || showWnd || locked))
            hideTile(t);
        else
            repaint(k);
    }
    if (!isEnabled(DOCK)) {
        dropLayer(tiles[DOCK]);
        syncTaskbar(false, false);
    } else {
        bool revealed = false;
        reconcileDockPanel(true, revealed);
        auto &dt = tiles[DOCK];
        if (!revealed && dt.handle && !wantDockSuppressed() &&
            !(dockAuto() && hiddenDock && motion.dockHideT >= 0.995f)) {
            repaint(DOCK);
        } else if (dt.handle && dockAuto() && hiddenDock && motion.dockHideT >= 0.995f) {
            hideTile(dt);
        }
    }
    enforceZOrder();
    if (!desktopEffectActive() || !wallRenderActive()) {
        particlesShown=false;
        if (wallUseDComp) {
            wallComp.clearFx();
            fxBuf.reset();
        } else {
            dropLayer(tiles[FX]);
        }
    } else if (!deskCovered && !showWnd) {
        drawEffect();
    }

    batchingDComp = prevBatch;
    if (!batchingDComp) {
        bool needRebuild = std::exchange(dcompNeedsRebuild, false);
        if (compositor.ready) {
            if (!compositor.commit() && compositor.isDeviceLost()) {
                compositor.recover();
                needRebuild = true;
            }
        }
        if (needRebuild && !hard) {
            if (compositor.isDeviceLost()) compositor.recover();
            updateDesk(true);
        }
    }
}

void revealIsland() {
    // Teto Desk 2.0 renders Dynamic Island morphing via MotionEngine::islandT per-pixel alpha
    // inside a clean hardware-composited canvas — no jagged SetWindowRgn clipping!
    islandOpenAt = 0;
}

void islandSize(bool open) {
    if (!p.island || !deskOn()) return;
    expanded = open;
    entered = leaving = 0;
    if (!open) pinnedIsland = false;
    auto &t = tiles[ISLAND];
    t.b = Buttons{};
    if (testing && motion.instant)
        motion.snapIsland(open);
    else
        motion.setIsland(open);
    place(ISLAND, t);
    repaint(ISLAND);
    if (t.handle) {
        HWND zTarget = p.top ? HWND_TOPMOST : (GetParent(t.handle) ? HWND_TOP : HWND_BOTTOM);
        SetWindowPos(t.handle, zTarget, 0, 0, 0, 0,
                     SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    }
    setTimerRate(16);
}

bool dockUpdatePending = false;
void receiveDock() {
    // Keep menu selections and pointer capture bound to their original targets.
    if (modal || dragging || studioButtons.down >= 0) return;
    dockUpdatePending = false;
    auto next = taskbar::tracker.take();
    if (!next) return;
    pins.swap(next->pins);
    openApps.swap(next->open);
    wpePath.swap(next->wallpaper);
    layoutDock(&next->pins, &next->open);
    if (dockOverflowMenu.visible) dockOverflowMenu.sync(dockOverflow);
    motion.dockNeedsPaint = true;
    if (IsWindowVisible(mainWnd) && (page == 0 || page == 3 || page == 6))
        InvalidateRect(mainWnd, nullptr, FALSE);
    setTimerRate(16);
}

Ticks peekHoverAt = 0;
wstring peekHoverKey;
Ticks peekLeaveAt = 0;

void updateWinPeekHover(Ticks n, POINT pt, Tile &d) {
    if (testing || closing || modal || dragging || motion.dockReordering || systray::isAnyOpen() ||
        dockOverflowMenu.visible || !deskOn() || !p.dock || !d.visible || game || showWnd || locked) {
        peekHoverAt = 0;
        peekHoverKey.clear();
        peekLeaveAt = 0;
        if (winPeek.visible) winPeek.hide();
        return;
    }

    // A snapshot may arrive between press and release. Keep the captured row stable.
    if (winPeek.visible && winPeek.btns.down>=0 && GetCapture()==winPeek.hwnd) return;
    int hotId = d.b.hot;
    const DockApp *hotApp = (hotId >= 0 && inTile(d, pt, 2)) ? dockApp(hotId) : nullptr;
    if (hotApp && !hotApp->windows.empty()) {
        int slIdx = motion.rail.index(hotId);
        if (slIdx >= 0 && slIdx < motion.rail.count) {
            float centre = dockWidth() * .5f;
            float sx = centre + motion.rail.slots[slIdx].x + motion.rail.slots[slIdx].reorderOffset;
            float zScale = max(0.25f, d.z);
            bool barMode = dockBarFill && !testing;
            int taskStrip = int(displays::active.rect.bottom) - int(area.bottom);
            float rawBar = (taskStrip >= 24) ? float(taskStrip) / zScale : 38.f;
            float barH = barMode ? clamp(rawBar, 36.f, 48.f) : 60.f;
            float capTop = barMode ? (float(heights[DOCK]) - barH) : (float(heights[DOCK]) - 64.f);
            int ax = d.x + int(roundf(sx * d.z));
            int ay = d.y + int(roundf(capTop * d.z));
            int halfW = int(ceilf(DockLayout::STEP * .5f * d.z)) + 4;
            RECT iconRc{ax - halfW, ay - 6, ax + halfW, d.y + d.h};

            peekLeaveAt = 0;
            if (winPeek.visible && winPeek.appKey == hotApp->key) {
                winPeek.iconRect = iconRc;
                winPeek.syncIfOpen(*hotApp);
                return;
            }
            if (winPeek.visible && winPeek.appKey != hotApp->key) {
                peekHoverKey = hotApp->key;
                peekHoverAt = n;
                winPeek.show(*hotApp, ax, ay, iconRc);
                return;
            }
            if (peekHoverKey != hotApp->key) {
                peekHoverKey = hotApp->key;
                peekHoverAt = n;
            } else if (peekHoverAt && n >= peekHoverAt + 140) {
                winPeek.show(*hotApp, ax, ay, iconRc);
            }
            return;
        }
    }

    peekHoverAt = 0;
    peekHoverKey.clear();
    if (!winPeek.visible) return;

    // Keep popup alive while cursor sits inside WinPeek OR crosses the vertical bridge above the hovered icon.
    const RECT &pr = winPeek.screenRect;
    const RECT &ir = winPeek.iconRect;
    bool inPopup = pt.x >= pr.left - 8 && pt.x <= pr.right + 8 && pt.y >= pr.top - 8 && pt.y <= pr.bottom + 8;
    bool inBridge = pt.x >= ir.left - 6 && pt.x <= ir.right + 6 &&
                    pt.y >= pr.bottom - 4 && pt.y <= ir.bottom + 4;
    if (inPopup || inBridge) {
        peekLeaveAt = 0;
        // Refresh live window list if anything opened/closed while inspecting.
        for (const auto *grp : {&pins, &openApps})
            for (const auto &a : *grp)
                if (a.key == winPeek.appKey) {
                    winPeek.syncIfOpen(a);
                    return;
                }
        winPeek.hide(); // final unpinned window vanished from both groups
        return;
    }
    if (!peekLeaveAt) peekLeaveAt = n;
    else if (n >= peekLeaveAt + 220) {
        peekLeaveAt = 0;
        winPeek.hide();
    }
}

// Do not evict caches during short Alt+Tab transitions or a live preview.
struct IdleGraphicsBudget {
    Ticks since = 0;
    bool trimmed = false;
    bool due(bool idle, Ticks t, bool busy = false) {
        if (!idle) { since = 0; trimmed = false; return false; }
        if (!since) since = t;
        if (trimmed || busy || t - since < 10000) return false;
        trimmed = true;
        return true;
    }
};

void releaseIdleGraphics() {
    diagnostics::Scope trace(diagnostics::Phase::IdleGraphics);
    // The visible frame and the decoder stay intact. The next FX pass
    // reconstructs its CPU scratch from the current animation time.
    fxBuf.reset();
    wallComp.releaseUpload();
    studioRaster::release();
    compositor.trimIdleCaches();
}

void tick() {
    diagnostics::Scope trace(diagnostics::Phase::Tick);
    {
        diagnostics::Scope audioTrace(diagnostics::Phase::AudioPoll);
        sound.publish();
    }
    if(recovery::armed && now()-epoch>20000)recovery::healthy();
    {
        diagnostics::Scope snapshotTrace(diagnostics::Phase::PopupSync);
        if (dockUpdatePending) receiveDock();
        if (systray::snapshotDeferred && systray::flyout.btns.down < 0) {
            systray::receiveSnapshot();
            if (systray::flyout.visible) systray::flyout.paint();
            motion.dockNeedsPaint = true;
        }
    }
    Ticks n = now();
    bool studioOn = IsWindowVisible(mainWnd) && !IsIconic(mainWnd);

    bool prevBatch = batchingDComp;
    batchingDComp = true;

    // A fullscreen transition can keep the same foreground HWND.
    static Ticks probeAt = 0;
    static bool wasMonitorSized = false;
    if (n >= probeAt) {
        probeAt = n + 64;
        HWND fgWindow = GetForegroundWindow();
        RECT bounds{};
        bool monitorSized = fgWindow && GetWindowRect(fgWindow, &bounds) &&
                            matchesMonitorEdges(bounds, displays::active.rect);
        if (monitorSized != wasMonitorSized || fgWindow != lastPanelForeground) nextCheck = 0;
        wasMonitorSized = monitorSized;
    }
    bool didDockRevealOnCheck = false;
    if (n >= nextCheck) {
        diagnostics::Scope shellTrace(diagnostics::Phase::ForegroundScan);
        nextCheck = n + 560;
        if (deskOn() && desktop && (!IsWindow(desktop) || !IsWindow(defView))) updateDesk(true);
        if (deskOn() && !desktop && findDesktop()) updateDesk(false);
        if (deskOn() && wallRenderActive() && desktop && defView) {
            enforceZOrder();
        }
        checkForeground();
        if (musicEditor.onDesktop && (game || locked || showWnd || paused || !p.overlays || !deskOn() || !wallRenderActive() ||
            p.effect != 5 || p.mode != musicEditor.mode || musicEditor.startDisplayKey != displays::active.key))
        {
            const bool canRestore = !game && !locked && !showWnd;
            musicDrag::stop(false, canRestore);
            if (!canRestore) cancelMusicEditor();
        }
        HWND foreground = GetForegroundWindow();
        bool changed = foreground != lastPanelForeground;
        lastPanelForeground = foreground;
        if (updater::engine.visible && (game || showWnd || locked)) updater::engine.hidePopup();
        // Refresh cached visibility BEFORE atomic Dock/taskbar reconciliation so shell-hidden popups recover immediately.
        for (int k : {ISLAND, DOCK}) {
            auto &t = tiles[k];
            if (t.handle && t.visible && !IsWindowVisible(t.handle)) t.visible = false;
        }
        if (isEnabled(DOCK)) {
            reconcileDockPanel(false, didDockRevealOnCheck);
            auto &dt = tiles[DOCK];
            if (dt.visible && dockAbove()) repairDockOrder(dt.handle, foreground, changed);
        } else {
            syncTaskbar(false, false);
        }
        if (isEnabled(ISLAND) && p.top) {
            auto &it = tiles[ISLAND];
            if (game || showWnd || locked) {
                if (it.visible) hideTile(it);
            } else if (!it.visible && it.handle) {
                repaint(ISLAND);
            }
        }
        deskCorner.sync(deskOn() && p.dock && displays::active.primary && replaceBar() && !dockBarFill && !yieldDockToShell() && !game && !showWnd && !locked);
        bool media = (deskOn() && (!p.eco || !deskCovered || p.top) && (p.island || (p.widgets & 6))) ||
                     (studioOn && (page == 0 || page == 4)) || showType == 1;
        if(mediaKick)mediaDemand(!recovery::safe && media && !locked);
    }

    if (focusEnd && n >= focusEnd) {
        focusEnd = 0;
        remaining = 0;
        focusAutoPaused = false;
        if (p.osd) island2::state.showFocus(tr(L"Сеанс фокуса завершён!", L"Focus complete!"));
        NOTIFYICONDATAW ni{sizeof(ni)};
        ni.hWnd = mainWnd;
        ni.uID = 1;
        ni.uFlags = NIF_INFO;
        wcscpy(ni.szInfoTitle, L"Teto Desk");
        wcscpy(ni.szInfo, tr(L"Сеанс фокуса завершён. Пора отдохнуть", L"Time for a break"));
        Shell_NotifyIconW(NIM_MODIFY, &ni);
    }

    bool active = (deskOn() && !locked && !showWnd && !(p.eco && deskCovered));
    bool animate = active && !paused;
    bool fxLiveOnDesk = wallRenderActive() && desktopEffectActive();
    bool studioEditorLive = musicEditor.open && p.overlays != 0 && musicEditor.draft.opacityPct > 0;
    bool live = !recovery::safe && studioOn && ((page == 1 && desktopEffectActive()) || (page == 4 && (!musicEditor.open || studioEditorLive))) && !showWnd && !(p.eco && deskCovered);
    bool full = showType == 1;
    bool listen = p.audio && !paused && !locked &&
                  (full || (live && ((page == 4 && (!musicEditor.open || studioEditorLive)) || (desktopEffectActive() && p.effect == 5))) ||
                   (active && (p.island || p.dock || (p.widgets & 6) || (fxLiveOnDesk && p.effect == 5))) ||
                   (expanded && p.top && !game));

    // Synchronize Media Foundation / WIC GIF live video players for desktop (Win10 + Win11) and Studio/Stage previews
    bool deskVideoWant = wallRenderActive() && tiles[WALL].visible && videoMgr.hasVideo(wallLib::desktopSlot());
    bool stageNeedsVideo = showWnd && showType == 1 && stageWall && videoMgr.hasVideo(choice);
    bool studioNeedsVideo = !recovery::safe && studioOn && (page == 0 || page == 1) && !(p.eco && deskCovered) && videoMgr.hasVideo(choice);
    bool previewVideoWant = stageNeedsVideo || (studioNeedsVideo && !showWnd);
    bool deskVideoPaused = paused || locked || !active;
    bool previewVideoPaused = paused || locked;
    videoMgr.sync(deskVideoWant, wallLib::desktopSlot(), deskVideoPaused, previewVideoWant, choice, previewVideoPaused, wallUseDComp);

    // Present new decoded live video/GIF frame to desktop wallpaper (zero-copy GPU DComp OR Win10 CPU ULW fallback)
    bool wallUpdated = false;
    if (deskVideoWant && videoMgr.desk.isOpen() && !locked && !showWnd && (!p.eco || !deskCovered || lastWallVideoSeq == 0)) {
        diagnostics::Scope trace(diagnostics::Phase::VideoPresent);
        if (wallUseDComp) {
            if (videoMgr.desk.presentTo(wallComp, tiles[WALL].handle, sw, sh, lastWallVideoSeq)) {
                wallUpdated = true;
                tiles[WALL].last = n;
                // Once GPU frame 0 is live and Studio is closed, drop the temporary CPU poster copy
                // (keep custom video posters when Music overlay is selected so reopening Music Editor
                // never spawns a synchronous MF decoder inside WM_PAINT).
                const int dSlot = wallLib::desktopSlot();
                if (!studioOn && videoMgr.posters[dSlot] && !(p.effect == 5 && dSlot >= CUSTOM_BG)) {
                    videoMgr.posters[dSlot].reset();
                    videoMgr.posterSrc[dSlot].clear();
                }
            } else if (compositor.isDeviceLost()) {
                compositor.recover();
                dcompNeedsRebuild = true;
            }
        } else {
            tiles[WALL].s.reset(sw, sh);
            if (tiles[WALL].s.data && videoMgr.desk.presentToSurface(tiles[WALL].s, lastWallVideoSeq)) {
                pushLayer(tiles[WALL]);
                wallUpdated = true;
                tiles[WALL].last = n;
            }
        }
    }

    // Advance smooth wallpaper crossfade on theme/video switch (320ms cubic-bezier ease-out)
    if (wallFading && wallUseDComp && tiles[WALL].visible) {
        float t = MotionEngine::easeOut(clamp(float(n - wallFadeStart) / 320.f, 0.f, 1.f));
        wallComp.setCrossfade(t);
        if (t >= 0.998f) wallFading = false;
        wallUpdated = true;
    }

    // Track preview video frames for fullscreen Stage (Studio invalidation is also handled in Events.hpp)
    bool previewFrameReady = false;
    if (previewVideoWant && !paused) {
        wstring vp = videoMgr.resolveSlotPath(choice);
        uint64_t seq = (videoMgr.desk.isOpen() && videoMgr.desk.path == vp)
                           ? videoMgr.desk.frameSeq.load()
                           : videoMgr.uiPreview.frameSeq.load();
        if (seq != lastPreviewVideoSeq && (stageNeedsVideo || n >= imageTime)) {
            lastPreviewVideoSeq = seq;
            previewFrameReady = true;
        }
    }

    int curFps = displays::fps();
    int frame = max(4, 1000 / curFps);
    // Allow 1ms integer-tick slack on QPC-driven high-Hz ticks without making due unconditionally true.
    bool due = (n + (timerRate < 0 ? 1 : 0)) >= imageTime;
    if (due) imageTime = n + frame;
    // WASAPI loopback packets arrive every ~10ms; cap FFT/audio polling at ~60Hz so 120/200Hz never wastes CPU.
    if (listen && n >= soundTime) {
        soundTime = n + max(16, frame);
        diagnostics::Scope audioTrace(diagnostics::Phase::AudioPoll);
        sound.step(true);
    } else if (!listen) {
        diagnostics::Scope audioTrace(diagnostics::Phase::AudioPoll);
        sound.step(false);
    }

    if (n >= slowTime) {
        diagnostics::Scope periodicTrace(diagnostics::Phase::SlowTasks);
        if(!testing && !modal && !dragging && agenda::newDay(p,agenda::dateKey(today()))) {
            auto nowDt = today();
            if (agenda::followToday) {
                if (calAnim::activeDay > 0 &&
                    (agenda::month.wYear != nowDt.wYear || agenda::month.wMonth != nowDt.wMonth))
                    calAnim::closeDay();
                agenda::loadMonth(nowDt);
            }
            settings(true);
            if(tiles[CALENDAR].visible)repaint(CALENDAR);
            if(tiles[NOTES].visible)repaint(NOTES);
            if(tiles[ISLAND].visible)repaint(ISLAND);
        }
        slowTime = n + 1000;
        if (studioOn || (active && ((p.widgets & (1 << SYSTEMINFO)) || p.bar || p.dock)) || dockBarFill)
            load.read();
        if (dockBarFill && tiles[DOCK].visible) motion.dockNeedsPaint = true;
        if (active || expanded || live || (deskOn() && p.island && p.top && !game && !locked)) sound.levels();
        if (studioOn && !(p.eco && deskCovered)) InvalidateRect(mainWnd, nullptr, FALSE);
        if (isEnabled(WEATHER)) askWeather();
        if (p.focusAutoPause && p.focusIdleMin > 0 && focusEnd && !locked && !testing) {
            LASTINPUTINFO lii{sizeof(lii)};
            if (GetLastInputInfo(&lii)) {
                DWORD idleMs = GetTickCount() - lii.dwTime;
                if (idleMs >= DWORD(p.focusIdleMin) * 60000u) {
                    remaining = focusLeft();
                    focusEnd = 0;
                    focusAutoPaused = true;
                    if (p.osd) island2::state.showFocus(tr(L"Фокус на паузе (простой)", L"Focus paused (idle)"));
                    if (isEnabled(FOCUS)) repaint(FOCUS);
                    if (isEnabled(ISLAND)) repaint(ISLAND);
                }
            }
        }
    }
    if ((live && due && !paused && (page == 4 || particlesEnabled())) || (studioNeedsVideo && previewFrameReady))
        InvalidateRect(mainWnd, nullptr, FALSE);

    if (showWnd) {
        batchingDComp = prevBatch;
        if (compositor.ready && compositor.dirty) compositor.commit();
        if ((due && (!paused || now() < showHint + 1200)) || (stageNeedsVideo && previewFrameReady) || showType != 1)
            InvalidateRect(showWnd, nullptr, FALSE);
        setTimerRate((showType == 1 && !paused) ? min(16, frame) : 32);
        return;
    }

    // Fast 180ms volume poll when Island OSD is enabled so hardware volume keys pop instantly
    if (n >= volPollTime && deskOn() && p.island && p.osd && !game && !locked && !showWnd) {
        volPollTime = n + 180;
        diagnostics::Scope audioTrace(diagnostics::Phase::AudioPoll);
        sound.levels();
    }

    POINT pt{};
    GetCursorPos(&pt);
    bool dockAnimating = false;
    bool islandMorphing = false;
    diagnostics::setPhase(diagnostics::Phase::IslandUpdate);
    bool hasLiveLyric = islandHasLiveLyric();
    bool island2Live = deskOn() && p.island && island2::state.step(n, game || showWnd || locked, hasLiveLyric);
    bool notesAnimating = deskOn() && notesAnim::step(n);
    bool calAnimating = deskOn() && calAnim::step(n);

    if (deskOn()) {
        Tile &is = tiles[ISLAND], &d = tiles[DOCK];
        if (is.visible && !modal && !dragging) {
            bool over = false;
            if (p.top) {
                if (expanded) {
                    // Topmost Island covers its card + 12px transparent gap + floating pill;
                    // keeping hover alive across the gap lets the cursor reach the tab pill cleanly
                    // while ULW_ALPHA alpha=0 still passes clicks through the gap.
                    over = inTile(is, pt, 8);
                } else {
                    int bezelH = max(38, int(ceilf(heights[ISLAND] * is.z)) + 4);
                    bool overBezel = pt.y >= area.top && pt.y <= area.top + bezelH &&
                                     pt.x >= is.x - 10 && pt.x < is.x + is.w + 10;
                    over = overBezel || (inTile(is, pt, 0) && WindowFromPoint(pt) == is.handle);
                    if (over && !entered) entered = n;
                }
            } else {
                HWND wp = WindowFromPoint(pt);
                over = expanded
                           ? (inTile(is, pt, 8) && (wp == is.handle || wp == defView || wp == desktop))
                           : (inTile(is, pt, 0) && wp == is.handle);
            }
            if (over && !expanded && p.hover && entered && n - entered > 180) islandSize(true);
            if (!over) {
                entered = 0;
                if (expanded && !pinnedIsland) {
                    if (!leaving)
                        leaving = n;
                    else if (n - leaving > 620)
                        islandSize(false);
                }
            } else
                leaving = 0;
        }

        // Sync collapsed ISLAND canvas width cleanly (216 normal <-> 356 when OSD or Live Lyrics active)
        if (is.visible && !expanded && motion.islandT <= 0.001f) {
            int wantW = int(ceilf(islandCollapsedCanvasW() * is.z));
            if (abs(is.w - wantW) > 4) repaint(ISLAND);
        }
        islandMorphing = (!motion.instant && motion.islandT > 0.001f && motion.islandT < 0.999f);
        if (is.visible && island2Live && dragging != is.handle) repaint(ISLAND);
        if (notesAnimating) {
            if (tiles[NOTES].visible && dragging != tiles[NOTES].handle) repaint(NOTES);
            if (notesAnim::copiedInIsland && is.visible && dragging != is.handle) repaint(ISLAND);
        }
        if (calAnimating && tiles[CALENDAR].visible && dragging != tiles[CALENDAR].handle) repaint(CALENDAR);

        diagnostics::setPhase(diagnostics::Phase::DockUpdate);
        bool revealDock = false;
        // Adaptive bottom Dock bar:
        // - Fullscreen games / game-originated Start / Stage / Lock screen -> instant hide, zero flicker.
        // - autohide == 0 + maximized/overlapping window -> transform cleanly into full-width Teto Bottom Bar
        //   filling the exact bottom 48px strip flush against maximized apps (always visible, zero gap!).
        // - autohide == 0 + empty desktop -> airy floating Familiar 2.0 Dock pill over live wallpaper.
        // - autohide == 1 -> smooth edge-triggered reveal.
        bool wantBarFill = wantDockBarFill();
        if (!motion.dockReordering && wantBarFill != dockBarFill) {
            if (dockOverflowMenu.visible) dockOverflowMenu.hide();
            dockBarFill = wantBarFill;
            layoutDock();
            motion.dockNeedsPaint = true;
        }
        if (p.dock && !testing && wantDockSuppressed()) {
            if (systray::ctxMenu.visible) systray::ctxMenu.hide();
            if (systray::flyout.visible) systray::flyout.hide();
            if (systray::engine.isOverflowOpen()) systray::engine.closeOverflow();
            if (winPeek.visible) winPeek.hide();
            if (dockOverflowMenu.visible) dockOverflowMenu.hide();
            hiddenDock = true;
            dockEdgeSince = 0;
            motion.dockHiddenTarget = true;
            motion.dockHideT = 1.f;
            motion.dockNeedsPaint = false;
            if (d.visible) hideTile(d);
        } else if (p.dock && dockAuto() && !dragging && !testing) {
            int dockEdge = (!testing && displays::active.primary && replaceBar())
                               ? int(displays::active.rect.bottom)
                               : int(area.bottom);
            bool atEdge = pt.y < displays::active.rect.bottom && pt.y >= dockEdge - 4 && pt.x >= d.x - 24 && pt.x < d.x + d.w + 24;
            if (atEdge) {
                if (!dockEdgeSince) dockEdgeSince = n;
            } else {
                dockEdgeSince = 0;
            }
            bool overVisible = d.visible && !hiddenDock && inTile(d, pt, 8);
            bool reveal = overVisible || desktopMenuVisible || systray::isAnyOpen() || winPeek.visible ||
                          dockOverflowMenu.visible || (atEdge && n >= dockEdgeSince + 110);
            if (reveal) wakeDock = n + 750;
            hiddenDock = n > wakeDock;
            motion.dockHiddenTarget = hiddenDock;
            if (!hiddenDock && !d.visible && d.handle) {
                revealDock = true;
            } else if (hiddenDock && motion.dockHideT >= 0.995f && d.visible) {
                hideTile(d);
            }
        } else if (!didDockRevealOnCheck) {
            dockEdgeSince = 0;
            hiddenDock = false;
            motion.dockHiddenTarget = false;
            if (p.dock && !d.visible && d.handle && !game && !showWnd && !locked && !yieldDockToShell()) {
                motion.dockHideT = 0.f;
                syncTaskbar(false, true);
                revealDock = true;
            }
        }

        updateWinPeekHover(n, pt, d);

        // Never repaint a completely hidden Dock on background WinEvents!
        // Note: Dock never moves its window on mouse drag, so repainting while dragging == d.handle
        // is required for live 60fps in-Dock drag-to-reorder animation.
        dockAnimating = revealDock || (d.visible && (motion.dockNeedsPaint || motion.tileDirty(DOCK) ||
                                                     motion.dockReordering || motion.dockDropping()));
        if ((dragging != d.handle || motion.dockReordering || d.b.down >= 0) && (revealDock || d.visible) &&
            (dockAnimating || (d.visible && animate && due && p.audio && n < sound.lastSound + 1200))) {
            motion.dockNeedsPaint = false;
            repaint(DOCK);
            if (revealDock) {
                if (dockAbove() && d.handle)
                    SetWindowPos(d.handle, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER);
                else
                    enforceZOrder();
                if (!dockAuto() && (!d.visible || !IsWindowVisible(d.handle)))
                    restoreTaskbarWindows();
            }
        }

        for (int k = 0; k < WALL; k++) {
            auto &t = tiles[k];
            if (!t.visible || k == DOCK || dragging == t.handle ||
                (!active && !(k == ISLAND && p.top)))
                continue;
            // Submit all dirty interactive layers before the single frame commit.
            if (motion.tileDirty(k)) {
                repaint(k);
                continue;
            }

            int rate = 1000;
            if (k == CLOCK) {
                // Continuous 60fps millisecond sweep for analog clock; 1Hz for digital clock.
                rate = (p.analog && animate) ? frame : 980;
            } else if (k == FOCUS || k == WORLD || k == SYSTEMINFO || k == BARR || k == BARL) {
                rate = 980;
            } else if (k == GLOBE) {
                rate=48; // ~20 Hz idle snow. Tap and lighting still use the dirty path above.
            } else if (k == FACE) {
                bool animated=!paused && (song.playing || sound.energy>.003f || !p.tape ||
                                           p.signal==1 || p.signal==2 || p.signal==4);
                rate=animated?max(frame,32):750;
                if(!animated && p.signal==0 && !paused && faceBlink!=blinkNow())rate=0;
            } else if (k == MUSIC || k == ISLAND) {
                bool frequent=!paused && (song.playing || motion.waveAmp>.002f ||
                          (k==ISLAND && (islandLarge() || sound.energy>.003f)));
                rate=frequent?(k==MUSIC?max(frame,32):frame):750;
            } else {
                rate = k == WEATHER ? 2200 : 30000;
            }
            if (n >= t.last + rate) repaint(k);
        }

        // Pace CPU ambient FX cleanly: ~24fps during active Dock/Island motion, ~30fps for sparse particles,
        // and <=40fps for continuous full-screen GDI+ overlays so 120/200Hz displays don't saturate a CPU core.
        int fxInterval = (dockAnimating || islandMorphing) ? max(frame, 42) :
                         sparse() ? max(frame, 33) : max(frame, 25);
        if (animate && fxLiveOnDesk && n >= fxTime) {
            fxTime = n + fxInterval;
            drawEffect();
        } else if ((!animate || !fxLiveOnDesk) && particlesShown) {
            drawEffect();
        }
        if ((!animate || !fxLiveOnDesk) && !wallUseDComp && tiles[FX].s.dc) tiles[FX].s.reset();
        if ((!animate || !sparse()) && !wallUseDComp && !deskVideoWant && tiles[WALL].s.dc) tiles[WALL].s.reset();
    }

    diagnostics::setPhase(diagnostics::Phase::Tick);
    batchingDComp = prevBatch;
    if (!batchingDComp) {
        bool needRebuild = std::exchange(dcompNeedsRebuild, false);
        if (compositor.ready && compositor.dirty) {
            if (!compositor.commit() && compositor.isDeviceLost()) {
                compositor.recover();
                needRebuild = true;
            }
        }
        if (needRebuild) {
            if (compositor.isDeviceLost()) compositor.recover();
            updateDesk(true);
        }
    }

    static IdleGraphicsBudget graphicsBudget;
    bool idleGraphics = compositor.ready && (locked || (p.eco && deskCovered)) &&
                        !showWnd && !previewVideoWant && !wallFading;
    // The full-width dock repaints its clock every second. A busy tick
    // defers maintenance but does not interrupt wallpaper inactivity.
    bool busyGraphics = dragging || dockAnimating || islandMorphing || notesAnimating || calAnimating || motion.hasActiveAnimation();
    if (graphicsBudget.due(idleGraphics, n, busyGraphics)) releaseIdleGraphics();

    // Adaptive timer rate: engage >60Hz FrameClock ONLY when kinetic UI/drag/analog/high-FPS video benefits;
    // keep idle 24-60fps video wallpapers on a lean 16-33ms poll so 120/200Hz monitors don't burn idle CPU.
    bool islandLive = deskOn() && p.island && p.top && !game && !locked && !paused &&
                      (song.playing || sound.energy > 0.003f || islandLarge() || motion.waveAmp > 0.002f || island2Live);
    bool desktopKinetic = animate && ((tiles[FACE].visible && (sound.energy>.003f || song.playing || !p.tape || p.signal==1 || p.signal==2 || p.signal==4)) ||
                                      (p.analog && (p.widgets & (1 << CLOCK)) != 0) ||
                                      ((p.widgets & (1 << MUSIC)) != 0 && (song.playing || sound.energy > 0.003f)));
    bool deskVideoLive = deskVideoWant && animate && videoMgr.desk.isOpen();
    bool highFpsVideo = deskVideoLive && videoMgr.desk.sourceFps.load(std::memory_order_relaxed) > 62;
    bool uiKinetic = motion.hasActiveAnimation() || (tiles[DOCK].visible && motion.dockNeedsPaint) ||
                     dragging != nullptr || island2Live || notesAnimating || calAnimating || winPeek.visible || peekHoverAt != 0 ||
                     systray::snapshotDeferred ||
                     wallFading || islandMorphing || dockAnimating || islandLive || desktopKinetic || highFpsVideo;
    if (uiKinetic) {
        setTimerRate(16, true);
    } else if (deskVideoLive || (previewVideoWant && !paused)) {
        int vidFps = deskVideoLive ? min(curFps, max(15, videoMgr.desk.sourceFps.load(std::memory_order_relaxed)))
                                   : min(curFps, 30);
        int vidPoll = clamp(500 / max(15, vidFps), 16, 33);
        setTimerRate(vidPoll, false);
    } else if (listen || live || (animate && fxLiveOnDesk) || (active && tiles[GLOBE].visible)) {
        int paced = live || (animate && fxLiveOnDesk && !sparse()) ? clamp(frame, 20, 33) : 33;
        setTimerRate(paced, false);
    } else if (p.top || expanded) {
        setTimerRate(80, false);
    } else if (studioOn) {
        setTimerRate(120, false);
    } else {
        setTimerRate(250, false);
    }
}

// Single UI-thread deadline, no polling thread or system timer resolution change.
struct FrameClock {
    HANDLE handle = nullptr;
    LONGLONG period = 0, deadline = 0;
    bool failed = false;
    ~FrameClock() { if (handle) CloseHandle(handle); }
    void stop() {
        if (period) CancelWaitableTimer(handle);
        period = 0;
    }
    bool arm() {
        LARGE_INTEGER q{}, f{};
        QueryPerformanceCounter(&q);
        QueryPerformanceFrequency(&f);
        auto t = LONGLONG(double(q.QuadPart) * (1.e7 / f.QuadPart));
        deadline += period;
        if (deadline <= LONGLONG(t)) deadline = t + period;
        LARGE_INTEGER due{};
        due.QuadPart = LONGLONG(t) - deadline;
        if (SetWaitableTimer(handle,&due,0,nullptr,nullptr,FALSE)) return true;
        failed = true;
        stop();
        return false;
    }
    bool start(int fps) {
        if (failed) return false;
        if (period == 10000000 / fps) return true;
        if (!handle) handle = CreateWaitableTimerExW(nullptr,nullptr,0x2 /* HIGH_RESOLUTION */,SYNCHRONIZE|TIMER_MODIFY_STATE);
        if (!handle) { failed = true; return false; }
        period = 10000000 / fps;
        deadline = 0;
        return arm();
    }
} frameClock;

// DefWindowProc and native menus run their own message pump. During that
// time only, let Windows post the same one-shot frame deadline to the UI.
constexpr UINT wmNestedFrame = WM_APP + 116;
struct NestedFrames {
    unsigned depth = 0;
    HANDLE registration = nullptr;

    static VOID CALLBACK ready(PVOID window, BOOLEAN) {
        PostMessageW(static_cast<HWND>(window), wmNestedFrame, 0, 0);
    }
    bool attach() {
        if (!depth || registration || !frameClock.period) return true;
        HANDLE wait = nullptr;
        if (!RegisterWaitForSingleObject(&wait, frameClock.handle, ready, mainWnd, INFINITE, WT_EXECUTEDEFAULT))
            return false;
        registration = wait;
        return true;
    }
    void enter() {
        ++depth;
        if (!attach()) setTimerRate(16, false);
    }
    void leave(bool shutdown = false) {
        if (!shutdown && (!depth || --depth)) return;
        depth = 0;
        if (!registration) return;
        UnregisterWaitEx(registration, INVALID_HANDLE_VALUE);
        registration = nullptr;
        MSG msg{};
        while (PeekMessageW(&msg, mainWnd, wmNestedFrame, wmNestedFrame, PM_REMOVE)) {}
        // The wait may have consumed the last signal just before unregistration.
        if (!shutdown && frameClock.period && !frameClock.arm()) setTimerRate(16, false);
    }
} nestedFrames;

void setTimerRate(int v, bool allowHighHz) {
    if (!testing && mainWnd && !game && !locked && allowHighHz && displays::fps() > 60 && v <= 16 && frameClock.start(displays::fps()) && nestedFrames.attach()) {
        if (timerRate > 0) KillTimer(mainWnd,1);
        timerRate = -displays::fps();
        return;
    }
    frameClock.stop();
    if (v != timerRate && mainWnd) {
        timerRate = v;
        SetTimer(mainWnd, 1, v, nullptr);
    }
}
