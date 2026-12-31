#pragma once
#include "Actions.hpp"
#include <wtsapi32.h>

UINT taskbarReady = 0;
constexpr UINT wmHookWheel = WM_APP + 29;
constexpr UINT wmResolveScene = WM_APP + 113;
static void handleTileWheel(int k, int wheel, POINT screenPt, bool altDown, bool ctrlDown);
HCURSOR curArrow = nullptr, curHand = nullptr, curSizeAll = nullptr, curSizeWE = nullptr;

void showStudio(int tab) {
    if (musicEditor.onDesktop) musicDrag::stop(false, false);
    if (tab >= 0) {
        if (tab != 4 && musicEditor.open && !musicEditor.onDesktop) cancelMusicEditor();
        if(tab!=page)wallLib::thumbs.clear();
        page = tab;
        if (testing && motion.instant)
            motion.snapPage(page);
        else
            motion.onPageChange(page);
    }
    if (!mainWnd) return;
    if (showWnd) finishShow();
    if (page == 6) {
        linked = startLink();
    }
    if (page == 5 && !testing) { autoStart = loginStart::refresh(); loginStart::measure(); }
    if (IsIconic(mainWnd)) ShowWindow(mainWnd, SW_RESTORE);
    ShowWindow(mainWnd, testing ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!testing) SetForegroundWindow(mainWnd);
    if (!testing && p.resolveScene && !recovery::safe) PostMessageW(mainWnd,wmResolveScene,0,0);
    InvalidateRect(mainWnd, nullptr, FALSE);
    nextCheck = 0;
    setTimerRate(16);
}

void releaseStudioSurfaces() {
    wallLib::thumbs.clear();
    mainBuf.reset();
    musicEditor.releaseScratch();
    studioRaster::release();
    purge();
    for(int i=0;i<=wallLib::deskSlot;++i) {
        if(i==wallLib::desktopSlot()) continue;
        videoMgr.posters[i].reset();
        videoMgr.posterSrc[i].clear();
    }
}

void hideStudio() {
    if (musicEditor.open && !musicEditor.onDesktop) cancelMusicEditor();
    commands::visible=false;
    ShowWindow(mainWnd, SW_HIDE);
    releaseStudioSurfaces();
    nextCheck = 0;
}

void tray(bool show = true) {
    if (testing) return;
    NOTIFYICONDATAW ni{sizeof(ni)};
    ni.hWnd = mainWnd;
    ni.uID = 1;
    ni.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    ni.uCallbackMessage = wmTray;
    ni.hIcon = appIcon;
    wcscpy(ni.szTip, L"Teto Desk");
    Shell_NotifyIconW(show ? NIM_ADD : NIM_DELETE, &ni);
}

enum class DockVerb { Open, New, Pin, Unpin, Select, Close, Topmost };
struct DockCommand {
    DockVerb verb;
    size_t app, window;
};

wstring menuText(const wstring &s) {
    wstring result;
    for (wchar_t ch : s.substr(0, 90)) {
        if (ch == L'&') result += L'&';
        result += ch < 32 ? L' ' : ch;
    }
    return result;
}

void closeDockWindow(AppWindow window) {
    using taskbar::CloseResult;
    auto result=taskbar::requestClose(window);
    if(!testing)taskbar::tracker.afterClose();
    switch(result) {
    case CloseResult::Posted: break; // WinEvent / rescan decides whether to remove the row.
    case CloseResult::Dialog: {
        HWND popup=GetLastActivePopup(window.handle);
        if (!testing && popup && popup!=window.handle && IsWindowVisible(popup))
            SetForegroundWindow(popup);
        desktopNotice(tr(L"Сначала ответьте на запрос приложения.",L"Respond to the app dialog first."));
        break;
    }
    case CloseResult::Stale:
        desktopNotice(tr(L"Список окон изменился. Выберите окно ещё раз.",L"Window list changed. Select the window again."));
        break;
    case CloseResult::Denied:
        desktopNotice(tr(L"Windows запретила закрытие. Закройте окно в самом приложении.",
                         L"Windows denied the request. Close the window in the app."));
        break;
    default:
        desktopNotice(tr(L"Не удалось отправить запрос на закрытие.",L"Could not request window closure."));
    }
}

