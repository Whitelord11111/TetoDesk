#pragma once
#include "Actions.hpp"
#include <wtsapi32.h>

UINT taskbarReady = 0;
constexpr UINT wmHookWheel = WM_APP + 29;
static void handleTileWheel(int k, int delta, POINT screenPt, bool altDown, bool ctrlDown);
HCURSOR curArrow = nullptr, curHand = nullptr, curSizeAll = nullptr, curSizeWE = nullptr;

void showStudio(int tab) {
    if (tab >= 0) {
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
    autoStart = startup();
    if (IsIconic(mainWnd)) ShowWindow(mainWnd, SW_RESTORE);
    ShowWindow(mainWnd, testing ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!testing) SetForegroundWindow(mainWnd);
    InvalidateRect(mainWnd, nullptr, FALSE);
    nextCheck = 0;
    setTimerRate(16);
}

void hideStudio() {
    ShowWindow(mainWnd, SW_HIDE);
    mainBuf.reset();
    purge();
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

enum class DockVerb { Open, New, Pin, Unpin, Select, Close };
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
    case DockVerb::Select:
    case DockVerb::Close:
        if (index >= app.windows.size()) return;
        if (auto &w = app.windows[index]; w.valid()) {
            if (verb == DockVerb::Select) taskbar::activateWindow(w);
            else PostMessageW(w.handle, WM_CLOSE, 0, 0);
        }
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
        if (overflow || a.windows.empty()) entry(menu, DockVerb::Open, L"Открыть");
        if (a.windows.size() > 1) {
            for (size_t j = 0; j < a.windows.size(); ++j) {
                auto &w = a.windows[j];
                entry(menu, DockVerb::Select, menuText(w.title.empty() ? a.name : w.title), j,
                      w.handle == a.foreground ? MF_CHECKED : 0);
            }
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        entry(menu, DockVerb::New, L"Новое окно", 0, a.path.empty() ? MF_GRAYED : 0);
        if (a.pin >= 0) entry(menu, DockVerb::Unpin, L"Открепить из дока");
        else entry(menu, DockVerb::Pin, L"Закрепить в доке", 0,
                   a.path.empty() || p.pins.size() >= MAX_PINS ? MF_GRAYED : 0);
        if (a.windows.size() == 1) entry(menu, DockVerb::Close, L"Закрыть окно");
        if (a.windows.size() > 1) {
            HMENU list = CreatePopupMenu();
            if (!list) continue;
            if (!AppendMenuW(menu, MF_POPUP, UINT_PTR(list), L"Закрыть окно")) {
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
    modal = true;
    SetForegroundWindow(mainWnd);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainWnd, nullptr);
    DestroyMenu(menu);
    modal = false;
    PostMessageW(mainWnd, WM_NULL, 0, 0);
    if (cmd && cmd <= commands.size()) {
        auto &item = commands[cmd - 1];
        dockCommand(apps[item.app], item.verb, item.window);
    }
    if (dockUpdatePending) receiveDock();
}

void trayMenu(int k, int id) {
    if (k == DOCK && (dockApp(id) || id == A_OVERFLOW)) {
        dockMenu(id);
        return;
    }
    HMENU menu = CreatePopupMenu();
    auto entry = [&](int cmd, const wstring &s, bool check = false) {
        AppendMenuW(menu, MF_STRING | (check ? MF_CHECKED : 0), cmd, s.c_str());
    };
    auto sep = [&]() { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
    entry(A_OPEN, L"Открыть Teto Desk");
    entry(A_ENABLE, L"Рабочий стол", p.desk != 0);
    entry(A_PAUSE, paused ? L"Возобновить эффекты" : L"Пауза эффектов");
    entry(A_ZEN, zenHotkey ? L"Режим дзен (Win+Alt+Z)" : L"Режим дзен", zenMode);
    if (k == DOCK) {
        sep();
        entry(A_DOCK_TOP, L"Док поверх окон (умное скрытие)", p.dockTop != 0);
        entry(A_HIDETASKBAR, L"Скрывать панель задач Windows", p.hideTaskbar != 0);
        entry(A_SHOW_DESKTOP, L"Свернуть все окна");
        entry(A_ADD, L"Добавить ярлык…");
    }
    if (k == ISLAND || k == MUSIC) {
        sep();
        if (song.hasTrackMeta && music::ui.ready)
            entry(A_LIKE, music::ui.index.liked(song) ? L"Убрать из избранного" : L"В избранное");
        entry(A_OPEN_FAVORITES, L"Открыть favorites.tsv");
        entry(A_EXPORT_PLAYLIST, L"Экспорт .m3u");
    }
    if (k == ISLAND) {
        sep();
        entry(A_LYRICS, L"Живые тексты песен (Lyrics)", p.lyrics != 0);
        entry(A_OSD, L"Системные уведомления в островке", p.osd != 0);
        entry(A_OVER, L"Поверх окон", p.top != 0);
    }
    if (k >= 0 && k < COUNT) {
        sep();
        if (k == CLOCK) entry(A_STYLE, L"Сменить вид часов");
        if (k == WEATHER) entry(A_CITY, L"Город…");
        entry(A_WIDGET + k, L"Скрыть виджет");
    }
    sep();
    entry(A_TAB + 2, L"Виджеты");
    entry(A_TAB + 4, L"Музыка");
    entry(A_TAB + 5, L"Вход и перезапуск");
    entry(A_TAB + 6, L"Настройки");
    sep();
    entry(A_EXIT, L"Выйти из Teto Desk");
    POINT pt;
    GetCursorPos(&pt);
    modal = true;
    SetForegroundWindow(mainWnd);
    unsigned trackAtOpen = trackGeneration.load();
    int result = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainWnd, nullptr);
    DestroyMenu(menu);
    modal = false;
    PostMessageW(mainWnd, WM_NULL, 0, 0);
    if (result == A_LIKE && trackAtOpen != trackGeneration) return;
    if (result) useAction(result, k);
}

void track(HWND h) {
    TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
    TrackMouseEvent(&t);
}

void remember(Tile &t) {
    if (t.kind == DOCK) return;
    p.px[t.kind] = clamp((t.x + t.w / 2 - int(area.left)) * 10000 / int(area.right - area.left), 0, 10000);
    p.py[t.kind] = (t.kind == ISLAND)
                       ? 0
                       : clamp((t.y - int(area.top)) * 10000 / int(area.bottom - area.top), 0, 10000);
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
                            wstring tip = isPinAction ? (L"Закрепить · " + baseLbl) : baseLbl;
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
                t.x = clamp(int(orig.x) + dx, l, max(l, r - t.w));
                t.y = (k == ISLAND) ? u : clamp(int(orig.y) + dy, u, max(u, d - t.h));
                POINT pos{t.x, t.y};
                if (HWND parent = GetParent(h)) ScreenToClient(parent, &pos);
                SetWindowPos(h,
                             (k == ISLAND && p.top) ? HWND_TOPMOST : HWND_TOP,
                             pos.x, pos.y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE);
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
                return 0;
            }
            if (b.down == A_SYSTRAY || b.down == A_SYSTRAY_BAR) {
                Ticks tNow = now();
                trayDownWasOpen = systray::flyout.visible || systray::engine.isOverflowOpen() ||
                                  (tNow < systray::engine.lastHideAt() + 350) ||
                                  (tNow < systray::flyout.lastHiddenAt + 350);
            } else {
                trayDownWasOpen = false;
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
        if (k == DOCK && !modal && !dragging)
            if (auto *app = dockApp(b.detect(x, y))) clickDockApp(*app, true);
        return 0;
    case WM_RBUTTONUP: {
        int hit = b.detect(x, y);
        if (k == DOCK) winPeek.hide();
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
        int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1;
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        bool altDown = ((GetKeyState(VK_MENU) | GetAsyncKeyState(VK_MENU)) & 0x8000) != 0;
        bool ctrlDown = ((GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0) ||
                        (((GetKeyState(VK_CONTROL) | GetAsyncKeyState(VK_CONTROL)) & 0x8000) != 0);
        handleTileWheel(k, delta, pt, altDown, ctrlDown);
        return 0;
    }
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

void moveMain(bool center) {
    dimensions();
    int w = int(roundf(DW * uiScale)), h = int(roundf(DH * uiScale));
    RECT rc;
    GetWindowRect(mainWnd, &rc);
    int x = center ? (area.left + area.right - w) / 2
                   : clamp(int(rc.left), int(area.left), max(int(area.left), int(area.right) - w));
    int y = center ? (area.top + area.bottom - h) / 2
                   : clamp(int(rc.top), int(area.top), max(int(area.top), int(area.bottom) - h));
    SetWindowPos(mainWnd, nullptr, x, y, w, h, SWP_NOACTIVATE | SWP_NOZORDER);
}

LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (taskbarReady && m == taskbarReady) {
        tray();
        SetTimer(h, 2, 900, nullptr);
        return 0;
    }
    float x = GET_X_LPARAM(lp) / uiScale, y = GET_Y_LPARAM(lp) / uiScale;
    auto &b = studioButtons;
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        auto dc = BeginPaint(h, &ps);
        if (IsWindowVisible(h)) {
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
    case WM_TIMER:
        if (wp == 1) {
            motion.step(load.cpu, load.mem, load.ours, load.priv, sound.level, now() < toastEnd, paused,
                        song.playing);
            tick();
            bool studioVis = IsWindowVisible(h) && !IsIconic(h);
            bool videoLiveInStudio =
                studioVis && (page == 0 || page == 1) && videoBridge.hasVideo && videoBridge.hasVideo(choice) &&
                !paused;
            if (studioVis && (motion.hasStudioAnimation() || videoLiveInStudio)) {
                InvalidateRect(h, nullptr, FALSE);
                setTimerRate(16);
            }
        } else if (wp == 2) {
            KillTimer(h, 2);
            moveMain(false);
            updateDesk(true);
        } else if (wp == 4) {
            KillTimer(h, 4);
            if (!testing && p.updateCheck) updater::engine.checkAsync(false);
        }
        return 0;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
        if (mainWnd) SetTimer(mainWnd, 2, 400, nullptr);
        return 0;
    case WM_SETTINGCHANGE:
        if (mainWnd && wp == SPI_SETWORKAREA && now() > lastSelfWorkAreaAt + 1500)
            SetTimer(mainWnd, 2, 400, nullptr);
        break;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK) {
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
            nextCheck = 0;
            if (focusAutoPaused) {
                if (p.osd) island2::state.showFocus(L"Фокус на паузе");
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
            if (p.osd) island2::state.showFocus(L"Фокус на паузе");
        }
        return TRUE;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(b.hot >= 0 ? curHand : curArrow);
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        track(h);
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
        b.hot = -1;
        InvalidateRect(h, nullptr, FALSE);
        setTimerRate(16);
        return 0;
    case WM_LBUTTONDOWN: {
        int hit = b.detect(x, y);
        if (hit < 0 && (y <= TOP_H || x < SB_W)) {
            SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, lp);
            return 0;
        }
        b.down = hit;
        if (hit == A_LIKE) b.pressedTrack = b.mediaFrame;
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
        ReleaseCapture();
        if (id == A_LIKE && b.pressedTrack != trackGeneration) return 0;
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
    case WM_CAPTURECHANGED:
        b.down = -1;
        return 0;
    case WM_DROPFILES:
        drops((HDROP)wp, STUDIO);
        return 0;
    case WM_CLOSE:
        hideStudio();
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            hideStudio();
        else if (wp == VK_F11)
            beginShow(1, page != 4);
        else if (wp == VK_RIGHT || wp == VK_LEFT)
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
    case wmHookWheel: {
        WORD flags = LOWORD(wp);
        short wheel = short(HIWORD(wp));
        int k = int(flags & 0xFF);
        bool altDown = (flags & 0x0100) != 0;
        bool ctrlDown = (flags & 0x0200) != 0;
        if (k >= 0 && k < NWIN && wheel != 0)
            handleTileWheel(k, wheel > 0 ? 1 : -1, POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, altDown, ctrlDown);
        return 0;
    }
    case wmDockError:
        notify(wp ? L"Не удалось сохранить настройки" : L"Не удалось открыть приложение");
        return 0;
    case wmMusicStore:
        music::completions.drain();
        motion.musicDirty = true;
        setTimerRate(16);
        if (page == 4 && IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
        return 0;
    case wmMedia:
        if (wp) {
            if (IsWindowVisible(mainWnd)) notify(L"Плеер не поддерживает эту команду");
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
        } else if (wp == 3 || wp == 4) {
            systray::receiveSnapshot();
            if (systray::flyout.visible) {
                systray::flyout.paint();
                if (wp == 4 && systray::flyout.hwnd) SetForegroundWindow(systray::flyout.hwnd);
            }
        }
        motion.dockNeedsPaint = true;
        setTimerRate(16);
        return 0;
    case wmVideoReady:
        if (videoBridge.onVideoReady && videoBridge.onVideoReady(wp, lp)) {
            int old = choice;
            choice = 3;
            p.bg = 3;
            p.wall = p.desk = 1;
            p.wpePass = 0;
            thumb[3].reset();
            paintedPath.clear();
            motion.onHeroChange(old, choice);
            if (videoBridge.onSelect) videoBridge.onSelect(choice);
            settings(true);
            updateDesk();
            InvalidateRect(mainWnd, nullptr, FALSE);
            setTimerRate(16);
        } else {
            InvalidateRect(mainWnd, nullptr, FALSE);
        }
        return 0;
    case WM_CLIPBOARDUPDATE:
        if (!testing && island2::state.onClipboardUpdate(!game && !showWnd && !locked)) {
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
            notify(L"Фон экрана блокировки обновлён");
        else {
            notify(L"Windows отклонила смену фона — выберите картинку вручную", 7000);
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
        int hit = f.btns.detect(x, y);
        if (hit != f.btns.hot) {
            f.btns.hot = hit;
            f.paint();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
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
                if (!testing) systray::engine.invokeItem(chosen);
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
            !systray::ctxMenu.visible && !systray::engine.hydrating.load())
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
                else if (!testing) systray::engine.invokeItem(chosen);
                break;
            case A_TRAY_CTX_NATIVE:
                if (!testing) systray::engine.rightClickItem(chosen, fAx, fAy);
                break;
            case A_TRAY_CTX_CLOSE:
                if (isTeto) useAction(A_EXIT, DOCK);
                else if (!testing) systray::closeTrayAppAsync(chosen, false);
                break;
            case A_TRAY_CTX_KILL:
                if (!isTeto && !testing) systray::closeTrayAppAsync(chosen, true);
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
                dockCommand(appCopy, appCopy.pin >= 0 ? DockVerb::Unpin : DockVerb::Pin);
                pk.app.pin = appCopy.pin >= 0 ? -1 : 0;
                pk.paint();
            } else if (id >= A_PEEK_WIN && id < A_PEEK_WIN + int(pk.app.windows.size())) {
                auto win = pk.app.windows[id - A_PEEK_WIN];
                pk.hide();
                if (win.valid()) taskbar::activateWindow(win);
            } else if (id >= A_PEEK_CLOSE && id < A_PEEK_CLOSE + int(pk.app.windows.size())) {
                size_t idx = size_t(id - A_PEEK_CLOSE);
                auto win = pk.app.windows[idx];
                if (win.valid()) PostMessageW(win.handle, WM_CLOSE, 0, 0);
                pk.app.windows.erase(pk.app.windows.begin() + idx);
                if (pk.app.windows.empty()) pk.hide();
                else pk.paint();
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

HHOOK wheelHook = nullptr;

static bool pointInDockBar(POINT pt) {
    auto &d = tiles[DOCK];
    if (!d.handle || !d.visible || !IsWindowVisible(d.handle)) return false;
    RECT rc{};
    if (!GetWindowRect(d.handle, &rc) || !PtInRect(&rc, pt)) return false;
    float z = max(0.25f, d.z);
    float lx = float(pt.x - rc.left) / z;
    float ly = float(pt.y - rc.top) / z;
    float lw = float(rc.right - rc.left) / z;
    float lh = float(rc.bottom - rc.top) / z;
    bool barMode = dockBarFill && !testing;
    float rawBar = (sh > area.bottom && sh - area.bottom >= 24) ? float(sh - area.bottom) / z : 38.f;
    float barH = barMode ? clamp(rawBar, 36.f, 48.f) : 64.f;
    float capTop = lh - barH - 6.f;
    if (ly < capTop) return false;
    if (!barMode) {
        float cw = max(120.f, motion.rail.width + 24.f);
        float c0 = lw * 0.5f - cw * 0.5f;
        if (lx < c0 || lx > c0 + cw) return false;
    }
    return true;
}

static LRESULT CALLBACK lowLevelWheelProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == WM_MOUSEWHEEL && !closing && !modal && !dragging && !showWnd && !game && mainWnd) {
        const auto *ms = reinterpret_cast<const MSLLHOOKSTRUCT *>(lp);
        short wheel = short(HIWORD(ms->mouseData));
        if (wheel != 0) {
            POINT pt = ms->pt;
            int targetTile = -1;
            if (pointInDockBar(pt)) {
                targetTile = DOCK;
            } else if (tiles[BARR].handle && tiles[BARR].visible && IsWindowVisible(tiles[BARR].handle)) {
                RECT rc{};
                if (GetWindowRect(tiles[BARR].handle, &rc) && PtInRect(&rc, pt)) targetTile = BARR;
            }
            if (targetTile >= 0) {
                WORD flags = WORD(targetTile & 0xFF);
                if (GetAsyncKeyState(VK_MENU) & 0x8000) flags |= 0x0100;
                if (GetAsyncKeyState(VK_CONTROL) & 0x8000) flags |= 0x0200;
                PostMessageW(mainWnd, wmHookWheel, MAKEWPARAM(flags, wheel), MAKELPARAM(pt.x, pt.y));
                return 1;
            }
        }
    }
    return CallNextHookEx(wheelHook, code, wp, lp);
}

static void handleTileWheel(int k, int delta, POINT screenPt, bool altDown, bool ctrlDown) {
    auto &t = tiles[k];
    if (!t.handle || !t.visible) return;
    auto &b = t.b;
    if (k == DOCK && altDown) {
        POINT pt = screenPt;
        if (!modal && !dragging && ScreenToClient(t.handle, &pt)) {
            int id = b.detect(pt.x / t.z, pt.y / t.z);
            if (auto *app = dockApp(id)) {
                taskbar::tracker.requestVolume(*app, delta * 3);
                return;
            }
        }
    }
    if (ctrlDown) {
        if (k != DOCK) remember(t);
        p.size[k] = clamp(p.size[k] + delta * 5, 70, 150);
        settings(true);
        if (k == DOCK) {
            layoutDock();
            motion.dockNeedsPaint = true;
            setTimerRate(16);
        } else repaint(k);
        return;
    }
    if (k == DOCK || k == BARR || k == ISLAND || k == MUSIC) {
        if (sound.muted && delta > 0) sound.levels(-2);
        sound.levels(sound.level + delta * 3);
        island2::state.showVolume(sound.level, sound.muted);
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

void startMain() {
    dimensions();
    curArrow = LoadCursorW(nullptr, IDC_ARROW);
    curHand = LoadCursorW(nullptr, IDC_HAND);
    curSizeAll = LoadCursorW(nullptr, IDC_SIZEALL);
    curSizeWE = LoadCursorW(nullptr, IDC_SIZEWE);
    taskbarReady = RegisterWindowMessageW(L"TaskbarCreated");
    appIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
    addClass(mainClass, mainProc);
    addClass(tileClass, tileProc);
    addClass(screenClass, stageProc);
    addClass(L"TetoDesk.Query", queryProc);
    addClass(L"TetoDesk.Corner.1", cornerProc);
    addClass(L"TetoDesk.TrayFlyout.1", trayFlyoutProc);
    addClass(L"TetoDesk.TrayCtx.1", trayCtxProc);
    addClass(L"TetoDesk.WinPeek.1", winPeekProc);
    addClass(L"TetoDesk.Update.1", updatePopupProc);
    mainWnd =
        CreateWindowExW(WS_EX_APPWINDOW, mainClass, L"Teto Desk", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0,
                        0, 1, 1, nullptr, nullptr, inst, nullptr);
    moveMain(true);
    applyDarkFrame(mainWnd, true);
    DragAcceptFiles(mainWnd, TRUE);
    if (!testing) {
        hotkey = RegisterHotKey(mainWnd, 1, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'T');
        zenHotkey = RegisterHotKey(mainWnd, 3, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'Z');
        WTSRegisterSessionNotification(mainWnd, NOTIFY_FOR_THIS_SESSION);
        AddClipboardFormatListener(mainWnd);
        lyrics::engine.start();
        systray::engine.start(mainWnd);
        if (!wheelHook) wheelHook = SetWindowsHookExW(WH_MOUSE_LL, lowLevelWheelProc, inst, 0);
        tray();
        if (p.updateCheck) SetTimer(mainWnd, 4, 7000, nullptr);
    }
    if (!taskbar::tracker.start(mainWnd)) {
        p.hideTaskbar = 0;
        notify(L"Не удалось запустить отслеживание окон");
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
    setTimerRate(16);
}

void cleanup() {
    closing = true;
    if (wheelHook) {
        UnhookWindowsHookEx(wheelHook);
        wheelHook = nullptr;
    }
    restoreTaskbarWindows();
    deskCorner.destroy();
    winPeek.destroy();
    updater::engine.destroy();
    systray::ctxMenu.destroy();
    systray::flyout.destroy();
    systray::engine.stop();
    scheduleSettings = nullptr;
    taskbar::tracker.stop();
    stopMedia = true;
    SetEvent(mediaKick);
    music::stop();
    if (mediaThread && WaitForSingleObject(mediaThread, 3000) == WAIT_OBJECT_0) {
        CloseHandle(mediaThread);
        CloseHandle(mediaKick);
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
    freeTiles();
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