void dockCommand(const DockApp &app, DockVerb verb, size_t index = 0) {
    switch (verb) {
    case DockVerb::Open:
    case DockVerb::New:
        clickDockApp(app, verb == DockVerb::New);
        break;
    case DockVerb::Pin:
        addPin(app.path);
        settings(true);
        break;
    case DockVerb::Unpin: {
        auto it = std::find(p.pins.begin(), p.pins.end(), app.path);
        if (it == p.pins.end()) return;
        p.pins.erase(it);
        getPins();
        settings(true);
        break;
    }
    case DockVerb::Topmost: {
        if (index >= app.windows.size() || !app.windows[index].valid()) {
            desktopNotice(tr(L"Выберите окно ещё раз.",L"Select the window again."));
            return;
        }
        HWND target = app.windows[index].handle;
        bool pinned = (GetWindowLongPtrW(target,GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        if (!SetWindowPos(target,pinned ? HWND_NOTOPMOST : HWND_TOPMOST,0,0,0,0,
                          SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS))
            desktopNotice(tr(L"Не удалось изменить положение окна.",L"Could not change window order."));
        break;
    }
    case DockVerb::Select:
    case DockVerb::Close:
        if (index >= app.windows.size()) return;
        if (verb==DockVerb::Close) closeDockWindow(app.windows[index]);
        else if(app.windows[index].valid()) taskbar::activateWindow(app.windows[index]);
        break;
    }
}

// Use popup-local IDs, never offsets into a mutable global window list.
HMENU buildDockMenu(const vector<DockApp> &apps, bool overflow, vector<DockCommand> &commands) {
    HMENU root = CreatePopupMenu();
    if (!root) return nullptr;
    for (size_t i = 0; i < apps.size(); ++i) {
        const auto &a = apps[i];
        HMENU menu = root;
        if (overflow) {
            menu = CreatePopupMenu();
            if (!menu) continue;
            if (!AppendMenuW(root, MF_POPUP, UINT_PTR(menu), menuText(a.name).c_str())) {
                DestroyMenu(menu);
                continue;
            }
        }
        auto entry = [&](HMENU parent, DockVerb verb, const wstring &label, size_t window = 0,
                         UINT flags = 0) {
            commands.push_back({verb, i, window});
            AppendMenuW(parent, MF_STRING | flags, commands.size(), label.c_str());
        };
        if (overflow || a.windows.empty()) entry(menu, DockVerb::Open, tr(L"Открыть", L"Open"));
        if (a.windows.size() > 1) {
            for (size_t j = 0; j < a.windows.size(); ++j) {
                auto &w = a.windows[j];
                entry(menu, DockVerb::Select, menuText(w.title.empty() ? a.name : w.title), j,
                      w.handle == a.foreground ? MF_CHECKED : 0);
            }
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        entry(menu, DockVerb::New, tr(L"Новое окно", L"New window"), 0, a.path.empty() ? MF_GRAYED : 0);
        if (a.pin >= 0) entry(menu, DockVerb::Unpin, tr(L"Открепить из дока", L"Unpin from dock"));
        else entry(menu, DockVerb::Pin, tr(L"Закрепить в доке", L"Pin to dock"), 0,
                   a.path.empty() || p.pins.size() >= MAX_PINS ? MF_GRAYED : 0);
        if (!a.windows.empty()) {
            auto title = tr(L"Поверх остальных окон", L"Always on top");
            bool multi = a.windows.size() > 1;
            HMENU parent = multi ? CreatePopupMenu() : menu;
            if (multi && parent && !AppendMenuW(menu,MF_POPUP,UINT_PTR(parent),title)) {
                DestroyMenu(parent);
                parent = nullptr;
            }
            if (parent) for (size_t j=0; j<a.windows.size(); ++j) {
                const auto &w = a.windows[j];
                UINT flags = !w.valid() ? MF_GRAYED :
                    ((GetWindowLongPtrW(w.handle,GWL_EXSTYLE) & WS_EX_TOPMOST) ? MF_CHECKED : 0);
                entry(parent,DockVerb::Topmost,multi ? menuText(w.title.empty() ? a.name : w.title) : wstring(title),j,flags);
            }
        }
        if (a.windows.size() == 1) entry(menu, DockVerb::Close, tr(L"Закрыть окно", L"Close window"));
        if (a.windows.size() > 1) {
            HMENU list = CreatePopupMenu();
            if (!list) continue;
            if (!AppendMenuW(menu, MF_POPUP, UINT_PTR(list), tr(L"Закрыть окно", L"Close window"))) {
                DestroyMenu(list);
                continue;
            }
            for (size_t j = 0; j < a.windows.size(); ++j) {
                auto &label = a.windows[j].title;
                entry(list, DockVerb::Close, menuText(label.empty() ? a.name : label), j);
            }
        }
    }
    return root;
}
void dockMenuForApp(const DockApp &app) {
    vector<DockApp> apps{app};
    vector<DockCommand> commands;
    HMENU menu = buildDockMenu(apps, false, commands);
    if (!menu) return;
    POINT pt{};
    GetCursorPos(&pt);
    UINT cmd = 0;
    {
        ScopedModal modalScope(modal);
        SetForegroundWindow(mainWnd);
        cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainWnd, nullptr);
        DestroyMenu(menu);
        PostMessageW(mainWnd, WM_NULL, 0, 0);
    }
    if (cmd && cmd <= commands.size()) {
        auto &item = commands[cmd - 1];
        dockCommand(apps[item.app], item.verb, item.window);
    }
    if (dockUpdatePending) receiveDock();
}

void dockMenu(int id) {
    vector<DockApp> apps;
    if (id == A_OVERFLOW) apps = dockOverflow;
    else if (auto *a = dockApp(id)) apps.push_back(*a);
    if (apps.empty()) return;
    vector<DockCommand> commands;
    HMENU menu = buildDockMenu(apps, id == A_OVERFLOW, commands);
    if (!menu) return;
    POINT pt{};
    GetCursorPos(&pt);
    UINT cmd = 0;
    {
        ScopedModal modalScope(modal);
        SetForegroundWindow(mainWnd);
        cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainWnd, nullptr);
        DestroyMenu(menu);
        PostMessageW(mainWnd, WM_NULL, 0, 0);
    }
    if (cmd && cmd <= commands.size()) {
        auto &item = commands[cmd - 1];
        dockCommand(apps[item.app], item.verb, item.window);
    }
    if (dockUpdatePending) receiveDock();
}

#include "DesktopClick.hpp"
#include "DesktopMenu.hpp"

void trayMenu(int k, int id) {
    if (k == DOCK && id == A_OVERFLOW) useAction(A_OVERFLOW, DOCK);
    else if (k == DOCK && dockApp(id)) dockMenu(id);
    else desktopMenu::menu.show(k);
}

void track(HWND h) {
    TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
    TrackMouseEvent(&t);
}

bool dockShiftDown = false;
bool dockTracking = false;
int dockReorderSlot = -1;
bool dockReorderActive = false;
float dockReorderStartX = 0.f;

bool dockDragBounds(int fromSlot, int &minSlot, int &maxSlot, int &pinEndSlot) {
    auto &rail = motion.rail;
    minSlot = maxSlot = pinEndSlot = -1;
    if (fromSlot < 0 || fromSlot >= rail.count) return false;
    int act = rail.slots[fromSlot].action;
    bool isPin = (act >= A_PIN && act < A_PIN + int(pins.size()));
    bool isRun = (act >= A_RUN && act < A_RUN + int(openApps.size()));
    if (!isPin && !isRun) return false;

    int pinStart = -1, pinEnd = -1, runStart = -1, runEnd = -1;
    for (int i = 0; i < rail.count; ++i) {
        int a = rail.slots[i].action;
        if (a >= A_PIN && a < A_PIN + int(pins.size())) {
            if (pinStart < 0) pinStart = i;
            pinEnd = i;
        } else if (a >= A_RUN && a < A_RUN + int(openApps.size())) {
            if (runStart < 0) runStart = i;
            runEnd = i;
        }
    }
    pinEndSlot = pinEnd;
    if (isPin) {
        if (pinStart < 0 || pinEnd <= pinStart) return false;
        minSlot = pinStart;
        maxSlot = pinEnd;
        return true;
    }
    const DockApp *app = dockApp(act);
    bool canPin = app && !app->path.empty() && p.pins.size() < MAX_PINS && pinStart >= 0;
    minSlot = canPin ? pinStart : runStart;
    maxSlot = runEnd;
    return minSlot >= 0 && maxSlot > minSlot;
}

int findDockDropSlot(float railX, int minSlot, int maxSlot) {
    auto &rail = motion.rail;
    if (minSlot < 0 || maxSlot < minSlot || maxSlot >= rail.count) return -1;
    int best = minSlot;
    float bestDist = 1e9f;
    for (int i = minSlot; i <= maxSlot; ++i) {
        float dist = fabsf(railX - rail.slots[i].x);
        if (dist < bestDist) {
            bestDist = dist;
            best = i;
        }
    }
    return best;
}

bool commitDockAppReorder(int fromSlot, int toSlot, bool isPinAction) {
    auto &rail = motion.rail;
    if (fromSlot < 0 || toSlot < 0 || fromSlot >= rail.count || toSlot >= rail.count) return false;
    if (fromSlot == toSlot && !isPinAction) return false;
    int fromAct = rail.slots[fromSlot].action;
    int toAct = rail.slots[toSlot].action;
    bool fromPin = (fromAct >= A_PIN && fromAct < A_PIN + int(pins.size()));
    bool toPinSlot = (toAct >= A_PIN && toAct < A_PIN + int(pins.size()));
    bool fromRun = (fromAct >= A_RUN && fromAct < A_RUN + int(openApps.size()));
    bool toRunSlot = (toAct >= A_RUN && toAct < A_RUN + int(openApps.size()));

    if (fromPin && toPinSlot) {
        int fi = fromAct - A_PIN, ti = toAct - A_PIN;
        if (fi == ti) return false;
        wstring fromPath = pins[fi].path;
        wstring toPath = pins[ti].path;
        auto movedApp = std::move(pins[fi]);
        pins.erase(pins.begin() + fi);
        pins.insert(pins.begin() + ti, std::move(movedApp));
        for (int i = 0; i < int(pins.size()); ++i) pins[i].pin = i;

        auto itFrom = std::find(p.pins.begin(), p.pins.end(), fromPath);
        auto itTo = std::find(p.pins.begin(), p.pins.end(), toPath);
        if (itFrom != p.pins.end() && itTo != p.pins.end()) {
            size_t idxTo = size_t(itTo - p.pins.begin());
            wstring val = *itFrom;
            p.pins.erase(itFrom);
            p.pins.insert(p.pins.begin() + min(idxTo, p.pins.size()), std::move(val));
        } else if (fi < int(p.pins.size()) && ti < int(p.pins.size())) {
            wstring val = p.pins[fi];
            p.pins.erase(p.pins.begin() + fi);
            p.pins.insert(p.pins.begin() + ti, std::move(val));
        }
        layoutDock();
        getPins();
        settings(true);
        motion.dockNeedsPaint = true;
        if (IsWindowVisible(mainWnd) && page == 3) InvalidateRect(mainWnd, nullptr, FALSE);
        return true;
    }

    if (fromRun && (isPinAction || toPinSlot)) {
        int fi = fromAct - A_RUN;
        int ti = toPinSlot ? (toAct - A_PIN) : int(pins.size());
        if (fi < 0 || fi >= int(openApps.size()) || p.pins.size() >= MAX_PINS) return false;
        if (openApps[fi].path.empty()) return false;
        wstring pinPath = openApps[fi].path;
        if (std::any_of(p.pins.begin(), p.pins.end(),
                        [&](const wstring &v) { return !_wcsicmp(v.c_str(), pinPath.c_str()); }))
            return false;

        size_t pIdx = p.pins.size();
        if (ti >= 0 && ti < int(pins.size())) {
            auto itTo = std::find(p.pins.begin(), p.pins.end(), pins[ti].path);
            pIdx = (itTo != p.pins.end()) ? size_t(itTo - p.pins.begin()) : min(size_t(ti), p.pins.size());
        }
        p.pins.insert(p.pins.begin() + pIdx, pinPath);

        DockApp moving = std::move(openApps[fi]);
        openApps.erase(openApps.begin() + fi);
        openAppOrder.erase(std::remove(openAppOrder.begin(), openAppOrder.end(), moving.key), openAppOrder.end());
        ti = clamp(ti, 0, int(pins.size()));
        pins.insert(pins.begin() + ti, std::move(moving));
        for (int i = 0; i < int(pins.size()); ++i) pins[i].pin = i;

        layoutDock();
        getPins();
        settings(true);
        motion.dockNeedsPaint = true;
        if (IsWindowVisible(mainWnd) && page == 3) InvalidateRect(mainWnd, nullptr, FALSE);
        return true;
    }

    if (fromRun && toRunSlot) {
        wstring fromKey = rail.slots[fromSlot].key;
        wstring toKey = rail.slots[toSlot].key;
        if (fromKey == toKey) return false;
        vector<wstring> order;
        for (int i = 0; i < rail.count; ++i) {
            int a = rail.slots[i].action;
            if (a >= A_RUN && a < A_RUN + int(openApps.size())) order.push_back(rail.slots[i].key);
        }
        for (const auto &k : openAppOrder)
            if (std::find(order.begin(), order.end(), k) == order.end() &&
                std::any_of(openApps.begin(), openApps.end(), [&](const DockApp &a) { return a.key == k; }))
                order.push_back(k);
        for (const auto &a : openApps)
            if (std::find(order.begin(), order.end(), a.key) == order.end()) order.push_back(a.key);
        auto itFrom = std::find(order.begin(), order.end(), fromKey);
        auto itTo = std::find(order.begin(), order.end(), toKey);
        if (itFrom == order.end() || itTo == order.end() || itFrom == itTo) return false;
        size_t idxTo = size_t(itTo - order.begin());
        wstring val = *itFrom;
        order.erase(itFrom);
        order.insert(order.begin() + min(idxTo, order.size()), std::move(val));
        openAppOrder = std::move(order);
        layoutDock();
        motion.dockNeedsPaint = true;
        return true;
    }

    return false;
}

LRESULT CALLBACK tileProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
    auto *tile = (Tile *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!tile) return DefWindowProcW(h, m, wp, lp);
    Tile &t = *tile;
    int k = t.kind;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (k >= WALL) {
        if (m == WM_NCHITTEST) return HTTRANSPARENT;
        return DefWindowProcW(h, m, wp, lp);
    }
    float x = GET_X_LPARAM(lp) / t.z, y = GET_Y_LPARAM(lp) / t.z;
    auto &b = t.b;
    auto trackControl = [](int id) { return id == A_SEEK || id == A_LIKE || id >= A_MARK; };
    switch (m) {
    case WM_SETCURSOR:
        if (k == DOCK)
            SetCursor((motion.dockReordering || b.hot >= 0) ? curHand : curArrow);
        else if (k == ISLAND)
            SetCursor(b.hot == -1 ? curSizeWE : curHand);
        else
            SetCursor(b.hot == -1 ? curSizeAll : curHand);
        return TRUE;
    case WM_MOUSEMOVE: {
        if (dragging == h) {
            if (k == DOCK) {
                if (dockReorderSlot >= 0 && dockReorderSlot < motion.rail.count) {
                    float railX = x - dockWidth() * .5f;
                    if (!dockReorderActive && fabsf(x - dockReorderStartX) > 4.5f) {
                        int minSl = -1, maxSl = -1, pinEndSl = -1;
                        if (dockDragBounds(dockReorderSlot, minSl, maxSl, pinEndSl)) {
                            dockReorderActive = true;
                            moved = true;
                            motion.beginDockReorder(dockReorderSlot, minSl, maxSl, railX,
                                                    dockLabel(motion.rail.slots[dockReorderSlot].action));
                        }
                    }
                    if (dockReorderActive) {
                        int dropSlot = findDockDropSlot(railX, motion.dockDragMinSlot, motion.dockDragMaxSlot);
                        if (dropSlot >= 0) {
                            int fromAct = motion.rail.slots[motion.dockDragFromSlot].action;
                            bool fromIsRun = (fromAct >= A_RUN && fromAct < A_RUN + int(openApps.size()));
                            int dMin = -1, dMax = -1, pinEndSl = -1;
                            dockDragBounds(motion.dockDragFromSlot, dMin, dMax, pinEndSl);
                            bool isPinAction = fromIsRun && pinEndSl >= 0 && dropSlot <= pinEndSl;
                            wstring baseLbl = dockLabel(fromAct);
                            wstring tip = isPinAction ? (tr(L"Закрепить · ", L"Pin · ") + baseLbl) : baseLbl;
                            motion.updateDockReorder(railX, dropSlot, isPinAction, tip);
                        }
                        setTimerRate(16);
                    }
                }
                return 0;
            }
            if (trackControl(b.down) && b.pressedTrack != trackGeneration) return 0;
            if (sliderId(b.down)) {
                adjust(b, b.down, x, false);
                repaint(k);
                return 0;
            }
            POINT q;
            GetCursorPos(&q);
            int dx = q.x - origin.x, dy = q.y - origin.y;
            if (moved || abs(dx) + abs(dy) > 5) {
                moved = true;
                int l = area.left, r = area.right, u = area.top, d = area.bottom;
                bool snap=k<COUNT && p.magnet && !(GetKeyState(VK_MENU)&0x8000);
                t.x=clamp(int(orig.x)+dx,l,max(l,r-t.w));
                t.y=k==ISLAND?islandY(u):clamp(int(orig.y)+dy,u,max(u,d-t.h));
                if(snap) widgetGrid::apply(t);
                POINT pos{t.x, t.y};
                if (HWND parent = GetParent(h)) ScreenToClient(parent, &pos);
                SetWindowPos(h, nullptr, pos.x, pos.y, 0, 0,
                             SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
            }
            return 0;
        }
        if (k != DOCK || !dockTracking) {
            track(h);
            if (k == DOCK) dockTracking = true;
        }
        if (k == ISLAND && !entered) entered = now();
        int hit = b.detect(x, y);
        if (k == DOCK) {
            // WM_MOUSEMOVE only updates input. tick() owns Dock painting.
            b.hot = hit;
            updateDockPointer(x, hit, true);
            setTimerRate(16);
            return 0;
        }
        if (b.hot != hit) {
            b.hot = hit;
            repaint(k);
            setTimerRate(16);
        }
        if (k == ISLAND) setTimerRate(16);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (k == ISLAND) entered = 0;
        b.hot = -1;
        b.mx = -1000;
        if (k == DOCK) {
            dockTracking = false;
            updateDockPointer(-1000.f, -1, false);
            setTimerRate(16);
            return 0;
        }
        if (!dragging && t.visible) {
            repaint(k);
            setTimerRate(16);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (modal) return 0;
        bool shift = (wp & MK_SHIFT) || (GetKeyState(VK_SHIFT) & 0x8000);
        dockShiftDown = k == DOCK && shift;
        b.down = shift && k != DOCK ? -1 : b.detect(x, y);
        if (k == DOCK) {
            winPeek.hide();
            dockReorderSlot = -1;
            dockReorderActive = false;
            if (b.down < 0) {
                trayDownWasOpen = false;
                overflowDownWasOpen = false;
                if (dockOverflowMenu.visible) dockOverflowMenu.hide();
                return 0;
            }
            if (b.down == A_SYSTRAY || b.down == A_SYSTRAY_BAR) {
                overflowDownWasOpen = false;
                if (dockOverflowMenu.visible) dockOverflowMenu.hide();
                Ticks tNow = now();
                trayDownWasOpen = systray::flyout.visible || systray::engine.isOverflowOpen() ||
                                  (tNow < systray::engine.lastHideAt() + 350) ||
                                  (tNow < systray::flyout.lastHiddenAt + 350);
            } else if (b.down == A_OVERFLOW) {
                trayDownWasOpen = false;
                Ticks tNow = now();
                overflowDownWasOpen = dockOverflowMenu.visible || (tNow < dockOverflowMenu.lastHiddenAt + 350);
            } else {
                trayDownWasOpen = false;
                overflowDownWasOpen = false;
                if (dockOverflowMenu.visible) dockOverflowMenu.hide();
                if (!shift && dockApp(b.down)) {
                    int sl = motion.rail.index(b.down);
                    int minSl = -1, maxSl = -1, pinEndSl = -1;
                    if (sl >= 0 && dockDragBounds(sl, minSl, maxSl, pinEndSl)) {
                        dockReorderSlot = sl;
                        dockReorderStartX = x;
                    }
                }
            }
        }
        if (trackControl(b.down)) {
            if (b.mediaFrame != trackGeneration) {
                b.down = -1;
                return 0;
            }
            b.pressedTrack = b.mediaFrame;
        }
        dragging = h;
        moved = false;
        orig = {t.x, t.y};
        GetCursorPos(&origin);
        SetCapture(h);
        if (sliderId(b.down)) adjust(b, b.down, x, false);
        if (b.down >= 0) {
            if (k == DOCK) motion.dockNeedsPaint = true;
            else repaint(k);
            setTimerRate(16);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (dragging != h) return 0;
        int id = b.down;
        bool wasReorder = (k == DOCK && dockReorderActive);
        int fromSlot = motion.dockDragFromSlot;
        int toSlot = motion.dockDragToSlot;
        bool wasPinAction = motion.dockDragPinAction;
        wstring droppedKey = (wasReorder && fromSlot >= 0 && fromSlot < motion.rail.count)
                                 ? motion.rail.slots[fromSlot].key
                                 : wstring{};
        bool barModeNow = dockBarFill && !testing;
        float dropLiftT = max(0.25f, motion.dockDragLiftT);
        float dropFromX = motion.dockDragX;
        if (wasReorder && motion.dockDragMinSlot >= 0 && motion.dockDragMinSlot < motion.rail.count &&
            motion.dockDragMaxSlot >= motion.dockDragMinSlot && motion.dockDragMaxSlot < motion.rail.count) {
            dropFromX = clamp(dropFromX, motion.rail.slots[motion.dockDragMinSlot].x - 18.f,
                              motion.rail.slots[motion.dockDragMaxSlot].x + 18.f);
        }
        float dropFromLift = 18.f * dropLiftT;
        float dropFromScale = 1.f + 0.18f * dropLiftT;
        float dropFromTilt = motion.dockDragTilt;
        b.down = -1;
        dragging = nullptr;
        if (k == DOCK) {
            winPeek.hide();
            dockReorderSlot = -1;
            dockReorderActive = false;
        }
        ReleaseCapture();
        if (wasReorder) {
            moved = false;
            if (fromSlot >= 0 && toSlot >= 0 && (fromSlot != toSlot || wasPinAction))
                commitDockAppReorder(fromSlot, toSlot, wasPinAction);
            motion.endDockReorder();
            if (!droppedKey.empty())
                motion.startDockDropSettle(droppedKey, dropFromX, dropFromLift, dropFromScale, dropFromTilt);
            motion.dockNeedsPaint = true;
            setTimerRate(16);
            return 0;
        }
        if (moved) {
            remember(t);
            settings(true);
            return 0;
        }
        if (trackControl(id) && b.pressedTrack != trackGeneration) return 0;
        if (sliderId(id)) {
            adjust(b, id, x, true);
            repaint(k);
            setTimerRate(16);
            return 0;
        }
        if (id >= 0 && id == b.detect(x, y)) {
            if (k == DOCK && dockShiftDown && dockApp(id)) clickDockApp(*dockApp(id), true);
            else useAction(id, k);
        } else if (id >= 0) {
            if (k == DOCK) motion.dockNeedsPaint = true;
            else repaint(k);
            setTimerRate(16);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (dragging == h) {
            dragging = nullptr;
            b.down = -1;
            if (k == DOCK && (dockReorderActive || dockReorderSlot >= 0)) {
                dockReorderSlot = -1;
                dockReorderActive = false;
                motion.endDockReorder();
            }
        }
        return 0;
    case WM_MBUTTONUP:
        if (k == DOCK && !modal && !dragging) {
            int id=b.detect(x,y);
            if(id==A_MIXER)useAction(A_MUTE,DOCK);
            else if(auto *app=dockApp(id))clickDockApp(*app,true);
        }
        return 0;
    case WM_RBUTTONUP: {
        int hit = b.detect(x, y);
        if (k == DOCK) {
            winPeek.hide();
            if (hit != A_OVERFLOW && dockOverflowMenu.visible) dockOverflowMenu.hide();
        }
        if (k == DOCK && !modal && !dragging && hit == A_OVERFLOW) {
            Ticks tNow = now();
            if (dockOverflowMenu.visible || tNow < dockOverflowMenu.lastHiddenAt + 350)
                dockOverflowMenu.hide();
            else
                useAction(A_OVERFLOW, DOCK);
            return 0;
        }
        if (k == DOCK && !modal && !dragging && (hit == A_SYSTRAY || hit == A_SYSTRAY_BAR)) {
            if (!testing) {
                if (systray::flyout.visible) systray::flyout.hide();
                if (systray::engine.isOverflowOpen())
                    systray::engine.closeOverflow();
                else {
                    POINT anc = trayAnchorScreen(hit);
                    systray::engine.openOverflow(anc.x, anc.y);
                }
            }
            return 0;
        }
        if (!modal && !dragging && (k == ISLAND || k == MUSIC) && (hit == A_SEEK || hit >= A_MARK)) {
            if (b.mediaFrame != trackGeneration) return 0;
            if (music::toggleMark(song, hit >= A_MARK ? hit - A_MARK : -1)) setTimerRate(16);
        } else trayMenu(k, hit);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        bool altDown = ((GetKeyState(VK_MENU) | GetAsyncKeyState(VK_MENU)) & 0x8000) != 0;
        bool ctrlDown = ((GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0) ||
                        (((GetKeyState(VK_CONTROL) | GetAsyncKeyState(VK_CONTROL)) & 0x8000) != 0);
        handleTileWheel(k, delta, pt, altDown, ctrlDown);
        return 0;
    }
    case WM_KEYDOWN:
        if (k == NOTES && wp == VK_ESCAPE && notesAnim::expandedIdx >= 0) {
            notesAnim::close();
            repaint(NOTES);
            setTimerRate(16);
            return 0;
        }
        if (k == CALENDAR && wp == VK_ESCAPE && calAnim::activeDay > 0) {
            if (calAnim::expandedIdx >= 0) calAnim::closeNote();
            else calAnim::closeDay();
            repaint(CALENDAR);
            setTimerRate(16);
            return 0;
        }
        break;
    case WM_DROPFILES:
        drops((HDROP)wp, k);
        return 0;
    case WM_CLOSE:
        return 0;
    case WM_NCDESTROY:
        if (k == DOCK) {
            dockTracking = false;
            dockReorderSlot = -1;
            dockReorderActive = false;
            motion.endDockReorder();
        }
        if (t.handle == h) {
            t.handle = nullptr;
            t.visible = false;
        }
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

namespace wheelInput { static void publish(); }
void moveMain(bool center, const RECT *suggested=nullptr, UINT newDpi=0) {
    RECT rc{};
    if(suggested) rc=*suggested;
    else GetWindowRect(mainWnd,&rc);
    auto monitor=center?displays::active:displays::info(MonitorFromRect(&rc,MONITOR_DEFAULTTONEAREST));
    if(!monitor.h) monitor=displays::active;
    if(newDpi) monitor.scale=newDpi/96.f;
    uiScale=displays::studioScale(monitor);
    int w=int(roundf(DW*uiScale)),h=int(roundf(DH*uiScale));
    auto &work=monitor.work;
    LONG x=center?(work.left+work.right-w)/2:clamp(rc.left,work.left,max(work.left,work.right-w));
    LONG y=center?(work.top+work.bottom-h)/2:clamp(rc.top,work.top,max(work.top,work.bottom-h));
    SetWindowPos(mainWnd,nullptr,x,y,w,h,SWP_NOACTIVATE|SWP_NOZORDER);
}

LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
#ifdef TETO_DIAGNOSTIC
    if (m == diagnostics::probeMessage) {
        diagnostics::ack(wp);
        return 0;
    }
#endif
    static bool tracking = false;
    if (m==wmResolveScene) {
        if (!testing && !modal && p.resolveScene && !recovery::safe && IsWindowVisible(h)) {
            p.resolveScene=0;
            if (p.bg==3 && !p.custom.empty() &&
                confirm(tr(L"В прошлой версии у своих обоев и Machine Love был один номер. Вернуть свои обои?\n\n«Нет» оставит Machine Love.",
                           L"Your own wallpaper and Machine Love shared a slot in an earlier build. Restore your wallpaper?\n\nChoose No to keep Machine Love."))) {
                choice=CUSTOM_BG;
                wallLib::apply();
                motion.snapHero(choice);
                updateDesk(true);
                InvalidateRect(h,nullptr,FALSE);
            }
            settings(true);
        }
        return 0;
    }
    if (taskbarReady && m == taskbarReady) {
        if (musicEditor.onDesktop) cancelMusicEditor();
        if (dockOverflowMenu.visible) dockOverflowMenu.hide();
        restoreTaskbarWindows();
        dockBarFill = false;
        tray();
        systray::engine.requestScan();
        SetTimer(h, 2, 900, nullptr);
        return 0;
    }
    float x = GET_X_LPARAM(lp) / uiScale, y = GET_Y_LPARAM(lp) / uiScale;
    auto &b = studioButtons;
    if(!modal && m==WM_KEYDOWN && wp=='K' && (GetKeyState(VK_CONTROL)&0x8000)){
        if(!(lp&(1u<<30)))useAction(A_COMMANDS,STUDIO);
        return 0;
    }
    if(commands::visible && !modal && (m==WM_KEYDOWN || m==WM_CHAR || m==WM_MOUSEWHEEL)){
        if(m==WM_MOUSEWHEEL)commands::moveBy(GET_WHEEL_DELTA_WPARAM(wp)>0?-1:1);
        else if(m==WM_CHAR){
            if(wp>=32 && wp<0xffff && commands::query.size()<45){
                commands::query+=wchar_t(wp);commands::filter();
            }
        }else if(wp==VK_ESCAPE)useAction(commands::closeId,STUDIO);
        else if(wp==VK_BACK && !commands::query.empty()){
            commands::query.pop_back();commands::filter();
        }else if(wp==VK_DOWN || wp==VK_UP)commands::moveBy(wp==VK_DOWN?1:-1);
        else if(wp==VK_RETURN && !commands::items.empty() && !(lp&(1u<<30)))
            useAction(commands::first+commands::cursor-commands::startRow(),STUDIO);
        InvalidateRect(h,nullptr,FALSE);
        return 0;
    }
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if(wp==SIZE_MINIMIZED) releaseStudioSurfaces();
        else InvalidateRect(h,nullptr,FALSE);
        break;
    case WM_PAINT: {
        diagnostics::Scope trace(diagnostics::Phase::StudioPaint);
        PAINTSTRUCT ps;
        auto dc = BeginPaint(h, &ps);
        if (IsWindowVisible(h) && !IsIconic(h)) {
            RECT r{};
            GetClientRect(h, &r);
            mainBuf.reset(r.right, r.bottom);
            if (mainBuf.bitmap) {
                {
                    C c(mainBuf.bitmap.get(), uiScale, &b, ink, STUDIO);
                    studioDraw(c);
                }
                BitBlt(dc, 0, 0, r.right, r.bottom, mainBuf.dc, 0, 0, SRCCOPY);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ENTERSIZEMOVE:
    case WM_ENTERMENULOOP:
        nestedFrames.enter();
        return 0;
    case WM_EXITSIZEMOVE:
    case WM_EXITMENULOOP:
        nestedFrames.leave();
        return 0;
    case wmNestedFrame:
        if (!nestedFrames.depth || !frameClock.period) return 0;
        if (!frameClock.arm()) setTimerRate(16, false);
        wp = 1;
        [[fallthrough]];
    case WM_TIMER:
        if (wp == 1) {
            motion.step(load.cpu, load.mem, load.ours, load.priv, sound.level, now() < toastEnd, false,
                        song.playing && !paused); // Keep the globe's clock independent of wallpaper pause.
            tick();
            bool studioVis = IsWindowVisible(h) && !IsIconic(h);
            wheelInput::publish();
            if (studioVis && motion.hasStudioAnimation()) {
                InvalidateRect(h, nullptr, FALSE);
                setTimerRate(16);
            }
        } else if (wp == inputLayout::timer) {
            inputLayout::check();
        } else if (wp == 2) {
            KillTimer(h, 2);
            displays::stale=true;
            updateDesk(true);
            moveMain(false);
            InvalidateRect(h,nullptr,FALSE);
        } else if (wp == 4) {
            KillTimer(h, 4);
            if (!testing && p.updateCheck) updater::engine.checkAsync(false);
        }
        return 0;
    case WM_DPICHANGED:
        if (mainWnd && lp) moveMain(false, reinterpret_cast<const RECT *>(lp), LOWORD(wp));
        displays::stale = true;
        SetTimer(h, 2, 400, nullptr);
        return 0;
    case WM_DISPLAYCHANGE:
        if (musicEditor.onDesktop) cancelMusicEditor();
        desktopMenu::menu.hide();
        displays::stale=true;
        if(showWnd) finishShow();
        restoreTaskbarWindows();
        dockBarFill=false;
        if (systray::ctxMenu.visible) systray::ctxMenu.hide();
        if (systray::flyout.visible) systray::flyout.hide();
        if (winPeek.visible) winPeek.hide();
        if (dockOverflowMenu.visible) dockOverflowMenu.hide();
        if (mainWnd) SetTimer(mainWnd, 2, 400, nullptr);
        return 0;
    case WM_SETTINGCHANGE:
        if (mainWnd && wp == SPI_SETWORKAREA && now() > lastSelfWorkAreaAt + 1500)
            SetTimer(mainWnd, 2, 400, nullptr);
        break;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK) {
            if (musicEditor.onDesktop) cancelMusicEditor();
            desktopMenu::menu.hide();
            if (dockOverflowMenu.visible) dockOverflowMenu.hide();
            locked = true;
            if (p.focusAutoPause && focusEnd) {
                remaining = focusLeft();
                focusEnd = 0;
                focusAutoPaused = true;
            }
            if (showWnd) finishShow();
        }
        if (wp == WTS_SESSION_UNLOCK) {
            locked = false;
            if (compositor.isDeviceLost()) dcompNeedsRebuild = true;
            nextCheck = 0;
            if (focusAutoPaused) {
                if (p.osd) island2::state.showFocus(tr(L"Фокус на паузе", L"Focus paused"));
                if (isEnabled(FOCUS)) repaint(FOCUS);
                if (isEnabled(ISLAND)) repaint(ISLAND);
            }
        }
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND && p.focusAutoPause && focusEnd) {
            remaining = focusLeft();
            focusEnd = 0;
            focusAutoPaused = true;
        } else if ((wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) && focusAutoPaused) {
            if (p.osd) island2::state.showFocus(tr(L"Фокус на паузе", L"Focus paused"));
        }
        return TRUE;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            if (page == 4 && musicEditor.open && (musicEditor.mockupDragging || b.hot == A_MUSIC_MOCKUP) &&
                !musicEditor.draft.isFullSize()) {
                SetCursor(curSizeAll);
                return TRUE;
            }
            SetCursor(b.hot >= 0 ? curHand : curArrow);
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        // Arm leave tracking once per entry, independent of the mouse polling rate.
        if (!tracking) {
            TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};
            tracking = TrackMouseEvent(&t) != FALSE;
        }
        if (musicEditor.open && musicEditor.mockupDragging) {
            const auto &mr = musicEditor.lastMockupRect;
            if (mr.w >= 1.f && mr.h >= 1.f && !musicEditor.draft.isFullSize()) {
                musicLayout::posFromTopLeft(mr.x, mr.y, mr.w, mr.h,
                                            x - musicEditor.dragGrabDx, y - musicEditor.dragGrabDy,
                                            musicEditor.draft.sizePct, musicEditor.draft.posX, musicEditor.draft.posY);
                if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
                InvalidateRect(h, nullptr, FALSE);
                setTimerRate(16);
            }
            return 0;
        }
        int old = b.hot;
        b.hot = b.detect(x, y);
        if (b.down >= 0 && sliderId(b.down)) adjust(b, b.down, x, false);
        if (old != b.hot || sliderId(b.down)) {
            InvalidateRect(h, nullptr, FALSE);
            setTimerRate(16);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        tracking = false;
        b.hot = -1;
        InvalidateRect(h, nullptr, FALSE);
        setTimerRate(16);
        return 0;
    case WM_LBUTTONDOWN: {
        int hit = b.detect(x, y);
        if (hit < 0 && (y <= TOP_H || x < SB_W)) {
            POINT origin{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(h, &origin);
            SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(origin.x, origin.y));
            return 0;
        }
        if (hit == A_MUSIC_MOCKUP && page == 4 && musicEditor.open) {
            if (musicEditor.draft.isFullSize()) {
                notify(tr(L"Уменьши размер, чтобы переместить", L"Reduce size to move"), 2200);
                return 0;
            }
            const auto &mr = musicEditor.lastMockupRect;
            auto sr = musicLayout::computeRect(mr.x, mr.y, mr.w, mr.h, musicEditor.draft);
            bool insideScene = (x >= sr.x && x <= sr.x + sr.w && y >= sr.y && y <= sr.y + sr.h);
            if (insideScene) {
                musicEditor.dragGrabDx = x - sr.x;
                musicEditor.dragGrabDy = y - sr.y;
            } else {
                musicEditor.dragGrabDx = sr.w * 0.5f;
                musicEditor.dragGrabDy = sr.h * 0.5f;
                musicLayout::posFromTopLeft(mr.x, mr.y, mr.w, mr.h,
                                            x - musicEditor.dragGrabDx, y - musicEditor.dragGrabDy,
                                            musicEditor.draft.sizePct, musicEditor.draft.posX, musicEditor.draft.posY);
                if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
            }
            musicEditor.mockupDragging = true;
            b.down = hit;
            SetCapture(h);
            InvalidateRect(h, nullptr, FALSE);
            setTimerRate(16);
            return 0;
        }
        b.down = hit;
        if (hit == A_LIKE || hit == A_SEEK) b.pressedTrack = b.mediaFrame;
        if (hit >= 0) {
            SetCapture(h);
            InvalidateRect(h, nullptr, FALSE);
            setTimerRate(16);
        }
        if (sliderId(hit)) adjust(b, hit, x, false);
        return 0;
    }
    case WM_LBUTTONUP: {
        int id = b.down;
        b.down = -1;
        bool wasMockupDrag = musicEditor.mockupDragging;
        musicEditor.mockupDragging = false;
        if (GetCapture() == h) ReleaseCapture();
        if (wasMockupDrag) {
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if ((id == A_LIKE || id == A_SEEK) && b.pressedTrack != trackGeneration) return 0;
        if (sliderId(id)) {
            adjust(b, id, x, true);
            InvalidateRect(h, nullptr, FALSE);
            setTimerRate(16);
        } else if (id >= 0 && id == b.detect(x, y))
            useAction(id, STUDIO);
        else if (id >= A_UNPIN && id < A_UNPIN + int(p.pins.size())) {
            int target = b.detect(x, y) - A_UNPIN;
            if (target >= 0 && target < int(p.pins.size())) {
                auto path = p.pins[id - A_UNPIN];
                p.pins.erase(p.pins.begin() + id - A_UNPIN);
                p.pins.insert(p.pins.begin() + target, path);
                getPins();
                settings(true);
                updateDesk();
                InvalidateRect(h, nullptr, FALSE);
                setTimerRate(16);
            }
        } else if (id >= 0) {
            InvalidateRect(h, nullptr, FALSE);
            setTimerRate(16);
        }
        return 0;
    }
    case WM_CANCELMODE:
        if (GetCapture() == h) ReleaseCapture();
        [[fallthrough]];
    case WM_CAPTURECHANGED:
        b.down = -1;
        musicEditor.mockupDragging = false;
        return 0;
    case WM_DROPFILES:
        drops((HDROP)wp, STUDIO);
        return 0;
    case WM_CLOSE:
        hideStudio();
        return 0;
    case WM_MOUSEWHEEL:
        if(!modal && page==1 && wallLib::visible) {
            POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            ScreenToClient(h,&pt);
            if(pt.x>=CX*uiScale && pt.y>=350*uiScale)
                useAction(GET_WHEEL_DELTA_WPARAM(wp)>0?A_LIBRARY_BACK:A_LIBRARY_NEXT,STUDIO);
        }
        return 0;
    case WM_KEYDOWN:
        if (page == 4 && musicEditor.open) {
            if (wp == VK_ESCAPE) {
                cancelMusicEditor();
                return 0;
            }
            if (wp == VK_RETURN && !(lp & (1u << 30))) {
                commitMusicEditor();
                return 0;
            }
            int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 500 : 100;
            if (wp == VK_LEFT) { nudgeMusicDraft(-step, 0); return 0; }
            if (wp == VK_RIGHT) { nudgeMusicDraft(step, 0); return 0; }
            if (wp == VK_UP) { nudgeMusicDraft(0, -step); return 0; }
            if (wp == VK_DOWN) { nudgeMusicDraft(0, step); return 0; }
            if (wp == VK_SPACE) { useAction(A_PAUSE, STUDIO); return 0; }
            return 0;
        }
        if (page==1 && wallLib::visible && (wp==VK_PRIOR || wp==VK_NEXT || wp==VK_ESCAPE))
            useAction(wp==VK_ESCAPE?A_LIBRARY:wp==VK_NEXT?A_LIBRARY_NEXT:A_LIBRARY_BACK,STUDIO);
        else if (wp == VK_ESCAPE)
            hideStudio();
        else if (wp == VK_F11)
            beginShow(1, page != 4);
        else if ((page == 0 || page == 1 || page == 4) && (wp == VK_RIGHT || wp == VK_LEFT))
            useAction(page == 4 ? (wp == VK_RIGHT ? A_VISNEXT : A_VISPREV)
                                : (wp == VK_RIGHT ? A_STEP : A_STEP_BACK),
                      STUDIO);
        else if (wp == VK_SPACE)
            useAction(A_PAUSE, STUDIO);
        else if (wp >= '1' && wp <= '7')
            showStudio(int(wp - '1'));
        return 0;
    case WM_HOTKEY:
        if (!modal) {
            if (wp == 1) showStudio();
            else if (wp == 3) useAction(A_ZEN, STUDIO);
        }
        return 0;
    case wmOpen:
        if(!modal && wp==1 && !recovery::safe)useAction(A_SAFE,STUDIO);
        if (!modal) showStudio();
        return 0;
    case wmTray:
        if (!modal) {
            if (lp == WM_LBUTTONUP)
                showStudio();
            else if (lp == WM_RBUTTONUP)
                trayMenu(-1);
        }
        return 0;
    case wmDockReady:
        if (lastPanelForeground != GetForegroundWindow() || game || deskCovered || dockOverlapped || shellYield) {
            nextCheck = 0;
            setTimerRate(16);
        }
        dockUpdatePending = true;
        receiveDock();
        return 0;
    case wmDockVolume: {
        wstring key;
        int level = 0;
        if (taskbar::tracker.takeVolume(key, level)) {
            motion.showVolume(key, level);
            setTimerRate(16);
        }
        return 0;
    }
    case deskClick::message: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (!closing && !modal && !dragging && !showWnd && !game && !locked &&
            !recovery::safe && !p.wpePass && deskOn() && defView && defView==reinterpret_cast<HWND>(wp)) {
            auto ids=deskClick::current();
            if (ids.matches(WindowFromPoint(pt),deskClick::listOf(defView)))
                desktopMenu::menu.show(WALL,&pt);
        }
        return 0;
    }
    case wmHookWheel: {
        WORD flags = LOWORD(wp);
        short wheel = short(HIWORD(wp));
        int k = int(flags & 0xFF);
        bool altDown = (flags & 0x0100) != 0;
        bool ctrlDown = (flags & 0x0200) != 0;
        if ((k == DOCK || k == BARR) && wheel && !closing && !modal && !dragging && !showWnd && !game && !locked)
            handleTileWheel(k, wheel, POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, altDown, ctrlDown);
        return 0;
    }
    case systray::wmTrayCloseResult:
        if(!testing) {
            systray::engine.requestScan();
            taskbar::tracker.afterClose();
            if(!wp) desktopNotice(tr(L"Приложение не удалось закрыть. Выберите «Выход» в его меню.",
                                      L"Could not close the app. Choose Exit in its own menu."));
        }
        return 0;
    case wmDockError:
        notify(wp ? tr(L"Не удалось сохранить настройки", L"Could not save settings") : tr(L"Не удалось открыть приложение", L"Could not open application"));
        return 0;
    case wmMusicStore:
        music::completions.drain();
        motion.musicDirty = true;
        setTimerRate(16);
        if (page == 4 && IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
        return 0;
    case wmMedia:
        if (wp) {
            if (IsWindowVisible(mainWnd)) notify(tr(L"Плеер не поддерживает эту команду", L"This player does not support this action"));
        } else {
            receiveMedia((Playing *)lp);
            lyrics::engine.requestTrack(song);
            if (page == 4 && IsWindowVisible(mainWnd)) InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case wmLyrics:
        if (tiles[ISLAND].visible) repaint(ISLAND);
        setTimerRate(16);
        return 0;
    case wmSysTray:
        if (wp == 2) {
            systray::receiveSnapshot();
            if (!testing) systray::flyout.show(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        } else if (wp == 3) {
            systray::receiveSnapshot();
            if (systray::flyout.visible) {
                systray::flyout.paint();
            }
        }
        motion.dockNeedsPaint = true;
        setTimerRate(16);
        return 0;
    case wmVideoReady:
        // A conversion may finish after the user has selected another scene.
        if (videoBridge.onVideoReady) videoBridge.onVideoReady(wp, lp);
        InvalidateRect(mainWnd, nullptr, FALSE);
        setTimerRate(16);
        return 0;
    case WM_CLIPBOARDUPDATE:
        if (!testing && !modal && !locked && island2::state.onClipboardUpdate(!game && !showWnd)) {
            if (tiles[ISLAND].visible) repaint(ISLAND);
            setTimerRate(16);
        }
        return 0;
    case wmWeather: {
        auto w = unique_ptr<Weather>((Weather *)lp);
        fetching = false;
        if (w && w->city == p.city) {
            weather = *w;
            weatherDue = now() + (w->code < 0 ? 300000 : 1800000);
            if (isEnabled(WEATHER)) repaint(WEATHER);
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    }
    case wmLock:
        if (wp)
            notify(tr(L"Фон экрана блокировки обновлён", L"Lock screen updated"));
        else {
            notify(tr(L"Windows отклонила смену фона — выберите картинку вручную", L"Windows rejected the change. Choose an image manually."), 7000);
            run(L"ms-settings:lockscreen");
            run(folder);
        }
        return 0;
    case wmUpdate:
        updater::engine.onMessage(wp, lp);
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (!wp) return 0;
        [[fallthrough]];
    case WM_APP + 88:
        closing = true;
        PostQuitMessage(0);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CALLBACK trayFlyoutProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto &f = systray::flyout;
    float x = GET_X_LPARAM(lp) / max(0.25f, f.z);
    float y = GET_Y_LPARAM(lp) / max(0.25f, f.z);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wp == 1) f.paint();
        return 0;
    case WM_SETCURSOR:
        SetCursor(f.btns.hot >= 0 ? curHand : curArrow);
        return TRUE;
    case WM_MOUSEMOVE: {
        track(h);
        if (systray::ctxMenu.visible) return 0;
        int hit = f.btns.detect(x, y);
        if (hit != f.btns.hot) {
            f.btns.hot = hit;
            f.paint();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (systray::ctxMenu.visible) return 0;
        if (f.btns.hot != -1) {
            f.btns.hot = -1;
            f.paint();
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (systray::ctxMenu.visible) systray::ctxMenu.hide();
        f.btns.down = f.btns.detect(x, y);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int id = f.btns.down;
        f.btns.down = -1;
        ReleaseCapture();
        if (id >= 0 && id == f.btns.detect(x, y)) {
            if (id == A_TRAY_NATIVE || id == A_TRAY_SETTINGS) {
                systray::ctxMenu.hide();
                useAction(id, DOCK);
            } else if (id >= A_TRAY_ITEM && id < A_TRAY_ITEM + int(systray::items.size())) {
                auto chosen = systray::items[id - A_TRAY_ITEM];
                systray::hideAll();
                if (!testing) systray::engine.invokeItem(chosen, f.anchorX, f.anchorTopY);
            }
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        f.btns.down = -1;
        return 0;
    case WM_RBUTTONUP: {
        int hit = f.btns.detect(x, y);
        if (hit >= A_TRAY_ITEM && hit < A_TRAY_ITEM + int(systray::items.size())) {
            auto chosen = systray::items[hit - A_TRAY_ITEM];
            POINT pt{};
            GetCursorPos(&pt);
            if (!testing) systray::ctxMenu.show(chosen, pt.x, pt.y, f.anchorX, f.anchorTopY);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) systray::hideAll();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && HWND(lp) != systray::ctxMenu.hwnd &&
            !systray::ctxMenu.visible)
            f.hide();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CALLBACK trayCtxProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto &cm = systray::ctxMenu;
    float x = GET_X_LPARAM(lp) / max(0.25f, cm.z);
    float y = GET_Y_LPARAM(lp) / max(0.25f, cm.z);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wp == 1) cm.paint();
        return 0;
    case WM_SETCURSOR:
        SetCursor(cm.btns.hot >= 0 ? curHand : curArrow);
        return TRUE;
    case WM_MOUSEMOVE: {
        track(h);
        int hit = cm.btns.detect(x, y);
        if (hit != cm.btns.hot) {
            cm.btns.hot = hit;
            cm.paint();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (cm.btns.hot != -1) {
            cm.btns.hot = -1;
            cm.paint();
        }
        return 0;
    case WM_LBUTTONDOWN:
        cm.btns.down = cm.btns.detect(x, y);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int id = cm.btns.down;
        cm.btns.down = -1;
        ReleaseCapture();
        if (id >= 0 && id == cm.btns.detect(x, y)) {
            auto chosen = cm.item;
            int fAx = cm.flyoutAnchorX, fAy = cm.flyoutAnchorY;
            bool isTeto = cm.isTeto;
            systray::hideAll();
            switch (id) {
            case A_TRAY_CTX_OPEN:
                if (isTeto) showStudio();
                else if (!testing) systray::engine.invokeItem(chosen, fAx, fAy);
                break;
            case A_TRAY_CTX_NATIVE:
                if (!testing) systray::engine.rightClickItem(chosen, fAx, fAy);
                break;
            case A_TRAY_CTX_CLOSE:
                if (isTeto) useAction(A_EXIT, DOCK);
                else if (!testing) systray::closeTrayAppAsync(chosen, false);
                break;
            case A_TRAY_CTX_KILL:
                if (!isTeto && !testing && !chosen.exePath.empty() &&
                    confirm(chosen.name+tr(L"\nЗавершить все процессы этого приложения? Несохранённые данные будут потеряны.",
                                           L"\nEnd all processes of this app? Unsaved changes will be lost.")))
                    systray::closeTrayAppAsync(chosen, true);
                break;
            case A_TRAY_CTX_TETO_PAUSE:
                useAction(A_PAUSE, DOCK);
                break;
            case A_TRAY_CTX_TETO_ZEN:
                useAction(A_ZEN, DOCK);
                break;
            case A_TRAY_CTX_TETO_EXIT:
                useAction(A_EXIT, DOCK);
                break;
            }
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        cm.btns.down = -1;
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            cm.hide();
            if (systray::flyout.visible && systray::flyout.hwnd) SetForegroundWindow(systray::flyout.hwnd);
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {
            cm.hide();
            if (HWND(lp) != systray::flyout.hwnd) systray::flyout.hide();
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CALLBACK winPeekProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto &pk = winPeek;
    float x = GET_X_LPARAM(lp) / max(0.25f, pk.z);
    float y = GET_Y_LPARAM(lp) / max(0.25f, pk.z);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_TIMER:
        if (wp == 1) pk.paint();
        return 0;
    case WM_SETCURSOR:
        SetCursor(pk.btns.hot >= 0 ? curHand : curArrow);
        return TRUE;
    case WM_MOUSEMOVE: {
        track(h);
        int hit = pk.btns.detect(x, y);
        if (hit != pk.btns.hot) {
            pk.btns.hot = hit;
            pk.paint();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (pk.btns.hot != -1) {
            pk.btns.hot = -1;
            pk.paint();
        }
        return 0;
    case WM_LBUTTONDOWN:
        pk.btns.down = pk.btns.detect(x, y);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int id = pk.btns.down;
        pk.btns.down = -1;
        ReleaseCapture();
        if (id >= 0 && id == pk.btns.detect(x, y)) {
            if (id == A_PEEK_NEW) {
                auto appCopy = pk.app;
                pk.hide();
                clickDockApp(appCopy, true);
            } else if (id == A_PEEK_PIN) {
                auto appCopy = pk.app;
                if (appCopy.pin < 0 && p.pins.size() >= MAX_PINS) {
                    notify(tr(L"В доке уже 12 ярлыков", L"The dock already has 12 shortcuts"));
                    return 0;
                }
                dockCommand(appCopy, appCopy.pin >= 0 ? DockVerb::Unpin : DockVerb::Pin);
                pk.app.pin = appCopy.pin >= 0 ? -1 : 0;
                pk.paint();
            } else if (id >= A_PEEK_WIN && id < A_PEEK_WIN + min(WinPeekMetrics::MAX_ROWS,int(pk.app.windows.size()))) {
                auto win = pk.app.windows[id - A_PEEK_WIN];
                pk.hide();
                if (win.valid()) taskbar::activateWindow(win);
            } else if (id >= A_PEEK_CLOSE && id < A_PEEK_CLOSE + min(WinPeekMetrics::MAX_ROWS,int(pk.app.windows.size()))) {
                closeDockWindow(pk.app.windows[id-A_PEEK_CLOSE]);
            }
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        pk.btns.down = -1;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CALLBACK dockOverflowProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto &ov = dockOverflowMenu;
    float x = GET_X_LPARAM(lp) / max(0.25f, ov.z);
    float y = GET_Y_LPARAM(lp) / max(0.25f, ov.z);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wp == 1) ov.paint();
        return 0;
    case WM_SETCURSOR:
        SetCursor(ov.btns.hot >= 0 ? curHand : curArrow);
        return TRUE;
    case WM_MOUSEMOVE: {
        track(h);
        int hit = ov.btns.detect(x, y);
        if (hit != ov.btns.hot) {
            ov.btns.hot = hit;
            ov.paint();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (ov.btns.hot != -1) {
            ov.btns.hot = -1;
            ov.paint();
        }
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (delta && ov.btns.down < 0) {
            ov.scrollBy(delta > 0 ? -1 : 1);
            POINT cur{};
            if (GetCursorPos(&cur) && ScreenToClient(h, &cur)) {
                int hit = ov.btns.detect(cur.x / max(0.25f, ov.z), cur.y / max(0.25f, ov.z));
                if (hit != ov.btns.hot) {
                    ov.btns.hot = hit;
                    ov.paint();
                }
            }
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        ov.btns.down = ov.btns.detect(x, y);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int id = ov.btns.down;
        ov.btns.down = -1;
        if (GetCapture() == h) ReleaseCapture();
        if (id >= 0 && id == ov.btns.detect(x, y)) {
            if (id >= A_OV_APP && id < A_OV_APP + DockOverflowMetrics::MAX_VISIBLE) {
                int idx = ov.scroll + (id - A_OV_APP);
                if (idx >= 0 && idx < int(ov.items.size())) {
                    auto chosen = ov.items[idx];
                    ov.hide();
                    clickDockApp(chosen, false);
                }
            } else if (id >= A_OV_CLOSE && id < A_OV_CLOSE + DockOverflowMetrics::MAX_VISIBLE) {
                int idx = ov.scroll + (id - A_OV_CLOSE);
                if (idx >= 0 && idx < int(ov.items.size()) && !ov.items[idx].windows.empty()) {
                    closeDockWindow(ov.items[idx].windows[0]);
                }
            }
        }
        return 0;
    }
    case WM_MBUTTONUP: {
        int hit = ov.btns.detect(x, y);
        int row = (hit >= A_OV_APP && hit < A_OV_APP + DockOverflowMetrics::MAX_VISIBLE)
                      ? (hit - A_OV_APP)
                      : (hit >= A_OV_CLOSE && hit < A_OV_CLOSE + DockOverflowMetrics::MAX_VISIBLE)
                            ? (hit - A_OV_CLOSE)
                            : -1;
        if (row >= 0) {
            int idx = ov.scroll + row;
            if (idx >= 0 && idx < int(ov.items.size())) {
                auto chosen = ov.items[idx];
                ov.hide();
                clickDockApp(chosen, true);
            }
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        int hit = ov.btns.detect(x, y);
        int row = (hit >= A_OV_APP && hit < A_OV_APP + DockOverflowMetrics::MAX_VISIBLE)
                      ? (hit - A_OV_APP)
                      : (hit >= A_OV_CLOSE && hit < A_OV_CLOSE + DockOverflowMetrics::MAX_VISIBLE)
                            ? (hit - A_OV_CLOSE)
                            : -1;
        if (row >= 0) {
            int idx = ov.scroll + row;
            if (idx >= 0 && idx < int(ov.items.size())) {
                auto chosen = ov.items[idx];
                ov.hide();
                dockMenuForApp(chosen);
            }
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        ov.btns.down = -1;
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) ov.hide();
        return 0;
    case WM_CANCELMODE:
        ov.hide();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) ov.hide();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CALLBACK cornerProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        SetCursor(curHand);
        return TRUE;
    case WM_MOUSEMOVE:
        if (!deskCorner.hovered) {
            track(h);
            deskCorner.hovered = true;
            deskCorner.paint();
        }
        return 0;
    case WM_MOUSELEAVE:
        deskCorner.hovered = false;
        deskCorner.paint();
        return 0;
    case WM_LBUTTONUP:
        if (!modal) useAction(A_SHOW_DESKTOP, DOCK);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CALLBACK updatePopupProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto &up = updater::engine;
    float x = GET_X_LPARAM(lp) / max(0.25f, up.z);
    float y = GET_Y_LPARAM(lp) / max(0.25f, up.z);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        SetCursor(up.btns.hot >= 0 ? curHand : curArrow);
        return TRUE;
    case WM_MOUSEMOVE: {
        track(h);
        int hit = up.btns.detect(x, y);
        if (hit != up.btns.hot) {
            up.btns.hot = hit;
            up.paint();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (up.btns.hot != -1) {
            up.btns.hot = -1;
            up.paint();
        }
        return 0;
    case WM_LBUTTONDOWN:
        up.btns.down = up.btns.detect(x, y);
        SetCapture(h);
        up.paint();
        return 0;
    case WM_LBUTTONUP: {
        int id = up.btns.down;
        up.btns.down = -1;
        ReleaseCapture();
        if (id >= 0 && id == up.btns.detect(x, y)) useAction(id, STUDIO);
        else up.paint();
        return 0;
    }
    case WM_CAPTURECHANGED:
        up.btns.down = -1;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// The low-level hook executes on its installing thread. Never wait for GDI, video or
// audio there. Publish only immutable hit rectangles; an unavailable snapshot fails open.
namespace wheelInput {
struct Targets {
    RECT dock{}, bar{};
    deskClick::SurfaceIds shell{};
    HWND popup = nullptr;
    HWND owner = nullptr, dockWnd = nullptr, barWnd = nullptr;
    Ticks stamp = 0;
    int hit(POINT pt) const {
        return PtInRect(&dock, pt) ? DOCK : PtInRect(&bar, pt) ? BARR : -1;
    }
};
static SRWLOCK lock = SRWLOCK_INIT;
static Targets published;
static HANDLE worker = nullptr, quit = nullptr;
static void publish() {
    diagnostics::Scope trace(diagnostics::Phase::PointerSnapshot);
    if (!worker) return;
    Targets t;
    if (!closing && !modal && !dragging && !showWnd && !game && !locked && deskOn()) {
        t.owner = mainWnd;
        t.stamp = now();
        if (!recovery::safe && !musicEditor.onDesktop && !p.wpePass) t.shell = deskClick::current();
        if (desktopMenuVisible) t.popup = desktopMenu::menu.h;
        else if (dockOverflowMenu.visible && dockOverflowMenu.hwnd) t.popup = dockOverflowMenu.hwnd;
        auto &d = tiles[DOCK];
        if (d.visible && d.handle && IsWindowVisible(d.handle) && GetWindowRect(d.handle, &t.dock)) {
            t.dockWnd = d.handle;
            float z = max(.25f, d.z);
            bool filled = dockBarFill && !testing;
            float raw = sh - area.bottom >= 24 ? (sh - area.bottom) / z : 38.f;
            LONG h = LONG(ceilf(((filled ? clamp(raw,36.f,48.f) : 64.f) + 6.f)*z));
            t.dock.top = max(t.dock.top,t.dock.bottom-h);
            if (!filled) {
                LONG mid = (t.dock.left+t.dock.right)/2;
                LONG half = LONG(ceilf(max(120.f,motion.rail.width+24.f)*z*.5f));
                t.dock.left = max(t.dock.left, mid-half);
                t.dock.right = min(t.dock.right, mid+half);
            }
        }
        auto &b = tiles[BARR];
        if (b.visible && b.handle && IsWindowVisible(b.handle) && GetWindowRect(b.handle,&t.bar))
            t.barWnd = b.handle;
    }
    if (t.shell.view && !t.popup) {
        POINT cursor{};
        if (GetCursorPos(&cursor)) deskClick::accepts(t.shell, cursor);
    }
    AcquireSRWLockExclusive(&lock);
    published = t;
    ReleaseSRWLockExclusive(&lock);
}
static LRESULT CALLBACK hook(int code, WPARAM wp, LPARAM lp) {
    constexpr Ticks publishedTtl = 1000;
    static deskClick::Press press; // confined to the thread that installed the hook
    if (code == HC_ACTION && wp == WM_RBUTTONUP && press.view) {
        auto held=press;
        press={};
        if (TryAcquireSRWLockShared(&lock)) {
            Targets t=published;
            ReleaseSRWLockShared(&lock);
            const auto &ev=*reinterpret_cast<const MSLLHOOKSTRUCT *>(lp);
            if (t.owner && now()-t.stamp<=publishedTtl && held.isClick(t.shell.view,ev.pt))
                PostMessageW(t.owner,deskClick::message,reinterpret_cast<WPARAM>(held.view),
                             MAKELPARAM(ev.pt.x,ev.pt.y));
        }
        return 1; // Explorer never saw this down, so do not forward its matching up.
    }
    // When Explorer retains focus the popup might not receive WA_INACTIVE.
    // Dismiss on an outside click without taking that click from the target.
    if (code == HC_ACTION && (wp==WM_LBUTTONDOWN || wp==WM_RBUTTONDOWN || wp==WM_MBUTTONDOWN) &&
        TryAcquireSRWLockShared(&lock)) {
        HWND popup=published.popup;
        ReleaseSRWLockShared(&lock);
        if (popup && WindowFromPoint(reinterpret_cast<const MSLLHOOKSTRUCT *>(lp)->pt)!=popup)
            PostMessageW(popup,WM_CANCELMODE,0,0);
    }
    if (code == HC_ACTION && wp == WM_MOUSEMOVE && TryAcquireSRWLockShared(&lock)) {
        Targets t = published;
        ReleaseSRWLockShared(&lock);
        if (t.shell.view && !t.popup && now() - t.stamp <= publishedTtl) {
            const auto &ev = *reinterpret_cast<const MSLLHOOKSTRUCT *>(lp);
            deskClick::accepts(t.shell, ev.pt);
        }
    }
    if (code == HC_ACTION && wp == WM_RBUTTONDOWN) {
        press={};
        if (!deskClick::modified() && TryAcquireSRWLockShared(&lock)) {
            Targets t=published;
            ReleaseSRWLockShared(&lock);
            const auto &ev=*reinterpret_cast<const MSLLHOOKSTRUCT *>(lp);
            if (t.owner && now()-t.stamp<=publishedTtl && deskClick::accepts(t.shell,ev.pt)) {
                press={t.shell.view,ev.pt};
                return 1;
            }
        }
    }
    if (code == HC_ACTION && wp == WM_MOUSEWHEEL && TryAcquireSRWLockShared(&lock)) {
        Targets t = published;
        ReleaseSRWLockShared(&lock);
        const auto &ev = *reinterpret_cast<const MSLLHOOKSTRUCT *>(lp);
        int k = t.hit(ev.pt);
        if (t.owner && k >= 0 && now()-t.stamp <= publishedTtl && HIWORD(ev.mouseData) &&
            WindowFromPoint(ev.pt) == (k == DOCK ? t.dockWnd : t.barWnd)) {
            WORD flags = WORD(k);
            if (GetAsyncKeyState(VK_MENU) & 0x8000) flags |= 0x100;
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000) flags |= 0x200;
            if (PostMessageW(t.owner,wmHookWheel,MAKEWPARAM(flags,HIWORD(ev.mouseData)),
                             MAKELPARAM(ev.pt.x,ev.pt.y))) return 1;
        }
    }
    return CallNextHookEx(nullptr,code,wp,lp);
}
static DWORD WINAPI run(void *) {
    MSG msg{};
    PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
    HHOOK h = SetWindowsHookExW(WH_MOUSE_LL,hook,inst,0);
    if (!h) return 1; // local WM_MOUSEWHEEL remains available
    while (MsgWaitForMultipleObjectsEx(1,&quit,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0+1) {
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if (msg.message==WM_QUIT) { SetEvent(quit); break; }
            DispatchMessageW(&msg);
        }
    }
    UnhookWindowsHookEx(h);
    return 0;
}
static void start() {
    if (worker) return;
    quit=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if (!quit) return;
    worker=CreateThread(nullptr,0,run,nullptr,0,nullptr);
    if (!worker) { CloseHandle(quit); quit=nullptr; }
}
static void stop() {
    if (!worker) return;
    SetEvent(quit);
    WaitForSingleObject(worker,INFINITE);
    CloseHandle(worker); CloseHandle(quit);
    worker=quit=nullptr;
}
}
static void handleTileWheel(int k, int wheel, POINT screenPt, bool altDown, bool ctrlDown) {
    auto &t = tiles[k];
    if (!t.handle || !t.visible || modal || dragging) return;
    auto &b = t.b;
    static int remainder = 0, previousTile = -1, previousFlags = 0;
    static Ticks lastWheel = 0;
    static wstring previousKey;
    const DockApp *app = nullptr;
    POINT local = screenPt;
    if (k == DOCK && altDown && ScreenToClient(t.handle, &local))
        app = dockApp(b.detect(local.x / t.z, local.y / t.z));
    int flags = (altDown ? 1 : 0) | (ctrlDown ? 2 : 0);
    const wstring key = app ? app->key : wstring{};
    Ticks current = now();
    if (previousTile != k || previousFlags != flags || key != previousKey || current - lastWheel > 500)
        remainder = 0;
    previousTile = k;
    previousFlags = flags;
    previousKey = key;
    lastWheel = current;
    remainder += wheel;
    int delta = remainder / WHEEL_DELTA;
    remainder %= WHEEL_DELTA;
    if (!delta) return;
    if (app) {
        taskbar::tracker.requestVolume(*app, delta * 3);
        return;
    }
    if (ctrlDown) {
        auto previous=widgetGrid::box(t);
        if (k != DOCK) remember(t);
        p.size[k] = clamp(p.size[k] + delta * 5, 70, 150);
        if(k<COUNT && p.magnet && !altDown) {
            place(k,t);
            widgetGrid::apply(t,&previous);
            remember(t);
        }
        settings(true);
        if (k == DOCK) {
            if (dockOverflowMenu.visible) dockOverflowMenu.hide();
            layoutDock();
            motion.dockNeedsPaint = true;
            if (IsWindowVisible(mainWnd) && page == 3) InvalidateRect(mainWnd, nullptr, FALSE);
            setTimerRate(16);
        } else repaint(k);
        return;
    }
    if (k == DOCK || k == BARR || k == ISLAND || k == MUSIC) {
        sound.requestVolume(delta * 3, true);
        if (k == DOCK) {
            motion.dockNeedsPaint = true;
            if (tiles[BARR].visible) repaint(BARR);
            if (tiles[ISLAND].visible) repaint(ISLAND);
            setTimerRate(16);
        } else {
            repaint(k);
            if (k == BARR && tiles[DOCK].visible) motion.dockNeedsPaint = true;
            if (k != ISLAND && tiles[ISLAND].visible) repaint(ISLAND);
            setTimerRate(16);
        }
    } else if (k == FACE) {
        useAction(delta == 1 ? A_VISNEXT : A_VISPREV, k);
    }
}

void addClass(const wchar_t *name, WNDPROC procedure, UINT style = 0) {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = style;
    wc.hInstance = inst;
    wc.lpfnWndProc = procedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = name;
    wc.hIcon = appIcon;
    wc.hIconSm = appIcon;
    RegisterClassExW(&wc);
}

void startDesktopServices(){
    static bool started=false;
    if(started || !mainWnd)return;
    started=true;
    if(!testing){
        lyrics::engine.start();
        systray::engine.start(mainWnd);
        wheelInput::start();
    }
    if (!taskbar::tracker.start(mainWnd)) {
        p.hideTaskbar = 0;
        notify(tr(L"Не удалось запустить отслеживание окон", L"Could not start window tracking"));
    }
#ifndef TETO_TEST
    scheduleSettings = [](const wstring &file, const wstring &data) {
        return taskbar::tracker.save(file, data);
    };
#endif
#ifndef TETO_TEST
    music::start(folder);
#endif
    mediaKick = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    mediaThread = CreateThread(nullptr, 0, mediaLoop, nullptr, 0, nullptr);
}
void startMain() {
    diagnostics::Scope trace(diagnostics::Phase::StudioStart);
    dimensions();
    curArrow = LoadCursorW(nullptr, IDC_ARROW);
    curHand = LoadCursorW(nullptr, IDC_HAND);
    curSizeAll = LoadCursorW(nullptr, IDC_SIZEALL);
    curSizeWE = LoadCursorW(nullptr, IDC_SIZEWE);
    taskbarReady = RegisterWindowMessageW(L"TaskbarCreated");
    appIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
    addClass(quick::className,quick::proc);
    addClass(mainClass, mainProc);
    addClass(desktopMenu::windowClass, desktopMenu::proc);
    addClass(tileClass, tileProc);
    addClass(screenClass, stageProc);
    addClass(L"TetoDesk.Query", queryProc);
    addClass(L"TetoDesk.Corner.1", cornerProc);
    addClass(L"TetoDesk.TrayFlyout.1", trayFlyoutProc);
    addClass(L"TetoDesk.TrayCtx.1", trayCtxProc);
    addClass(L"TetoDesk.WinPeek.1", winPeekProc);
    addClass(L"TetoDesk.DockOverflow.1", dockOverflowProc);
    addClass(L"TetoDesk.Update.1", updatePopupProc);
    addClass(musicDrag::frameClass, musicDrag::frameProc);
    addClass(musicDrag::ctrlClass, musicDrag::ctrlProc);
    mainWnd =
        CreateWindowExW(WS_EX_APPWINDOW, mainClass, L"Teto Desk", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0,
                        0, 1, 1, nullptr, nullptr, inst, nullptr);
#ifdef TETO_DIAGNOSTIC
    diagnostics::setWindow(mainWnd);
#endif
    moveMain(true);
    applyDarkFrame(mainWnd,true,p.light);
    DragAcceptFiles(mainWnd, TRUE);
    if (!testing) {
        hotkey = RegisterHotKey(mainWnd, 1, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'T');
        zenHotkey = RegisterHotKey(mainWnd, 3, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'Z');
        WTSRegisterSessionNotification(mainWnd, NOTIFY_FOR_THIS_SESSION);
        AddClipboardFormatListener(mainWnd);
        tray();
        if (!recovery::safe && p.updateCheck) SetTimer(mainWnd, 4, 7000, nullptr);
    }
    if(!recovery::safe)startDesktopServices();
    setTimerRate(16);
}

void cleanup() {
    closing = true;
    if (musicEditor.onDesktop) musicDrag::stop(false, false);
    musicEditor.open = false;
    musicEditor.releaseScratch();
    nestedFrames.leave(true);
    desktopMenu::menu.destroy();
    quick::destroy();
    if(recovery::armed)recovery::healthy();
    wheelInput::stop();
    restoreTaskbarWindows();
    deskCorner.destroy();
    winPeek.destroy();
    dockOverflowMenu.destroy();
    diagnostics::setPhase(diagnostics::Phase::ShutdownWorkers);
    updater::engine.destroy();
    systray::ctxMenu.destroy();
    systray::flyout.destroy();
    systray::engine.stop();
    scheduleSettings = nullptr;
    taskbar::tracker.stop();
    stopMedia = true;
    if(mediaKick)SetEvent(mediaKick);
    music::stop();
    stopWeather();
    stopLockAsync();
    if (mediaThread) {
        WaitForSingleObject(mediaThread, INFINITE);
        CloseHandle(mediaThread);
        mediaThread = nullptr;
    }
    if (mediaKick) {
        CloseHandle(mediaKick);
        mediaKick = nullptr;
    }
    MSG pending{};
    while (PeekMessageW(&pending, mainWnd, wmMedia, wmMedia, PM_REMOVE)) {
        if (!pending.wParam) delete reinterpret_cast<Playing *>(pending.lParam);
    }
    if (showWnd) finishShow();
    if (!testing) {
        tray(false);
        if (hotkey) UnregisterHotKey(mainWnd, 1);
        if (zenHotkey) UnregisterHotKey(mainWnd, 3);
        WTSUnRegisterSessionNotification(mainWnd);
        RemoveClipboardFormatListener(mainWnd);
        lyrics::engine.stop();
    }
    KillTimer(mainWnd, 1);
    KillTimer(mainWnd,inputLayout::timer);
    diagnostics::setPhase(diagnostics::Phase::ShutdownDesktop);
    freeTiles();
#ifdef TETO_DIAGNOSTIC
    diagnostics::setWindow(nullptr);
#endif
    DestroyWindow(mainWnd);
    mainWnd = nullptr;
    mainBuf.reset();
    stageBuf.reset();
    stageArt.reset();
    sound.free();
    pins.clear();
    openApps.clear();
    openAppOrder.clear();
    dockOverflow.clear();
    leavingIcons.clear();
    systray::items.clear();
    purge();
    cover.reset();
}
