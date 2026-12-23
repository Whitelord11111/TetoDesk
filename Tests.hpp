#pragma once
#include "Events.hpp"
// Built only with -TestBuild. No personal preferences, power actions or autostart changes.
FILE *logfp;
const wstring qa = L"..\\QA\\";
void logTest(const char *msg, ...) {
    va_list v;
    va_start(v, msg);
    vfprintf(logfp, msg, v);
    va_end(v);
    fputc('\n', logfp);
    fflush(logfp);
}
void pump(int ms) {
    auto end = now() + ms;
    do {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                closing = true;
                break;
            }
            TranslateMessage(&m);
            DispatchMessageW(&m);
            if (now() >= end) break;
        }
        Sleep(4);
    } while (now() < end && !closing);
}
int failures = 0;
void check(bool ok, const char *name) {
    logTest("%s %s", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
template <class Predicate> bool until(int ms, Predicate done) {
    Ticks end = now() + ms;
    while (!done() && !closing && now() < end) pump(8);
    return done();
}

struct GuiCounts {
    DWORD gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    DWORD user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    bool same(GuiCounts other) const { return gdi == other.gdi && user == other.user; }
};

void checkPng(Bitmap *img, const wstring &file) {
    bool saved = savePNG(img, file);
    Bitmap decoded(file.c_str());
    bool ok = saved && decoded.GetLastStatus() == Ok && decoded.GetWidth() == img->GetWidth() &&
              decoded.GetHeight() == img->GetHeight();
    check(ok, utf8(file).c_str());
}

void dockResources() {
    vector<DockApp> sample = pins;
    if (sample.empty()) return check(false, "resource test needs pinned apps");
    sample[0].windows.resize(3);
    auto exercise = [&]() {
        Surface canvas(dockWidth(), heights[DOCK]);
        if (!canvas.bitmap) return false;
        Buttons b;
        {
            C c(canvas.bitmap.get(), 1, &b, 0, DOCK);
            dock(c, canvas.w, canvas.h, true);
        }
        vector<DockCommand> cmds;
        auto menu = buildDockMenu(sample, true, cmds);
        bool valid = menu && GetMenuItemCount(menu) == int(sample.size()) && cmds.size() >= 8;
        if (menu) DestroyMenu(menu);
        return valid && !b.hits.empty();
    };
    bool ok = exercise();
    GuiCounts before;
    for (int i = 0; i < 12; ++i) {
        bool painted = exercise();
        ok = painted && before.same(GuiCounts{}) && ok;
    }
    GuiCounts after;
    logTest("Dock 12 cycles GDI %lu -> %lu USER %lu -> %lu", before.gdi, after.gdi, before.user, after.user);
    check(ok && before.same(after), "Dock surfaces and popup trees release GDI/USER");
}

void panelVisibilityChecks() {
    auto both = [](bool visible) {
        for (int k : {ISLAND, DOCK}) {
            auto &t = tiles[k];
            if (!t.handle || t.visible != visible || bool(IsWindowVisible(t.handle)) != visible) return false;
            if (visible && (!t.s.data || !(GetWindowLongPtrW(t.handle, GWL_EXSTYLE) & WS_EX_TOPMOST)))
                return false;
        }
        return true;
    };
    // On the affected machine Win+D produced QUNS_BUSY with Progman in front.
    bool onDesktop = desktopSurface(desktop, GetAncestor(defView, GA_ROOT), GetShellWindow());
    game = fullscreenForPanels(QUNS_BUSY, onDesktop, false);
    updateDesk();
    check(onDesktop && !game && both(true), "Win+D with a busy shell keeps Island and Dock visible");
    check(!fullscreenForPanels(QUNS_BUSY, false, false) && !fullscreenForPanels(QUNS_BUSY, true, true) &&
              fullscreenForPanels(QUNS_RUNNING_D3D_FULL_SCREEN, false, false) &&
              fullscreenForPanels(QUNS_PRESENTATION_MODE, false, false),
          "desktop, maximized app, exclusive game and presentation have distinct visibility rules");
    game = fullscreenForPanels(QUNS_ACCEPTS_NOTIFICATIONS, false, true);
    updateDesk();
    check(game && both(false), "a borderless fullscreen app hides both floating panels");
    nextCheck = 0;
    tick();
    check(!game && both(true) && motion.dockHideT == 0.f, "return from fullscreen restores both panels");
    // Hide the native popups while leaving the cached Tile::visible flags alone.
    ShowWindow(tiles[ISLAND].handle, SW_HIDE);
    ShowWindow(tiles[DOCK].handle, SW_HIDE);
    bool shellHid = !IsWindowVisible(tiles[ISLAND].handle) && !IsWindowVisible(tiles[DOCK].handle);
    nextCheck = 0;
    tick();
    check(shellHid && both(true), "a shell visibility change recovers within one foreground check");
    p.island = p.dock = 0;
    updateDesk();
    nextCheck = 0;
    tick();
    check(!tiles[ISLAND].handle && !tiles[DOCK].handle, "recovery respects disabled panels");
    p.island = p.dock = 1;
    updateDesk();
}

// Exercise the denied-show path on an isolated HWND. Inspect the queued
// system command without applying it to any window on the user's desktop.
void dockWindowStateChecks() {
    using namespace taskbar;
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"TetoDesk QA", WS_OVERLAPPEDWINDOW,
                             0, 0, 32, 32, nullptr, nullptr, inst, nullptr);
    if (!h) return check(false, "create isolated dock command target");
    AppWindow w{h, GetCurrentProcessId(), GetCurrentProcessId()};
    auto denied = [](HWND, int) -> BOOL { SetLastError(ERROR_ACCESS_DENIED); return FALSE; };
    auto accepted = [](HWND, int cmd) -> BOOL { return cmd == SW_RESTORE; };
    MSG msg{};
    auto pending = [&]() { return PeekMessageW(&msg, h, WM_SYSCOMMAND, WM_SYSCOMMAND, PM_REMOVE) != FALSE; };
    check(requestWindowState(w, WindowStateRequest::Restore, denied) && pending() &&
              msg.wParam == SC_RESTORE && !pending(), "denied show posts one restore command");
    check(requestWindowState(w, WindowStateRequest::Minimize, denied) && pending() &&
              msg.wParam == SC_MINIMIZE && !pending(), "denied show posts one minimize command");
    check(requestWindowState(w, WindowStateRequest::Restore, accepted) && !pending(),
          "accepted show does not send duplicate system command");
    ++w.ownerPid;
    check(!requestWindowState(w, WindowStateRequest::Restore, denied) && !pending(),
          "dock rejects a stale window owner before sending commands");
    DestroyWindow(h);
}

void dockLogic() {
    using namespace taskbar;
    dockWindowStateChecks();
    check(eligible(L"Window", 0, false, false) && eligible(L"Window", WS_EX_APPWINDOW, true, false) &&
          !eligible(L"Window", 0, true, false) && !eligible(L"Window", 0, false, true) &&
          !eligible(L"Window", WS_EX_TOOLWINDOW, false, false) &&
          !eligible(L"Window", WS_EX_NOACTIVATE, false, false) &&
          !eligible(L"Progman", 0, false, false) && !eligible(L"WorkerW", 0, false, false) &&
          !eligible(L"Shell_TrayWnd", 0, false, false) && !eligible(L"TetoDesk.Layer.1", 0, false, false),
          "taskbar window filters");
    check(clickAction(0, false, false) == Click::Launch && clickAction(1, false, false) == Click::Focus &&
          clickAction(1, true, false) == Click::Minimize && clickAction(2, true, false) == Click::Cycle &&
          clickAction(2, true, true) == Click::Launch, "click semantics");
    check(clickAction(1, true, false, true) == Click::Focus &&
              clickAction(1, false, false, true) == Click::Focus &&
              clickAction(1, true, true, true) == Click::Launch,
          "foreground but minimized window is restored, Shift still opens a new window");
    check(steamLauncher(L"D:\\Games\\Steam\\bin\\cef\\cef.win64\\steamwebhelper.exe") ==
              L"D:\\Games\\Steam\\steam.exe" && steamLauncher(L"D:\\Other\\steamwebhelper.exe").empty(),
          "Steam CEF window uses the correct installation's launcher");

    // Universal WASAPI media fallback title/artist parser checks (AIMP, VLC, custom players)
    {
        wstring t, a;
        wasapi_media::parseWindowTrack(L"Kasane Teto - Override - AIMP", L"AIMP", t, a);
        check(t == L"Override" && a == L"Kasane Teto", "WASAPI parser extracts AIMP artist and title");
        wasapi_media::parseWindowTrack(L"▶ Mesmerizer.flac - foobar2000", L"foobar2000", t, a);
        check(t == L"Mesmerizer" && a == L"foobar2000", "WASAPI parser strips glyph, extension, and player suffix");
        wasapi_media::parseWindowTrack(L"TetoPlayer", L"TetoPlayer", t, a);
        check(t == L"TetoPlayer" && !a.empty(), "WASAPI parser handles custom player window cleanly");
    }

    // Built-in GitHub updater semver + release JSON parser checks
    {
        check(updater::isNewerVersion(L"v2.3.2", L"2.3.1") && updater::isNewerVersion(L"2.10.0", L"2.3.1") &&
                  updater::isNewerVersion(L"3.0.0", L"2.3.1") && !updater::isNewerVersion(L"2.3.1", L"2.3.1") &&
                  !updater::isNewerVersion(L"2.3.0", L"2.3.1"),
              "updater semver comparison");
        updater::ReleaseInfo rel;
        const string sample =
            R"({"tag_name":"v2.3.2","html_url":"https://github.com/Whitelord11111/TetoDesk/releases/tag/v2.3.2",)"
            R"("body":"## Hotfix\n- Universal AIMP support","assets":[{"name":"SHA256SUMS.txt","size":120,)"
            R"("browser_download_url":"https://github.com/Whitelord11111/TetoDesk/releases/download/v2.3.2/SHA256SUMS.txt"},)"
            R"({"name":"TetoDesk.exe","size":29510656,)"
            R"("browser_download_url":"https://github.com/Whitelord11111/TetoDesk/releases/download/v2.3.2/TetoDesk.exe"}]})";
        check(updater::parseReleaseJson(sample, rel) && rel.version == L"2.3.2" && rel.expectedSize == 29510656 &&
                  rel.downloadUrl.find(L"/TetoDesk.exe") != wstring::npos,
              "updater GitHub release JSON parser");
    }
    wchar_t systemDir[MAX_PATH]{};
    check(GetSystemDirectoryW(systemDir, MAX_PATH) &&
          launcherKey(wstring(systemDir) + L"\\notepad.exe") ==
              launcherKey(wstring(appsFolder) + L"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App"),
          "inbox app retains the pinned launcher key");
    DockSnapshot snap;
    vector<DockApp> groups;
    for (int i = 0; i < 42; ++i) {
        DockApp a;
        a.key = a.name = num(i);
        if (i < MAX_PINS) {
            a.pin = i;
            snap.pins.push_back(a);
        }
        for (int k = 1; k <= 3; ++k) a.windows.push_back({HWND(INT_PTR(k))});
        groups.push_back(std::move(a));
    }
    mergeApps(snap, groups, {L"19", L"12"});
    check(snap.pins[0].windows.size() == 3 && snap.open.size() == 30 && snap.open[0].key == L"19",
          "pinned/running deduplication and stable ordering");
    auto &app = snap.pins[0];
    Cycle ring;
    HWND first = ring.next(app, nullptr);
    HWND second = ring.next(app, first);
    std::swap(app.windows[0], app.windows[1]);
    HWND third = ring.next(app, second);
    check(first != second && second != third && first != third && ring.next(app, third) == first,
          "cycle through three windows after Z-order changes");
    vector<DockApp> extra;
    auto wide = makeDockLayout(snap.pins, snap.open, extra, 2560);
    check(wide.count == 32 && wide.index(A_LIST) == -1 && wide.index(A_OVERFLOW) == 28 &&
              wide.index(A_TRASH) == 29 && wide.index(A_SYSTRAY) == 30 && wide.index(A_SHOW_DESKTOP) == 31 &&
              extra.size() == 16 && wide.slots[2].divider && wide.slots[14].divider &&
              wide.slots[29].divider && wide.slots[30].divider,
          "32 slots without Settings gear, with Trash, System Tray, Show Desktop and complete overflow");
    auto small = makeDockLayout(snap.pins, snap.open, extra, 840);
    check(small.canvas() <= 840 && small.count + int(extra.size()) == 48 && small.index(A_LIST) == -1,
          "narrow-screen overflow without redundant Settings gear");
    auto barWide = makeDockLayout(snap.pins, snap.open, extra, 1920, true);
    check(barWide.canvas() <= 1420 && barWide.index(A_LIST) == -1 && barWide.index(A_TRASH) >= 0 &&
              barWide.index(A_SYSTRAY) == -1 && barWide.index(A_SHOW_DESKTOP) == -1 &&
              barWide.index(A_OVERFLOW) >= 0,
          "full-width bar mode reserves room for left and right tray wings without gear");

    // Verify SIGNAL/04 (FACE) widget has zero music playback controls (A_PREV / A_PLAY / A_NEXT)
    {
        Surface fs(widths[FACE], heights[FACE]);
        Buttons fb;
        {
            C c(fs.bitmap.get(), 1.f, &fb, 0, FACE);
            widget(c, FACE, true);
        }
        auto hasHit = [&](int id) {
            return std::any_of(fb.hits.begin(), fb.hits.end(), [id](const Hit &h) { return h.id == id; });
        };
        check(!hasHit(A_PREV) && !hasHit(A_PLAY) && !hasHit(A_NEXT) &&
                  hasHit(A_VISPREV) && hasHit(A_VISNEXT) && hasHit(A_TAPE) && hasHit(A_FULL),
              "SIGNAL/04 widget omits music playback controls while keeping mode/tape/fullscreen controls");
    }

    // Verify openAppOrder preserves user-reordered running apps across makeDockLayout
    {
        auto savedOpenOrder = openAppOrder;
        openAppOrder = {L"25", L"19", L"12"};
        vector<DockApp> extra2;
        auto ordered = makeDockLayout(snap.pins, snap.open, extra2, 2560);
        int firstOpenIdx = 14; // after 2 service + 12 pins
        bool openOrderOk = ordered.count > firstOpenIdx + 2 &&
                           ordered.slots[firstOpenIdx].key == L"25" &&
                           ordered.slots[firstOpenIdx + 1].key == L"19" &&
                           ordered.slots[firstOpenIdx + 2].key == L"12" &&
                           ordered.slots[firstOpenIdx].action >= A_RUN &&
                           snap.open[ordered.slots[firstOpenIdx].action - A_RUN].key == L"25";
        openAppOrder = std::move(savedOpenOrder);
        check(openOrderOk, "openAppOrder preserves user-reordered open apps and original A_RUN action indices");
    }

    // Verify MotionEngine in-Dock drag physics: neighbor parting, velocity pendulum tilt, and drop-settle flight
    {
        MotionEngine rm;
        rm.installDock(wide);
        rm.beginDockReorder(2, 2, 13, wide.slots[2].x, L"0");
        rm.updateDockReorder(wide.slots[4].x, 4);
        rm.qpcInit = true;
        QueryPerformanceFrequency(&rm.qpcFreq);
        float peakTilt = 0.f;
        for (int step = 0; step < 30; ++step) {
            QueryPerformanceCounter(&rm.qpcLast);
            rm.qpcLast.QuadPart -= rm.qpcFreq.QuadPart / 60;
            rm.step(10, 20, 30.f, 10.f, 50, false, false, false);
            peakTilt = max(peakTilt, fabsf(rm.dockDragTilt));
        }
        bool shifted = rm.dockReordering && rm.rail.slots[3].reorderOffset < -20.f &&
                       rm.rail.slots[4].reorderOffset < -20.f && rm.rail.slots[5].reorderOffset == 0.f &&
                       peakTilt > 0.25f && rm.dockDragLiftT > 0.9f && rm.dockDragPulse > 1.f;
        rm.endDockReorder();
        rm.startDockDropSettle(wide.slots[2].key, wide.slots[4].x, 16.f, 1.18f, 4.f);
        bool droppingStarted = rm.dockDropping();
        for (int step = 0; step < 30; ++step) {
            QueryPerformanceCounter(&rm.qpcLast);
            rm.qpcLast.QuadPart -= rm.qpcFreq.QuadPart / 60;
            rm.step(10, 20, 30.f, 10.f, 50, false, false, false);
        }
        check(shifted && !rm.dockReordering && rm.rail.slots[3].reorderOffset == 0.f &&
                  droppingStarted && !rm.dockDropping(),
              "in-Dock drag springs part neighbors, apply velocity tilt, and finish drop-settle cleanly");
    }
    MotionEngine m;
    m.installDock(wide);
    m.rail.slots[3].zoom = .72f;
    std::swap(snap.pins[0], snap.pins[1]);
    m.installDock(makeDockLayout(snap.pins, snap.open, extra, 2560));
    check(m.rail.slots[2].zoom == .72f && m.rail.slots[2].from == wide.slots[3].x,
          "magnification follows app key");
    VolumeMatch match{{44, 45}};
    match.consider(0, S_OK, 99);
    bool ignored = !match.unique();
    match.consider(1, S_OK, 44);
    bool exact = match.unique() && match.index == 1;
    match.consider(2, S_OK, 45);
    VolumeMatch shared{{44}};
    shared.consider(0, S_FALSE, 44);
    check(ignored && exact && !match.unique() && !shared.unique() &&
          changeVolume({L"stale", {AppWindow{}}, 3}) == -1,
          "volume rejects unknown, ambiguous, shared and stale sessions");
}

void sysTrayLogic() {
    using namespace systray;
    wstring n1, t1, n2, t2, n3, t3, n4, t4;
    parseTrayLabel(L"Диспетчер задач ЦП 22%\r\nПамять 80%\r\nДиск 0%\r\nСеть 2%", n1, t1);
    parseTrayLabel(L"Telegram Desktop (21195839) Telegram Desktop (21357382)", n2, t2);
    parseTrayLabel(L" ChatGPT ", n3, t3);
    parseTrayLabel(L"   ", n4, t4);
    check(n1 == L"Диспетчер задач" && t1.find(L"Память 80%") != wstring::npos &&
              n2 == L"Telegram Desktop" && n3 == L"ChatGPT" && n4 == L"Фоновое приложение",
          "SysTray tooltip parser cleans multiline, duplicate and blank labels");
    check(semanticGlyph(L"устройства bluetooth") == 0xe702 &&
              semanticGlyph(L"безопасность windows") == 0xea18 &&
              semanticGlyph(L"tg ws proxy") == 0xe774 &&
              isChevronGlyph(0xE971) && isChevronGlyph(0xE70E) && !isChevronGlyph(L'A') &&
              isOverflowClass(L"TopLevelWindowForOverflowXamlIsland") &&
              isOverflowClass(L"NotifyIconOverflowWindow") && !isOverflowClass(L"Shell_TrayWnd"),
          "SysTray semantic glyphs, chevron glyph check, and Win10/Win11 overflow class matching");
    RECT mon{0, 0, 1920, 1080};
    POINT pRight = clampPopupPos(1900, 1032, 292, 240, mon, 8);
    POINT pLeft = clampPopupPos(20, 1032, 292, 240, mon, 8);
    POINT pMid = clampPopupPos(960, 1000, 292, 240, mon, 8);
    check(pRight.x == 1920 - 292 - 8 && pRight.y == 1032 - 240 - 8 && pLeft.x == 8 &&
              pMid.x == 960 - 146 && pMid.y == 1000 - 240 - 8,
          "SysTray popup anchoring clamps cleanly to monitor bounds");

    // Live passive UIA8 scan on Windows 11 taskbar without changing Shell_TrayWnd visibility.
    HWND trayWnd = FindWindowW(L"Shell_TrayWnd", nullptr);
    bool trayVisBefore = trayWnd && IsWindowVisible(trayWnd);
    bool started = systray::engine.start(mainWnd);
    systray::engine.requestScan();
    bool scanned = until(3000, [] { return systray::engine.hasChevronFlag.load() || systray::engine.totalCount.load() > 0; });
    systray::receiveSnapshot();
    bool trayVisAfter = trayWnd && IsWindowVisible(trayWnd);
    int liveCount = int(systray::items.size());
    bool liveCh = systray::hasChevron;
    int liveProm = systray::engine.promotedItemCount.load();
    int liveOv = systray::engine.overflowItemCount.load();
    systray::engine.stop();
    systray::items.clear();
    logTest("live Win11 SysTray UIA scan: chevron=%d items=%d (promoted=%d overflow=%d) trayVis=%d->%d",
            int(liveCh), liveCount, liveProm, liveOv, int(trayVisBefore), int(trayVisAfter));
    check(started && (!trayWnd || (scanned && (liveCh || liveCount > 0))) && trayVisBefore == trayVisAfter,
          "live UIA8 SysTray scan detects chevron/items without unhiding Shell_TrayWnd");
}

vector<systray::TrayItem> sampleTrayItems() {
    using namespace systray;
    struct Spec { const wchar_t *name, *tip; bool promoted; wchar_t glyph; };
    const Spec specs[] = {
        {L"Teto Desk", L"Teto Desk · Активен", false, 0xe71d},
        {L"Steam", L"Steam · Друзья в сети", false, 0xe7fc},
        {L"Discord", L"Discord · Голосовой канал", false, 0xe8f2},
        {L"Telegram Desktop", L"Telegram Desktop", true, 0xe8bd},
        {L"Диспетчер задач", L"Диспетчер задач · ЦП 22% · Память 64%", false, 0xe9d9},
        {L"Riot Vanguard", L"Riot Vanguard · Активен", false, 0xea18},
        {L"Wallpaper Engine", L"Wallpaper Engine · 60 к/с", false, 0xe91b},
        {L"PowerToys", L"PowerToys v0.99.1", false, 0xe945},
        {L"TG WS Proxy", L"TG WS Proxy · Подключён", false, 0xe774},
        {L"Proxifier", L"Proxifier Standard Edition", false, 0xe774},
        {L"Безопасность Windows", L"Безопасность Windows · Угроз не найдено", false, 0xea18},
        {L"Устройства Bluetooth", L"Устройства Bluetooth", false, 0xe702},
    };
    TrayIconResolver res;
    res.refreshRegistryIfNeeded();
    res.refreshProcesses();
    vector<TrayItem> out;
    for (int i = 0; i < int(std::size(specs)); ++i) {
        TrayItem it;
        it.name = specs[i].name;
        it.tooltip = specs[i].tip;
        it.rawName = specs[i].name;
        it.key = fmt(L"sample:%d", i);
        it.promoted = specs[i].promoted;
        it.uiaIndex = i;
        it.glyph = specs[i].glyph;
        if (i == 0 && !exe.empty()) {
            it.icon = res.loadIcon(exe);
        }
        if (!it.icon) {
            wstring found = res.matchExe(it.name, it.rawName);
            if (!found.empty()) it.icon = res.loadIcon(found);
        }
        if (!it.icon) {
            wstring sn = TrayIconResolver::lowerCopy(it.name);
            for (auto *grp : {&pins, &openApps}) {
                for (auto &a : *grp) {
                    if (!a.icon || !a.icon->img) continue;
                    wstring ln = TrayIconResolver::lowerCopy(a.name);
                    if (!ln.empty() && (ln.find(sn) != wstring::npos || sn.find(ln) != wstring::npos)) {
                        it.icon = a.icon;
                        break;
                    }
                }
                if (it.icon) break;
            }
        }
        out.push_back(std::move(it));
    }
    return out;
}

void trayResources() {
    auto sample = sampleTrayItems();
    int fw = systray::FlyoutMetrics::width();
    int fh = systray::FlyoutMetrics::height(int(sample.size()));
    auto exercise = [&]() {
        Surface s(fw, fh);
        if (!s.bitmap) return false;
        Buttons b;
        {
            C c(s.bitmap.get(), 1.f, &b, 0, DOCK);
            systray::paintFlyout(c, sample, fw, fh, A_TRAY_ITEM + 1, false);
        }
        return b.detect(20.f, float(systray::FlyoutMetrics::HEADER_H + 14)) == A_TRAY_ITEM &&
               b.hits.size() >= sample.size() + 2;
    };
    bool ok = exercise();
    GuiCounts before;
    for (int i = 0; i < 12; ++i) {
        bool painted = exercise();
        ok = painted && before.same(GuiCounts{}) && ok;
    }
    GuiCounts after;
    logTest("SysTray flyout 12 cycles GDI %lu -> %lu USER %lu -> %lu", before.gdi, after.gdi, before.user, after.user);
    check(ok && before.same(after), "SysTray flyout surfaces release GDI/USER handles");
}

void dockPerformance() {
    auto &tile = tiles[DOCK];
    if (!tile.handle || tile.b.hits.size() < 5) return check(false, "Dock available for performance test");
    auto &hits = tile.b.hits;
    bool aligned = hits.size() == size_t(motion.rail.count);
    for (int i = 0; i < motion.rail.count; ++i) {
        auto &slot = motion.rail.slots[i];
        aligned &= tile.b.detect(dockWidth() * .5f + slot.x, heights[DOCK] - 36) == slot.action;
    }
    check(aligned, "all slot centres hit correct action");
    LPARAM points[100];
    for (int i = 0; i < 100; ++i) {
        auto &hit = hits[i % hits.size()];
        points[i] = MAKELPARAM(lroundf((hit.x + hit.w / 2) * tile.z), lroundf((hit.y + hit.h / 2) * tile.z));
    }
    motion.dockNeedsPaint = false;
    auto painted = tile.last;
    LARGE_INTEGER freq, start, stop;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    for (LPARAM pt : points) SendMessageW(tile.handle, WM_MOUSEMOVE, 0, pt);
    QueryPerformanceCounter(&stop);
    double ms = (stop.QuadPart - start.QuadPart) * 1000.0 / freq.QuadPart;
    logTest("100 WM_MOUSEMOVE %.6f ms slots=%d", ms, int(hits.size()));
    check(ms < 2.0 && motion.dockNeedsPaint && tile.last == painted && tile.b.hot >= 0,
          "100 mouse moves < 2 ms and no synchronous repaint");
    SendMessageW(tile.handle, WM_MOUSELEAVE, 0, 0);
    pump(120);
    check(tile.last > painted, "deferred Dock frame submitted");
}

// A second, test-only process gives us actual WinEvents and a private, silent
// render session. Never activate, close or change the volume of user applications.
constexpr auto fixtureClass = L"QATeto.DockFixture";
constexpr UINT fixtureLevel = WM_APP + 71, fixtureTime = WM_APP + 72;
Ticks fixtureShown = 0;
ISimpleAudioVolume *fixtureVolume = nullptr;
LRESULT CALLBACK fixtureProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == fixtureTime) return LRESULT(fixtureShown);
    if (m == fixtureLevel) {
        float level = 0;
        if (fixtureVolume && SUCCEEDED(fixtureVolume->GetMasterVolume(&level))) return lroundf(level * 100);
        return -1;
    }
    if (m == WM_CLOSE) {
        DestroyWindow(h);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int fixtureMain() {
    auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        Ref<IMMDeviceEnumerator> devices;
        Ref<IMMDevice> device;
        Ref<IAudioClient> client;
        Ref<ISimpleAudioVolume> volume;
        WAVEFORMATEX *format = nullptr;
        GUID id{};
        if (SUCCEEDED(CoCreateGuid(&id)) &&
            SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                        __uuidof(IMMDeviceEnumerator), devices.out())) &&
            SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, device.put())) &&
            SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, client.out())) &&
            SUCCEEDED(client->GetMixFormat(&format)) &&
            SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_NOPERSIST,
                                         1000000, 0, format, &id)) &&
            SUCCEEDED(client->GetService(__uuidof(ISimpleAudioVolume), volume.out())) &&
            SUCCEEDED(volume->SetMasterVolume(.50f, nullptr))) fixtureVolume = volume.v;
        CoTaskMemFree(format);
        addClass(fixtureClass, fixtureProc);
        HWND windows[2]{};
        fixtureShown = now();
        for (int j = 0; j < 2; ++j) {
            windows[j] = CreateWindowExW(WS_EX_APPWINDOW, fixtureClass, j ? L"QA B" : L"QA A",
                                         WS_OVERLAPPEDWINDOW, -28000, -28000, 180, 80,
                                         nullptr, nullptr, inst, nullptr);
            ShowWindow(windows[j], SW_SHOWNOACTIVATE);
        }
        Ticks end = now() + 18000;
        while (!closing && (IsWindow(windows[0]) || IsWindow(windows[1])) && now() < end) pump(16);
        for (auto h : windows) if (IsWindow(h)) DestroyWindow(h);
        fixtureVolume = nullptr;
    }
    if (SUCCEEDED(hr)) CoUninitialize();
    return 0;
}

bool dropFixtureLink(HWND dock, const wstring &file) {
    Ref<IShellLinkW> link;
    Ref<IPersistFile> persist;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, link.out())) ||
        FAILED(link->SetPath(exe.c_str())) || FAILED(link->QueryInterface(IID_IPersistFile, persist.out())) ||
        FAILED(persist->Save(file.c_str(), TRUE))) return false;
    auto mem = GlobalAlloc(GHND, sizeof(DROPFILES) + (file.size() + 2) * sizeof(wchar_t));
    if (!mem) return false;
    auto *drop = static_cast<DROPFILES *>(GlobalLock(mem));
    if (!drop) {
        GlobalFree(mem);
        return false;
    }
    drop->pFiles = sizeof(DROPFILES);
    drop->fWide = TRUE;
    memcpy(drop + 1, file.c_str(), file.size() * sizeof(wchar_t));
    GlobalUnlock(mem);
    SendMessageW(dock, WM_DROPFILES, WPARAM(mem), 0);
    return true;
}

void dockGestures(const DockApp &pin, DWORD pid) {
    auto &dock = tiles[DOCK];
    auto &tracker = taskbar::tracker;
    until(1500, [] { return motion.rail.elapsed >= DockLayout::DURATION && !motion.dockNeedsPaint; });
    auto *slot = motion.rail.find(pin.key);
    if (!slot || !dock.handle) return check(false, "test app visible in Dock");
    float x = dockWidth() * .5f + slot->x, y = heights[DOCK] - 36.f;
    int id = dock.b.detect(x, y);
    if (id != A_PIN + pin.pin) return check(false, "test pin hit target");
    POINT pt{LONG(lroundf(x * dock.z)), LONG(lroundf(y * dock.z))};
    LPARAM local = MAKELPARAM(pt.x, pt.y);
    unsigned before = tracker.testLaunches;
    SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_SHIFT | MK_LBUTTON, local);
    SendMessageW(dock.handle, WM_LBUTTONUP, MK_SHIFT, local);
    check(tracker.testLaunches == before + 1 && tracker.testLaunchPath == pin.path, "Shift+click launches pin");
    SendMessageW(dock.handle, WM_MBUTTONUP, 0, local);
    check(tracker.testLaunches == before + 2 && tracker.testLaunchPath == pin.path, "middle click launches pin");

    // Only the QA thread's keyboard queue changes. No global input is sent.
    BYTE original[256]{}, keys[256]{};
    tracker.testAudioPid = pid;
    if (ClientToScreen(dock.handle, &pt) && GetKeyboardState(original)) {
        memcpy(keys, original, sizeof(keys));
        keys[VK_MENU] |= 0x80;
        if (SetKeyboardState(keys)) {
            SendMessageW(dock.handle, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(pt.x, pt.y));
            SetKeyboardState(original);
        }
    }
    tracker.testAudioPid = 0;
    // Dock window must NEVER move when dragging empty space or Shift+dragging off-button
    int dockOrigX = dock.x, dockOrigY = dock.y, px = p.px[DOCK], py = p.py[DOCK];
    SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(4, 4));
    origin.x -= 40;
    origin.y -= 40;
    SendMessageW(dock.handle, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(44, 44));
    SendMessageW(dock.handle, WM_LBUTTONUP, 0, MAKELPARAM(44, 44));
    SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_SHIFT | MK_LBUTTON, local);
    origin.x -= 24;
    SendMessageW(dock.handle, WM_MOUSEMOVE, MK_SHIFT | MK_LBUTTON, MAKELPARAM(4, 4));
    SendMessageW(dock.handle, WM_LBUTTONUP, MK_SHIFT, MAKELPARAM(4, 4));
    check(dock.x == dockOrigX && dock.y == dockOrigY && p.px[DOCK] == px && p.py[DOCK] == py &&
              tracker.testLaunches == before + 2,
          "Dock window stays locked at bottom edge and ignores drag");

    // In-Dock horizontal drag on a pinned icon repaints LIVE during drag (no frozen canvas!) and reorders smoothly
    if (pins.size() >= 2) {
        auto origPinsOrder = p.pins;
        int sl0 = motion.rail.index(A_PIN);
        int sl1 = motion.rail.index(A_PIN + 1);
        if (sl0 >= 0 && sl1 >= 0) {
            wstring firstKey = pins[0].key, secondKey = pins[1].key;
            float x0 = dockWidth() * .5f + motion.rail.slots[sl0].x;
            float x1 = dockWidth() * .5f + motion.rail.slots[sl1].x;
            LPARAM lp0 = MAKELPARAM(lroundf(x0 * dock.z), lroundf(y * dock.z));
            LPARAM lpMid = MAKELPARAM(lroundf(((x0 + x1) * .5f) * dock.z), lroundf(y * dock.z));
            LPARAM lp1 = MAKELPARAM(lroundf(x1 * dock.z), lroundf(y * dock.z));
            auto hashSurface = [&](const Surface &s) -> uint64_t {
                if (!s.data || s.w <= 0 || s.h <= 0) return 0;
                uint64_t h = 14695981039346656037ull;
                size_t total = size_t(s.w) * size_t(s.h) * 4;
                for (size_t i = 0; i < total; i += 17) h = (h ^ s.data[i]) * 1099511628211ull;
                return h;
            };
            repaint(DOCK);
            uint64_t hashBefore = hashSurface(dock.s);
            Ticks lastBefore = dock.last;
            Sleep(18);
            SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_LBUTTON, lp0);
            SendMessageW(dock.handle, WM_MOUSEMOVE, MK_LBUTTON, lpMid);
            bool draggingHooked = (dragging == dock.handle) && motion.dockReordering;
            // Drive live 60fps animation frames WHILE mouse capture is held (regression test for frozen-drag bug!)
            for (int f = 0; f < 4; ++f) {
                Sleep(16);
                motion.step(load.cpu, load.mem, load.ours, load.priv, sound.level, false, paused, song.playing);
                tick();
            }
            Ticks lastMid = dock.last;
            uint64_t hashMid = hashSurface(dock.s);
            SendMessageW(dock.handle, WM_MOUSEMOVE, MK_LBUTTON, lp1);
            Sleep(16);
            motion.step(load.cpu, load.mem, load.ours, load.priv, sound.level, false, paused, song.playing);
            tick();
            bool activeMidDrag = draggingHooked && motion.dockReordering &&
                                 motion.dockDragFromSlot == sl0 && motion.dockDragToSlot == sl1 &&
                                 lastMid > lastBefore && hashMid != hashBefore;
            check(activeMidDrag, "Dock live-repaints surface pixels at 60fps while dragging == DOCK handle");
            SendMessageW(dock.handle, WM_LBUTTONUP, 0, lp1);
            bool dropSettleActive = motion.dockDropping();
            bool reordered = activeMidDrag && !motion.dockReordering && dropSettleActive && pins.size() >= 2 &&
                             pins[0].key == secondKey && pins[1].key == firstKey &&
                             tracker.testLaunches == before + 2;
            check(reordered, "horizontal drag on pinned app reorders pins with smooth drop-settle without launching");
            // Restore original order cleanly
            p.pins = origPinsOrder;
            getPins();
            until(2000, [&]() { return !pins.empty() && pins[0].key == firstKey; });
        }
    }
    motion.dockNeedsPaint = true;
}

void liveDockCheck() {
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION proc{};
    wstring line = L"\"" + exe + L"\" --dock-fixture";
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &proc))
        return check(false, "create isolated Dock fixture");
    auto findApp = [&]() -> const DockApp * {
        for (auto *group : {&openApps, &pins})
            for (auto &a : *group)
                if (!a.windows.empty() && a.windows[0].pid == proc.dwProcessId) return &a;
        return nullptr;
    };
    auto count = [&]() -> int { return findApp() ? int(findApp()->windows.size()) : 0; };
    auto start = now();
    until(4000, [&]() { return count() == 2; });
    check(count() == 2, "two live windows form a single group");
    if (count() == 2) {
        DockApp app = *findApp();
        auto &w = app.windows[0];
        check(w.valid() && app.icon && app.icon->img && app.icon->dots, "real and dot-matrix icons");
        Ticks detected = now();
        DWORD_PTR shown = 0;
        if (w.valid()) SendMessageTimeoutW(w.handle, fixtureTime, 0, 0, SMTO_ABORTIFHUNG, 300, &shown);
        logTest("fixture visible after %llu ms incl. process startup, WinEvent open %llu ms",
                detected - start, detected - shown);
        check(shown && detected - shown < 300, "new live group in < 300 ms");
        auto level = [&]() {
            DWORD_PTR result = 0;
            return w.valid() && SendMessageTimeoutW(w.handle, fixtureLevel, 0, 0, SMTO_ABORTIFHUNG, 300, &result)
                       ? int(result) : -1;
        };
        check(level() == 50, "private audio session at 50 percent");
        wchar_t directory[4096]{};
        GetFullPathNameW(qa.c_str(), 4096, directory, nullptr);
        auto link = wstring(directory) + fmt(L"dock-%lu-%llu.lnk", proc.dwProcessId, now());
        auto &dock = tiles[DOCK];
        bool linked = dropFixtureLink(dock.handle, link);
        until(3000, [&]() { return findApp() && findApp()->pin >= 0; });
        auto duplicates = std::count_if(openApps.begin(), openApps.end(), [&](auto &a) { return a.key == app.key; });
        bool pinned = linked && count() == 2 && findApp()->pin >= 0 && duplicates == 0;
        check(pinned, "WM_DROPFILES resolves .lnk, no duplicate open group");
        if (pinned) {
            DockApp pin = *findApp();
            dockGestures(pin, proc.dwProcessId);
            until(2000, [&]() { return motion.volumeKey == app.key && motion.volumePercent == 53; });
            check(level() == 53 && motion.volumePercent == 53 && motion.volumeKey == app.key &&
                  motion.volumeTime > 0, "Alt+wheel per-app volume 50 -> 53 and feedback");
            dockCommand(pin, DockVerb::Unpin);
            until(3000, [&]() { return findApp() && findApp()->pin < 0; });
            check(count() == 2 && findApp()->pin < 0, "unpin keeps running group");

            // Test dragging an unpinned running app:
            // 1) Open-to-open reorder (when another open app is visible)
            // 2) Cross-zone open-to-pinned drag (drops into pinned zone with "Закрепить · " pill)
            until(1500, [] { return motion.rail.elapsed >= DockLayout::DURATION && !motion.dockNeedsPaint; });
            repaint(DOCK);
            auto *openSlot = motion.rail.find(app.key);
            int openIdx = openSlot ? motion.rail.index(openSlot->action) : -1;
            float dy = heights[DOCK] - 36.f;
            if (openIdx >= 0) {
                // Find another visible open slot for open-to-open drag test
                int otherOpenIdx = -1;
                for (int i = 0; i < motion.rail.count; ++i) {
                    int a = motion.rail.slots[i].action;
                    if (i != openIdx && a >= A_RUN && a < A_RUN + int(openApps.size())) {
                        otherOpenIdx = i;
                        break;
                    }
                }
                if (otherOpenIdx >= 0) {
                    wstring otherKey = motion.rail.slots[otherOpenIdx].key;
                    float ox0 = dockWidth() * .5f + motion.rail.slots[openIdx].x;
                    float ox1 = dockWidth() * .5f + motion.rail.slots[otherOpenIdx].x;
                    LPARAM olp0 = MAKELPARAM(lroundf(ox0 * dock.z), lroundf(dy * dock.z));
                    LPARAM olp1 = MAKELPARAM(lroundf(ox1 * dock.z), lroundf(dy * dock.z));
                    SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_LBUTTON, olp0);
                    SendMessageW(dock.handle, WM_MOUSEMOVE, MK_LBUTTON, olp1);
                    bool openDragOk = motion.dockReordering && !motion.dockDragPinAction &&
                                      motion.dockDragToSlot == otherOpenIdx;
                    SendMessageW(dock.handle, WM_LBUTTONUP, 0, olp1);
                    int newOpenIdx = motion.rail.find(app.key) ? motion.rail.index(motion.rail.find(app.key)->action) : -1;
                    check(openDragOk && newOpenIdx == otherOpenIdx, "horizontal drag reorders open/running apps in Dock");
                    openAppOrder.clear();
                    layoutDock();
                    until(1000, [] { return motion.rail.elapsed >= DockLayout::DURATION; });
                    repaint(DOCK);
                    openSlot = motion.rail.find(app.key);
                    openIdx = openSlot ? motion.rail.index(openSlot->action) : -1;
                }
                // Cross-zone drag: drag unpinned running app left into pinned zone to pin at exact slot
                int pinSlotTarget = motion.rail.index(A_PIN);
                if (openIdx >= 0 && pinSlotTarget >= 0 && p.pins.size() < MAX_PINS && !app.path.empty()) {
                    float rx0 = dockWidth() * .5f + motion.rail.slots[openIdx].x;
                    float rx1 = dockWidth() * .5f + motion.rail.slots[pinSlotTarget].x;
                    LPARAM rlp0 = MAKELPARAM(lroundf(rx0 * dock.z), lroundf(dy * dock.z));
                    LPARAM rlp1 = MAKELPARAM(lroundf(rx1 * dock.z), lroundf(dy * dock.z));
                    SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_LBUTTON, rlp0);
                    SendMessageW(dock.handle, WM_MOUSEMOVE, MK_LBUTTON, rlp1);
                    bool pinDragOk = motion.dockReordering && motion.dockDragPinAction &&
                                     motion.dockDragToSlot == pinSlotTarget &&
                                     motion.dockDragTip.find(L"Закрепить") == 0;
                    SendMessageW(dock.handle, WM_LBUTTONUP, 0, rlp1);
                    bool pinnedByDrag = pinDragOk && !pins.empty() && pins[0].key == app.key &&
                                        !p.pins.empty() && !_wcsicmp(p.pins[0].c_str(), app.path.c_str());
                    check(pinnedByDrag, "dragging open app into pinned zone pins it at the exact drop index");
                    if (pinnedByDrag) {
                        DockApp repinned = pins[0];
                        dockCommand(repinned, DockVerb::Unpin);
                        until(3000, [&]() { return findApp() && findApp()->pin < 0; });
                    }
                }
            }
        }
        if (linked) DeleteFileW(link.c_str());
        // Time from a known live shell change, independently of process startup.
        Ticks closeAt = now();
        dockCommand(app, DockVerb::Close, 1);
        until(2000, [&]() { return count() == 1; });
        auto latency = now() - closeAt;
        logTest("WinEvent close to new snapshot %llu ms", latency);
        check(count() == 1 && latency < 300, "live window update < 300 ms");
        // Only interact with the off-screen test process. Drive the real hit
        // target after the group shrinks from two windows to a single one.
        if (count() == 1) {
            const auto one = findApp()->windows.front();
            auto denied = [](HWND, int) -> BOOL { SetLastError(ERROR_ACCESS_DENIED); return FALSE; };
            const auto toggle = [&](taskbar::WindowStateRequest req, bool minimized) {
                return one.ownerPid == proc.dwProcessId && taskbar::requestWindowState(one, req, denied) &&
                       until(1600, [&] { return one.valid() && bool(IsIconic(one.handle)) == minimized; });
            };
            using taskbar::WindowStateRequest;
            check(toggle(WindowStateRequest::Minimize, true) && toggle(WindowStateRequest::Restore, false),
                  "system menu fallback minimizes and restores a live fixture");
            bool minimized = toggle(WindowStateRequest::Minimize, true);
            until(1200, [] { return motion.rail.elapsed >= DockLayout::DURATION && !motion.dockNeedsPaint; });
            repaint(DOCK);
            const auto *slot = motion.rail.find(app.key);
            bool restored = false;
            if (minimized && slot && one.valid() && IsIconic(one.handle)) {
                const int x = lroundf((dockWidth() * .5f + slot->x) * dock.z);
                const int y = lroundf((heights[DOCK] - 36.f) * dock.z);
                const auto *hit = dockApp(dock.b.detect(x / dock.z, y / dock.z));
                if (hit && hit->windows.size() == 1 && hit->windows.front().handle == one.handle &&
                    hit->windows.front().ownerPid == proc.dwProcessId) {
                    unsigned launches = taskbar::tracker.testLaunches;
                    SendMessageW(dock.handle, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
                    SendMessageW(dock.handle, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
                    restored = until(1600, [&] { return one.valid() && !IsIconic(one.handle); }) &&
                               taskbar::tracker.testLaunches == launches;
                }
            }
            check(restored, "dock click restores a minimized live fixture without relaunching it");
        }
        dockCommand(app, DockVerb::Close, 0);
        check(until(2500, [&]() { return !count(); }), "last window leaves Dock");
    }
    // Only touch windows owned by this particular child, even on a failed assertion.
    if (WaitForSingleObject(proc.hProcess, 0) == WAIT_TIMEOUT) {
        PostThreadMessageW(proc.dwThreadId, WM_QUIT, 0, 0);
        check(WaitForSingleObject(proc.hProcess, 2000) == WAIT_OBJECT_0, "fixture shutdown");
    }
    CloseHandle(proc.hThread);
    CloseHandle(proc.hProcess);
}

void logPerf(const char *label, int ms) {
    FILETIME a, b, c, d;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &c, &d);
    auto sum = [](FILETIME a) { return (ULONGLONG(a.dwHighDateTime) << 32) + a.dwLowDateTime; };
    Ticks s = now(), before = sum(c) + sum(d);
    pump(ms);
    GetProcessTimes(GetCurrentProcess(), &a, &b, &c, &d);
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    load.read();
    logTest("%s WS %.1f private %.1f MB total CPU %.3f%% kernel+user %.4f s over %llu ms, GDI %lu USER %lu "
            "audio %d, smtc %d, has session %d covered %d",
            label, load.ours, load.priv,
            (sum(c) + sum(d) - before) * 1.e-4 / (now() - s) * 100 / info.dwNumberOfProcessors,
            (sum(c) + sum(d) - before) * .0000001, now() - s, GetGuiResources(GetCurrentProcess(), 0),
            GetGuiResources(GetCurrentProcess(), 1), bool(sound.cap), bool(mediaOk), song.connected,
            deskCovered);
    logTest("metadata: nonempty %d, art %d, duration %d, GDI total %d", !song.title.empty(), bool(cover),
            song.duration > 0, int(GetGuiResources(GetCurrentProcess(), 0)));
}
Playing sampleTrack() {
    Playing p;
    p.connected = p.canSeek = true;
    p.duration = 240;
    p.position = 106;
    p.sample = now();
    trackMetadata(p, L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify", L"Лунный свет", L"朝の音");
    return p;
}

// Isolate every scenario, including live widget tests, from the user's library.
struct MusicFixture {
    wstring root;
    bool created = false;
    MusicFixture() {
        root = qa + fmt(L"music-%lu-%llu", GetCurrentProcessId(), now());
        created = CreateDirectoryW(root.c_str(), nullptr) != FALSE;
        if (created) music::start(root);
    }
    ~MusicFixture() {
        if (!created) return;
        music::stop();
        for (auto file : {L"favorites.tsv", L"bookmarks.tsv", L"spotify.ini", L"fake.ini", L"playlist.m3u"})
            DeleteFileW((root + L"\\" + file).c_str());
        RemoveDirectoryW(root.c_str());
    }
};
bool flushMusic() {
    auto barrier = std::make_shared<std::atomic<bool>>(false);
    music::files.post([barrier] { *barrier = true; });
    Ticks end = now() + 3000;
    while (!*barrier && now() < end) Sleep(5);
    music::completions.drain();
    return *barrier && !music::ui.saveError && !music::ui.marksError;
}

namespace fakeSpotify {
const wstring id = L"2up3OPMp9Tb4dAKM2erWXQ", other = L"7a3LWj5xSFhFRYmztS8wgK";
int reads, writes;
bool switchId, fail;
wstring verb, target;
spotify::Reply reply(const wstring &method, const wstring &path, const wstring &token, const string &body) {
    if (fail) return {};
    if (method == L"POST" && path == L"/api/token" && token.empty() &&
        body.find("refresh_token=test%2B%2F%3D") != string::npos)
        return {200, R"({"access_token":"mock","expires_in":3600,"refresh_token":"rotated"})"};
    if (token != L"mock") return {401};
    if (method == L"GET" && path == L"/v1/me/player/currently-playing") {
        ++reads;
        auto key = utf8(switchId && reads > 1 ? other : id);
        return {200, R"({"currently_playing_type":"track","item":{"album":{"id":"wrong"},"id":")" + key +
                     R"(","uri":"spotify:track:)" + key +
                     R"(","type":"track","is_local":false,"name":"Лунный свет","duration_ms":240000,)"
                     R"("artists":[{"id":"also-wrong","name":"朝の音"}]}})"};
    }
    ++writes;
    verb = method;
    target = path;
    return {200};
}
void test(const wstring &dir) {
    spotify::Config cfg, recovered;
    auto file = dir + L"\\fake.ini";
    string bytes;
    check(cfg.load(file) && cfg.save(L"0123456789abcdef0123456789abcdef", L"test+/=") &&
          music::readFile(file, bytes) && bytes.find("test+/=") == string::npos &&
          recovered.load(file) && recovered.refresh == L"test+/=" && spotify::unprotect(L"bad").empty(),
          "DPAPI current-user round trip without plaintext tokens");
    auto t = snapshot(sampleTrack());
    auto yes = [] { return true; };
    auto no = [] { return false; };
    auto r = spotify::sync(t, true, cfg, reply, yes, yes);
    check(r.id == id && reads == 2 && writes == 1 && verb == L"PUT" &&
          target == L"/v1/me/library?uris=spotify%3Atrack%3A" + id && recovered.load(file) &&
          recovered.refresh == L"rotated", "Spotify PKCE rotation, confirmed item ID and PUT (mock)");
    t.trackId = id;
    cfg.legacy = true;
    r = spotify::sync(t, false, cfg, reply, yes, yes);
    check(r.id == id && writes == 2 && verb == L"DELETE" && target == L"/v1/me/tracks?ids=" + id,
          "Spotify confirmed ID and legacy DELETE (mock)");
    writes = reads = 0;
    t.trackId.clear();
    switchId = true;
    bool safe = spotify::sync(t, true, cfg, reply, yes, yes).id.empty() && reads == 2;
    switchId = false;
    t.trackId = other;
    safe &= spotify::sync(t, false, cfg, reply, yes, yes).id.empty();
    t.trackId.clear();
    safe &= spotify::sync(t, true, cfg, reply, yes, no).id.empty();
    safe &= spotify::sync(t, false, cfg, reply, no, yes).id.empty();
    auto wrong = t;
    wrong.duration += 12;
    safe &= spotify::sync(wrong, true, cfg, reply, yes, yes).id.empty();
    wrong = t;
    wrong.key = trackKey(L"Другой", wrong.title);
    safe &= spotify::sync(wrong, true, cfg, reply, yes, yes).id.empty();
    wrong = t;
    wrong.sourceAumid = L"browser.exe";
    int before = reads;
    safe &= spotify::sync(wrong, true, cfg, reply, yes, yes).id.empty() && reads == before;
    fail = true;
    safe &= spotify::sync(t, true, cfg, reply, yes, yes).id.empty();
    check(safe && writes == 0, "Spotify skips changed ID/session/source, mismatches and network errors");
}
} // namespace fakeSpotify

void musicLogic() {
    auto &local = music::ui;
    if (!local.ready) return check(false, "music fixture ready");
    Playing empty;
    bool blocked = !music::toggleLike(empty);
    empty.connected = true;
    trackMetadata(empty, L"Vendor.Media_123!Music", L"  \t", L"Автор");
    check(blocked && !empty.hasTrackMeta && empty.title.empty() && !music::toggleLike(empty) &&
          !music::toggleMark(empty) && local.index.recent.empty() && empty.source == L"Music" &&
          empty.sourceAumid == L"Vendor.Media_123!Music", "empty session and blank title never create a favorite");
    auto original = sampleTrack();
    original.trackId = fakeSpotify::id;
    auto playing = original;
    const auto snap = snapshot(playing);
    check(music::toggleLike(playing) && music::toggleMark(playing) &&
          music::toggleMark(playing, 40), "like and two bookmarks queued");
    trackMetadata(playing, L"another.exe", L"Другая запись", L"Другой");
    check(!sameTrack(snap, playing) && snap.title == original.title &&
          !local.index.liked(playing) && local.index.liked(original),
          "click snapshot survives instant track switch");
    music::Archive loaded;
    string bytes;
    bool ok = flushMusic() && loaded.load(local.root) && loaded.index.favorites.count(snap.key) == 1;
    if (ok) {
        auto &f = loaded.index.favorites.at(snap.key);
        ok = f.timestamp > 0 && f.track.title == snap.title && f.track.artist == snap.artist &&
             f.track.sourceAumid == snap.sourceAumid && f.track.trackId == snap.trackId &&
             loaded.index.marks(snap.key) == vector<int>{40, 106} &&
             music::readFile(loaded.favorites, bytes) &&
             bytes.find(utf8(L"\tЛунный свет\t朝の音\t" + snap.sourceAumid + L"\t" + snap.trackId)) != string::npos;
    }
    check(ok, "UTF-8 favorites.tsv and bookmarks.tsv round trip on file worker");
    auto file = local.root + L"\\playlist.m3u";
    music::exportPlaylist(file);
    check(flushMusic() && music::readFile(file, bytes) && bytes.find("#EXTM3U") == 0 &&
          bytes.find(utf8(L"spotify:track:" + snap.trackId)) != string::npos, "M3U verified URI export");
    auto variant = original;
    trackMetadata(variant, L"Player.exe", L" ЛУННЫЙ   СВЕТ ", L"朝の音");
    check(local.index.liked(variant) && music::toggleLike(variant) &&
          music::toggleMark(variant) && flushMusic() && loaded.load(local.root) &&
          loaded.index.favorites.empty() && loaded.index.marks(snap.key) == vector<int>{40},
          "repeat like toggles off across players, bookmark removal persisted");
    check(music::toggleLike(original) && music::toggleLike(original) && flushMusic() &&
          loaded.load(local.root) && loaded.index.favorites.empty(), "rapid like/unlike keeps final disk order");
    LL pos = 0;
    SeekRequest seek{snap, 106};
    auto allowed = [&](const Playing &live) {
        return seekAllowed(seek, live, 5000000, 2405000000LL, 5000000, 2405000000LL, pos);
    };
    auto stale = original;
    stale.sourceAumid = L"Other.exe";
    bool guarded = allowed(original) && pos == 1065000000 && !allowed(stale) && !allowed(playing);
    stale = original;
    stale.canSeek = false;
    guarded &= !allowed(stale);
    stale = original;
    stale.trackId = fakeSpotify::other;
    guarded &= !allowed(stale);
    seek.seconds = 245;
    guarded &= !allowed(original);
    seek.seconds = 106;
    ++seek.track.generation;
    check(guarded && !allowed(original), "seek guard checks source, ID, current track, range, controls and epoch");
    MotionEngine anim;
    anim.pulseLike();
    bool pulse = anim.likePulse == 1;
    anim.stepLike(.11f);
    pulse &= fabsf(anim.likePulse - 1.18f) < .0001f;
    anim.stepLike(.11f);
    check(pulse && anim.likePulse == 1, "like pulse 1 -> 1.18 -> 1 in 220 ms");
    // A reader without FILE_SHARE_DELETE prevents the final rename. The previous
    // complete archive must survive, and a later successful change clears the error.
    HANDLE reader = CreateFileW(loaded.favorites.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool lockedOut = reader != INVALID_HANDLE_VALUE && music::toggleLike(original) && !flushMusic() &&
                     local.saveError && local.index.liked(original) && loaded.load(local.root) &&
                     loaded.index.favorites.empty();
    if (reader != INVALID_HANDLE_VALUE) CloseHandle(reader);
    check(lockedOut && music::toggleLike(original) && flushMusic() && !local.saveError,
          "failed atomic TSV replacement preserves old file, next save recovers");
    fakeSpotify::test(local.root);
    music::configure(L"0123456789abcdef0123456789abcdef", L"offline-test");
    auto waitFor = [](auto predicate) {
        auto deadline = now() + 3000;
        do {
            music::completions.drain();
            if (predicate()) return true;
            Sleep(5);
        } while (now() < deadline);
        return false;
    };
    bool offline = waitFor([&] { return !local.busy && local.configured; }) &&
                   music::toggleLike(original) && flushMusic() &&
                   waitFor([&] { return local.status.find(L"только локально") != wstring::npos; });
    check(offline && local.index.liked(original) && loaded.load(local.root) &&
          loaded.index.liked(original), "offline Spotify worker leaves local favorite and reports failure");
    music::configure({}, {});
    check(waitFor([&] { return !local.busy && !local.configured; }) &&
          GetFileAttributesW((local.root + L"\\spotify.ini").c_str()) == INVALID_FILE_ATTRIBUTES,
          "Spotify disconnect removes synthetic credential");
    toastEnd = 0;
}

void previewMusic() {
    auto oldSong = song;
    auto oldIndex = std::move(music::ui.index);
    auto oldCover = std::move(cover);
    int tab = isTab;
    isTab = 0;
    song = sampleTrack();
    trackMetadata(song, song.sourceAumid, L"Лунный свет", L"Тихая орбита");
    song.playing = true;
    song.sample = now();
    auto &index = music::ui.index;
    index = {};
    for (int sec : {36, 78, 148, 208}) index.setMark(song.key, sec, true);
    Surface s(936 * 2, 496 * 2);
    bool hits = true;
    for (int liked : {0, 1}) {
        index.set({1, snapshot(song)}, liked != 0);
        Buttons b;
        b.hot = liked ? A_MARK + 148 : -1;
        C c(s.bitmap.get(), 2, &b, liked ? 1 : surfRaised, ISLAND);
        c.g.TranslateTransform(24 + 464 * liked, 0);
        island(c, 1, ISLAND_EXP_W);
        hits &= b.detect(340, 44) == A_LIKE && b.detect(380, 44) != A_LIKE &&
                b.detect(20 + 384 * 148 / 240.f, 108) == A_MARK + 148 &&
                b.detect(124, 108) == A_SEEK;
        c.g.TranslateTransform(52, 308);
        b.hits.clear();
        b.hot = -1;
        widget(c, MUSIC, true);
        hits &= b.detect(288, 40) == A_LIKE && b.detect(16 + 288 * 78 / 240.f, 92) == A_MARK + 78;
    }
    check(hits, "M2 heart, EQ and bookmark hit boxes");
    checkPng(s.bitmap.get(), qa + L"island-m2.png");
    Surface studio(DW, DH);
    int oldPage = page;
    page = 4;
    {
        C c(studio.bitmap.get(), 1, nullptr, ink);
        studioDraw(c);
    }
    checkPng(studio.bitmap.get(), qa + L"music-m2.png");
    page = oldPage;
    song = std::move(oldSong);
    cover = std::move(oldCover);
    index = std::move(oldIndex);
    isTab = tab;
}

void liveMusicCheck() {
    auto old = song;
    song = sampleTrack();
    song.canSeek = false; // No QA gesture may seek in the user's player.
    auto &is = tiles[ISLAND], &player = tiles[MUSIC];
    auto point = [](Tile &t, float x, float y) {
        return MAKELPARAM(lroundf(t.z * x), lroundf(t.z * y));
    };
    auto click = [&](Tile &t, float x, float y) {
        SendMessageW(t.handle, WM_LBUTTONDOWN, MK_LBUTTON, point(t, x, y));
        SendMessageW(t.handle, WM_LBUTTONUP, 0, point(t, x, y));
    };
    auto &index = music::ui.index;
    repaint(ISLAND);
    click(is, 340, 44);
    bool liked = index.liked(song);
    repaint(MUSIC);
    click(player, 288, 40);
    check(liked && !index.liked(song), "live heart click in Island and unlike in MUSIC");
    bool mark = is.b.detect(140, 108) == A_SEEK;
    if (mark) SendMessageW(is.handle, WM_RBUTTONUP, 0, point(is, 140, 108));
    repaint(ISLAND);
    float pos = 20 + 384 * 106 / 240.f;
    mark &= index.marks(song.key) == vector<int>{106} && is.b.detect(pos, 108) == A_MARK + 106;
    if (mark) {
        SendMessageW(is.handle, WM_MOUSEMOVE, 0, point(is, pos, 108));
        mark &= is.b.hot == A_MARK + 106;
        click(is, pos, 108);
        mark &= toastText == L"Перемотка недоступна для этого трека";
        SendMessageW(is.handle, WM_RBUTTONUP, 0, point(is, pos, 108));
    }
    check(mark && index.marks(song.key).empty() && flushMusic(),
          "live bookmark right-click, hover, disabled seek and removal");
    SendMessageW(is.handle, WM_LBUTTONDOWN, MK_LBUTTON, point(is, 340, 44));
    auto replacement = std::make_unique<Playing>(sampleTrack());
    trackMetadata(*replacement, L"Spotify.exe", L"Смена трека", L"Сигнал");
    receiveMedia(replacement.release());
    SendMessageW(is.handle, WM_LBUTTONUP, 0, point(is, 340, 44));
    check(index.favorites.empty(), "track change between press and release cancels heart click");
    trackMetadata(song, L"Spotify.exe", L"", L"");
    repaint(ISLAND);
    repaint(MUSIC);
    check(is.b.detect(340, 44) != A_LIKE && player.b.detect(288, 40) != A_LIKE,
          "empty player has no clickable heart");
    song = std::move(old);
    toastEnd = 0;
    repaint(ISLAND);
    repaint(MUSIC);
}

void musicResources() {
    auto old = song;
    song = sampleTrack();
    auto &index = music::ui.index;
    auto previous = std::move(index);
    index = {};
    index.set({1, snapshot(song)}, true);
    index.setMark(song.key, 60, true);
    int oldTab = isTab;
    isTab = 0;
    auto exercise = [] {
        Surface s(ISLAND_EXP_W, 280);
        Buttons b;
        b.hot = A_MARK + 60;
        C c(s.bitmap.get(), 1, &b, ink);
        island(c, 1, ISLAND_EXP_W);
        widget(c, MUSIC, true);
    };
    exercise();
    GuiCounts before;
    bool stable = true;
    for (int n = 0; n < 12; ++n) {
        exercise();
        stable &= before.same(GuiCounts{});
    }
    GuiCounts after;
    logTest("M2 12 cycles GDI %lu -> %lu USER %lu -> %lu", before.gdi, after.gdi, before.user, after.user);
    check(stable, "M2 music surfaces, hearts and bookmarks release GDI/USER");
    song = std::move(old);
    index = std::move(previous);
    isTab = oldTab;
}

void drawPreview() {
    bool prevInstant = motion.instant;
    motion.instant = true;
    layoutDock();
    auto oldSong = std::move(song);
    auto oldCover = std::move(cover);
    song = sampleTrack();
    trackMetadata(song, song.sourceAumid, L"Лунный свет", L"Тихая орбита");
    song.playing = true;
    load.read();
    hotkey = zenHotkey = true;
    for (page = 0; page <= 6; page++) {
        motion.snapPage(page);
        Surface s(DW, DH);
        {
            C c(s.bitmap.get(), 1, &studioButtons, ink);
            studioDraw(c);
        }
        checkPng(s.bitmap.get(), qa + L"p" + num(page) + L".png");
    }
    page = 0;
    // Fullscreen 3D visualizer stage previews (Torus + Borealis) with Familiar 2.0 bottom HUD
    {
        bool oldStageWall = stageWall;
        int oldMode = p.mode;
        stageWall = false;
        for (int m : {0, 1, 2, 4}) {
            p.mode = m;
            Surface s(1440, 810);
            {
                C c(s.bitmap.get(), 1, nullptr, bgSidebar, SHOW);
                stageDraw(c, 1, 2.f, 1440, 810, true);
            }
            checkPng(s.bitmap.get(), qa + L"stage_vis" + num(m) + L".png");
        }
        stageWall = oldStageWall;
        p.mode = oldMode;
    }
    for (int k : {2, 3}) {
        stageArt = artwork(k == 2 ? 1 : 2, 2048);
        Surface s(1440, 810);
        {
            C c(s.bitmap.get(), 1, nullptr, ink);
            stageDraw(c, k, 2, 1440, 810);
        }
        checkPng(s.bitmap.get(), qa + L"stage" + num(k) + L".png");
        stageArt.reset();
    }
    {
        int fw = widths[FACE], fh = heights[FACE];
        Surface s((fw + 12) * 3, (fh + 14) * 2);
        {
            C c(s.bitmap.get(), 1, nullptr, ink);
            for (int i = 0; i < 6; i++) {
                p.signal = i;
                p.tape = i % 2 == 0;
                auto state = c.g.Save();
                c.g.TranslateTransform(6 + (fw + 12) * (i % 3), 6 + (fh + 14) * (i / 3));
                widget(c, FACE, true);
                c.g.Restore(state);
            }
        }
        checkPng(s.bitmap.get(), qa + L"modes.png");
        p.signal = 0;
        p.tape = 1;
    }
    {
        int oldPage = page;
        Surface sd(DW, DH);
        page = 3;
        motion.snapPage(3);
        {
            C c(sd.bitmap.get(), 1, &studioButtons, ink, STUDIO);
            studioDraw(c);
        }
        checkPng(sd.bitmap.get(), qa + L"studio-dock-2.2.png");
        page = 6;
        motion.snapPage(6);
        {
            C c(sd.bitmap.get(), 1, &studioButtons, ink, STUDIO);
            studioDraw(c);
        }
        checkPng(sd.bitmap.get(), qa + L"studio-sys-2.2.png");
        page = oldPage;
        motion.snapPage(oldPage);
    }
    // Render Island 2.2 Live Lyrics (Tab 0) + Clipboard History (Tab 4) + System OSD preview
    {
        auto oldTab = isTab;
        auto oldPlaying = song.playing;
        auto oldClips = island2::state.clips;
        song.playing = true;
        island2::state.clearClips();
        island2::state.pushClipText(L"Плейлист для вечерней прогулки", L"15:32");
        island2::state.pushClipText(L"Тихая орбита — Лунный свет", L"15:33");
        island2::state.pushClipText(L"Добавить припев в избранное", L"15:34");
        Surface is2(900, 320);
        {
            C c(is2.bitmap.get(), 1.f, nullptr, ink, ISLAND);
            isTab = 0;
            {
                auto st = c.g.Save();
                c.g.TranslateTransform(16.f, 12.f);
                island(c, 1.f, ISLAND_EXP_W, true);
                c.g.Restore(st);
            }
            isTab = 4;
            {
                auto st = c.g.Save();
                c.g.TranslateTransform(460.f, 12.f);
                island(c, 1.f, ISLAND_EXP_W, true);
                c.g.Restore(st);
            }
        }
        checkPng(is2.bitmap.get(), qa + L"island-2.2.png");
        isTab = oldTab;
        song.playing = oldPlaying;
        island2::state.clips = std::move(oldClips);
    }
    // Render full-width docked Teto Bottom Bar preview (for maximized apps) + System Tray Flyout preview
    {
        layoutDock(nullptr, nullptr, true);
        Surface bs(1920, heights[DOCK]);
        {
            C c(bs.bitmap.get(), 1.f, nullptr, ink, DOCK);
            dock(c, 1920, heights[DOCK], true, true);
        }
        checkPng(bs.bitmap.get(), qa + L"dock-bar-2.2.png");

        auto sample = sampleTrayItems();
        int fw = systray::FlyoutMetrics::width();
        int fh = systray::FlyoutMetrics::height(int(sample.size()));
        int cw = 720, ch = fh + 116;
        Surface ts(cw, ch);
        {
            C c(ts.bitmap.get(), 1.f, nullptr, 0xff0d0e12, DOCK);
            // Draw right portion of Bottom Bar at bottom of preview canvas
            {
                auto st = c.g.Save();
                c.g.TranslateTransform(float(cw - 1920), float(ch - heights[DOCK]));
                bool prevVis = systray::flyout.visible;
                systray::flyout.visible = true;
                dock(c, 1920, heights[DOCK], true, true);
                systray::flyout.visible = prevVis;
                c.g.Restore(st);
            }
            // Anchor smoked-obsidian Teto Tray Flyout cleanly 10px above the actual Bottom Bar top edge
            float barTopInCanvas = float(ch - heights[DOCK]) + trayBarBtnTopY;
            float fx = clamp(float(cw - 1920) + trayBarBtnX - fw * .5f, 16.f, float(cw - fw - 16));
            float fy = barTopInCanvas - float(fh) - 10.f;
            {
                auto st = c.g.Save();
                c.g.TranslateTransform(fx, fy);
                systray::paintFlyout(c, sample, fw, fh, A_TRAY_ITEM + 4, false);
                c.g.Restore(st);
            }
        }
        checkPng(ts.bitmap.get(), qa + L"tray-flyout-2.2.2.png");
        checkPng(ts.bitmap.get(), qa + L"tray-flyout-2.3.0.png");

        // Mid-drag visual QA preview 1: Adaptive Full-Width Bottom Bar mid-drag
        if (motion.rail.count >= 6) {
            int dragFrom = 2;
            int dragTo = min(5, motion.rail.count - 2);
            while (dragTo > dragFrom && !dockApp(motion.rail.slots[dragTo].action)) --dragTo;
            if (dockApp(motion.rail.slots[dragFrom].action) && dragTo > dragFrom) {
                motion.instant = false;
                float midX = MotionEngine::lerp(motion.rail.slots[dragFrom].x, motion.rail.slots[dragTo].x, 0.78f);
                motion.beginDockReorder(dragFrom, dragFrom, dragTo, motion.rail.slots[dragFrom].x,
                                        dockLabel(motion.rail.slots[dragFrom].action));
                motion.updateDockReorder(midX, dragTo, false, dockLabel(motion.rail.slots[dragFrom].action));
                motion.qpcInit = true;
                QueryPerformanceFrequency(&motion.qpcFreq);
                for (int step = 0; step < 12; ++step) {
                    QueryPerformanceCounter(&motion.qpcLast);
                    motion.qpcLast.QuadPart -= motion.qpcFreq.QuadPart / 60;
                    motion.step(load.cpu, load.mem, load.ours, load.priv, sound.level, false, false, false);
                }
                motion.dockDragLiftT = 1.f;
                motion.dockDragTilt = 6.5f;
                motion.dockDragPulse = 1.2f;
                Surface bds(1920, heights[DOCK]);
                {
                    C c(bds.bitmap.get(), 1.f, nullptr, 0xff101116, DOCK);
                    dock(c, 1920, heights[DOCK], true, true);
                }
                checkPng(bds.bitmap.get(), qa + L"dock-bar-drag.png");
                motion.endDockReorder();
                motion.instant = true;
            }
        }
        layoutDock(nullptr, nullptr, false);

        // Mid-drag visual QA preview 2: Floating Dock mid-drag (with dot-matrix neighbors vs full-color lifted card)
        if (motion.rail.count >= 5) {
            int dragFrom = 2;
            int dragTo = min(4, motion.rail.count - 2);
            while (dragTo > dragFrom && !dockApp(motion.rail.slots[dragTo].action)) --dragTo;
            if (dockApp(motion.rail.slots[dragFrom].action) && dragTo > dragFrom) {
                int oldPixel = p.pixel;
                p.pixel = 1;
                motion.instant = false;
                float midX = MotionEngine::lerp(motion.rail.slots[dragFrom].x, motion.rail.slots[dragTo].x, 0.72f);
                motion.beginDockReorder(dragFrom, dragFrom, dragTo, motion.rail.slots[dragFrom].x,
                                        dockLabel(motion.rail.slots[dragFrom].action));
                motion.updateDockReorder(midX, dragTo, false, dockLabel(motion.rail.slots[dragFrom].action));
                motion.qpcInit = true;
                QueryPerformanceFrequency(&motion.qpcFreq);
                for (int step = 0; step < 12; ++step) {
                    QueryPerformanceCounter(&motion.qpcLast);
                    motion.qpcLast.QuadPart -= motion.qpcFreq.QuadPart / 60;
                    motion.step(load.cpu, load.mem, load.ours, load.priv, sound.level, false, false, false);
                }
                motion.dockDragLiftT = 1.f;
                motion.dockDragTilt = -5.8f;
                motion.dockDragPulse = 1.4f;
                Surface fds(dockWidth(), heights[DOCK]);
                {
                    C c(fds.bitmap.get(), 1.f, nullptr, 0xff101116, DOCK);
                    dock(c, fds.w, fds.h, true, false);
                }
                checkPng(fds.bitmap.get(), qa + L"dock-float-drag.png");
                motion.endDockReorder();
                p.pixel = oldPixel;
                motion.instant = true;
            }
        }
    }
    for (int j : {0, 1}) {
        Surface s(1920, 1080);
        int oldW = sw, oldH = sh;
        auto oldArea = area;
        float oldDS = ds;
        ds = 1.2f;
        sw = 1920;
        sh = 1080;
        area = {0, 0, 1920, 1080};
        layoutDock();
        const auto &rail = motion.rail;
        bool complete = rail.width == rail.to && rail.count > 4;
        for (int i = 0; i < rail.count; ++i)
            complete &= rail.slots[i].opacity == 1 && rail.slots[i].x == rail.slots[i].to;
        check(complete, "static Dock shows all slots at final positions");
        p.desk = 1;
        expanded = bool(j);
        motion.snapIsland(expanded);
        float oldWave = motion.waveAmp;
        bool oldPlaying = song.playing;
        if (j == 1) {
            motion.waveAmp = 1.f;
            song.playing = true;
        }
        {
            C c(s.bitmap.get(), 1, nullptr, ink);
            auto bg = artwork(0, 2000);
            c.img(bg.get(), 0, 0, sw, sh);
            ambient(c, p.effect, 0, 0, sw, sh, phase(), true);
            for (int i = 0; i < WALL; i++) {
                if (!isEnabled(i)) continue;
                auto &t = tiles[i];
                place(i, t);
                auto st = c.g.Save();
                c.g.TranslateTransform(t.x, t.y);
                c.g.ScaleTransform(t.z, t.z);
                paintContents(c, i, true);
                c.g.Restore(st);
            }
        }
        checkPng(s.bitmap.get(), qa + L"desk" + num(j) + L".png");
        song.playing = oldPlaying;
        motion.waveAmp = oldWave;
        sw = oldW;
        sh = oldH;
        area = oldArea;
        ds = oldDS;
        layoutDock();
        expanded = false;
        motion.snapIsland(false);
    }
    {
        int oldPixel = p.pixel;
        Surface strip(dockWidth(), 2 * heights[DOCK]);
        {
            C c(strip.bitmap.get(), 1, nullptr, ink, DOCK);
            p.pixel = 1;
            dock(c, strip.w, heights[DOCK], true);
            c.g.TranslateTransform(0.f, float(heights[DOCK]));
            p.pixel = 0;
            motion.showVolume(motion.rail.slots[2].key, 53);
            dock(c, strip.w, heights[DOCK], true);
            motion.volumeKey.clear();
            motion.volumeTime = 0;
        }
        p.pixel = oldPixel;
        checkPng(strip.bitmap.get(), qa + L"dock-m1.png");
    }
    previewMusic();
    {
        // Visual QA render: Smoked-Obsidian Hover Window Switcher HUD (`win-peek-2.3.1.png`)
        DockApp sampleApp;
        sampleApp.name = L"Google Chrome";
        sampleApp.key = L"chrome.exe";
        sampleApp.path = L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe";
        sampleApp.pin = 1;
        if (!pins.empty()) sampleApp.icon = pins[0].icon;
        sampleApp.foreground = HWND(0x1001);
        sampleApp.windows = {
            {HWND(0x1001), 0, 0, nullptr, L"TetoDesk — GitHub · Whitelord11111"},
            {HWND(0x1002), 0, 0, nullptr, L"Override (オーバーライド) · YouTube"},
            {HWND(0x1003), 0, 0, nullptr, L"Настройки · Kasane Teto 04"}
        };
        int pw = WinPeekMetrics::W;
        int ph = WinPeekMetrics::height(int(sampleApp.windows.size()));
        Surface sp(pw + 24, ph + 24);
        {
            C c(sp.bitmap.get(), 1.f, nullptr, 0xff090a0d, DOCK);
            c.g.TranslateTransform(12.f, 12.f);
            paintWinPeek(c, sampleApp, pw, ph, A_PEEK_WIN + 1, 1.f);
        }
        checkPng(sp.bitmap.get(), qa + L"win-peek-2.3.1.png");

        // Visual QA render: Custom Smoked-Obsidian Tray Right-Click HUD (`tray-ctx-2.3.1.png`)
        systray::TrayItem ti;
        ti.name = L"Discord";
        ti.tooltip = L"Discord · В сети";
        ti.glyph = 0xe8bd;
        if (!pins.empty()) ti.icon = pins[0].icon;
        int cw = systray::ContextMenuMetrics::W;
        int ch = systray::ContextMenuMetrics::height(false, true, false);
        Surface sc(cw + 24, ch + 24);
        {
            C c(sc.bitmap.get(), 1.f, nullptr, 0xff090a0d, DOCK);
            c.g.TranslateTransform(12.f, 12.f);
            systray::paintContextMenu(c, ti, false, true, false, false, false, cw, ch, A_TRAY_CTX_CLOSE, 1.f);
        }
        checkPng(sc.bitmap.get(), qa + L"tray-ctx-2.3.1.png");
    }
    song = std::move(oldSong);
    cover = std::move(oldCover);
    motion.instant = prevInstant;
}
int tests(wstring mode) {
    if (mode != L"--ui" && mode != L"--state" && mode != L"--draw" && mode != L"--check" &&
        mode != L"--bench" && mode != L"--weather" && !mode.empty()) return 4;
    CreateDirectoryW(qa.c_str(), nullptr);
    auto file = qa + L"testlog-" + (mode.empty() ? L"audio" : mode.substr(2)) + L".txt";
    logfp = _wfopen(file.c_str(), L"w");
    if (!logfp) return 1;
    p.desk = 0;
    MusicFixture fixture;
    check(fixture.created && until(3000, [] { return music::ui.ready; }), "isolated music library loaded");
    check(until(6000, []() { return taskbar::tracker.scans && pins.size() == p.pins.size(); }),
          "background snapshot ready");
    p.desk = 1;
    check(taskbar::tracker.hookCount == 4 && taskbar::tracker.threadId != GetCurrentThreadId(),
          "WinEvent hooks on worker");
    check(!pins.empty() && pins.front().icon && pins.front().icon->img && pins.front().icon->dots,
          "pin icon cache");
    check(!pins.empty() && pins.front().name == L"Проводник", "friendly Dock tooltip");
    logTest("open=%d hooks=%d", int(openApps.size()), taskbar::tracker.hookCount.load());
    logTest("init %dx%d %.2f pins=%d", sw, sh, ds, int(pins.size()));
    if (mode == L"--ui") {
        SetWindowPos(mainWnd, HWND_BOTTOM, -sw - 80, -sh - 80, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE);
        showStudio(0);
        pump(140);
        auto click = [&](int id) {
            UpdateWindow(mainWnd);
            int u = 0, v = 0;
            for (auto &a : studioButtons.hits)
                if (a.id == id) {
                    u = lround((a.x + a.w * .5f) * uiScale);
                    v = lround((a.y + a.h * .5f) * uiScale);
                }
            if (!u) {
                logTest("missing control %d", id);
                failures++;
                return;
            }
            auto pos = MAKELPARAM(u, v);
            SendMessageW(mainWnd, WM_LBUTTONDOWN, MK_LBUTTON, pos);
            SendMessageW(mainWnd, WM_LBUTTONUP, 0, pos);
            UpdateWindow(mainWnd);
        };
        check(mainBuf.dc && page == 0, "first page");
        click(A_SELECT + 2);
        check(choice == 2, "theme picker");
        click(A_STEP);
        check(choice == 0, "theme wrap");
        click(A_TAB + 1);
        click(A_EFFECT + 2);
        check(p.effect == 2, "snow");
        click(A_TAB + 2);
        int mask = p.widgets;
        click(A_WIDGET + 5);
        check(p.widgets == (mask ^ (1 << 5)), "widget toggle");
        click(A_TAB + 3);
        click(A_HOVER);
        click(A_PIXEL);
        check(!p.hover && !p.pixel, "dock settings");
        click(A_OSD);
        bool mutedOsd = !p.osd;
        click(A_OSD);
        check(mutedOsd && p.osd, "Dock page toggles Island notifications");
        click(A_ZEN);
        bool quiet = zenMode && !isEnabled(CLOCK) && !isEnabled(BARL) && isEnabled(ISLAND) && isEnabled(DOCK);
        click(A_ZEN);
        check(quiet && !zenMode && isEnabled(CLOCK) && isEnabled(BARL), "Dock page toggles Zen and restores layout");
        click(A_TAB + 4);
        bool musicButtons = true;
        for (int id : {A_SPOTIFY, A_OPEN_FAVORITES, A_EXPORT_PLAYLIST})
            musicButtons &= std::any_of(studioButtons.hits.begin(), studioButtons.hits.end(),
                                        [id](const Hit &h) { return h.id == id; });
        check(musicButtons, "Studio music page exposes Spotify, favorites and playlist controls");
        for (int i = 0; i < 11; i++) {
            click(A_MODE + i);
            check(p.mode == i, "scene control");
        }
        click(A_FULL);
        pump(320);
        check(showType == 1 && stageBuf.dc, "fullscreen visualizer");
        SendMessageW(showWnd, WM_KEYDOWN, VK_ESCAPE, 0);
        click(A_TAB + 5);
        click(A_WELCOME);
        pump(280);
        logTest("login state=%d time=%llu stageBuf=%dx%d native=%d", showType, now() - showStart,
                stageBuf.w, stageBuf.h, int(stageBuf.w == sw && stageBuf.h == sh));
        check(showType == 2 && stageBuf.dc && stageBuf.w == sw && stageBuf.h == sh, "login preview");
        SendMessageW(showWnd, WM_KEYDOWN, VK_ESCAPE, 0);
        click(A_REBOOT_PREVIEW);
        pump(265);
        logTest("restart state=%d time=%llu stageBuf=%dx%d native=%d", showType, now() - showStart,
                stageBuf.w, stageBuf.h, int(stageBuf.w == sw && stageBuf.h == sh));
        check(showType == 3 && stageBuf.dc && stageBuf.w == sw && stageBuf.h == sh, "restart preview");
        SendMessageW(showWnd, WM_KEYDOWN, VK_ESCAPE, 0);
        click(A_TAB + 6);
        click(A_FPS);
        check(p.fps == 30, "fps setting");
        click(A_TO_TRAY);
        check(!IsWindowVisible(mainWnd), "hide studio");
        SendMessageW(mainWnd, wmTray, 0, WM_LBUTTONUP);
        pump(180);
        check(IsWindowVisible(mainWnd), "reopen from tray");
        click(A_EXIT);
        pump(20);
        check(closing, "quit");
    } else if (mode == L"--weather") {
        p.city = L"Токио";
        testing = false;
        askWeather();
        testing = true;
        Ticks end = now() + 26000;
        while (fetching && now() < end)
            pump(50);
        logTest("weather api completed %d code %d, text %s", !fetching, weather.code,
                utf8(weather.brief).c_str());
    } else if (mode == L"--state") {
        dockLogic();
        sysTrayLogic();
        musicLogic();
        wchar_t statePath[MAX_PATH];
        auto len = GetFullPathNameW((qa + L"state-test.ini").c_str(), MAX_PATH, statePath, nullptr);
        if (!len || len >= MAX_PATH) {
            check(false, "resolve isolated preferences path");
            fclose(logfp);
            return 5;
        }
        ini = statePath;
        BYTE bom[] = {0xff, 0xfe};
        check(writeData(ini, {bom, 2}), "create isolated preferences");
        auto old = p;
        testing = false;
        p.px[2] = 4050;
        p.pins.push_back(L"Ω тест");
        p.bg = 2;
        p.widgets = 219;
        p.mode = 8;
        p.tasks = {L"Багет", L"朝"};
        p.scale = 110;
        settings(true);
        p = Pref();
        settings(false);
        testing = true;
        bool pass = p.px[2] == 4050 && !p.pins.empty() && p.pins.back() == L"Ω тест" && p.bg == 2 && p.widgets == 219 &&
                    p.mode == 8 && p.tasks.size() == 2 && p.tasks[1] == L"朝" && p.scale == 110;
        logTest("preferences %d pins %d", int(pass), int(p.pins.size()));
        check(pass, "preferences round trip");
        p = old;
        scheduleSettings = [](const wstring &file, const wstring &data) {
            bool queued = taskbar::tracker.save(file, data);
            check(queued, "queue preferences on Dock worker");
            return queued;
        };
        testing = false;
        settings(true);
        testing = true;
        scheduleSettings = nullptr;
        auto deadline = now() + 2000;
        auto saved = [&]() {
            return !p.pins.empty() && rd(L"pinCount") == num(int(p.pins.size())) && rd(L"pin0") == p.pins[0];
        };
        while (!saved() && now() < deadline) Sleep(10);
        check(saved(), "worker persisted updated pin list");
        auto mgr = rt::manager(), session = rt::get(mgr, 6), props = rt::result(rt::get(session, 7)),
             thumb = rt::get(props, 15);
        auto bytes = rt::art(props);
        auto art = fromData({bytes.data(), U(bytes.size())}, 156);
        logTest("session %d, media properties %d, has cover reference %d, cover bytes %d, decoded %d",
                bool(session), bool(props), bool(thumb), int(bytes.size()), bool(art));
        auto factoryFile =
            rt::factory(L"Windows.Storage.StorageFile", L"{5984c710-daf2-43c8-8bb4-a4d3eacfd03f}");
        auto factoryRef = rt::factory(L"Windows.Storage.Streams.RandomAccessStreamReference",
                                      L"{857309dc-3fbf-4e7d-986f-ef3b1a07a964}");
        auto lock =
            rt::factory(L"Windows.System.UserProfile.LockScreen", L"{3ee9d3ad-b607-40ae-b426-7631d9821269}");
        rt::Hstr file(exe.substr(0, exe.rfind(L'\\')) + L"\\Art\\Dawn.png");
        auto sf = rt::result(rt::get(factoryFile, 6, file.h));
        auto ref = rt::get(factoryRef, 6, sf.v);
        auto stream = rt::readArt(ref);
        auto pic = fromData({stream.data(), U(stream.size())}, 156);
        logTest("lock API %d, fixture file %d, art reference %d, stream %d, artwork decoded %d", bool(lock),
                bool(sf), bool(ref), int(stream.size()), bool(pic));
        check(sf && ref && pic, "decode WinRT fixture");
        logTest("Audio and FFT");
        sound.step(true);
        logTest("audio client=%d rate=%u", bool(sound.cap), sound.rate);
        for (int j = 0; j < 1024; j++)
            sound.buf[j] = .25f * sinf(j * TAU * 10 / 1024);
        sound.fft();
        logTest("fft energy=%.2f peak=%.2f", sound.energy, *std::max_element(sound.band, sound.band + 48));
        check(sound.energy > .5f && *std::max_element(sound.band, sound.band + 48) > .5f, "FFT peak");
        GuiCounts baseline;
        bool stable = true;
        for (int n = 0; n < 10; n++) {
            purge();
            Surface test(DW, DH);
            for (page = 0; page <= 6; page++) {
                C c(test.bitmap.get(), 1, &studioButtons, ink);
                studioDraw(c);
            }
            if (!n) baseline = GuiCounts{};
            else stable &= baseline.same(GuiCounts{});
            logTest("iteration %d, GDI %lu USER %lu", n, GetGuiResources(GetCurrentProcess(), 0),
                    GetGuiResources(GetCurrentProcess(), 1));
        }
        check(stable, "Studio GDI/USER stable in ten passes");
        page = 0;

        // Settings migration, embedded resources and independent focus controls.
        {
            bool removed = true;
            for (int id = 301; id <= 316; ++id)
                removed &= FindResourceW(inst, MAKEINTRESOURCEW(id), RT_RCDATA) == nullptr;
            check(removed && WALL == BARR + 1, "retired sprites and desktop layer are absent");

            // In 2.0 the two background layers used the numeric slots 14 and 15.
            Pref savedP = p;
            wstring savedIni = ini;
            bool savedTesting = testing;
            wstring tmpIni = qa + L"tmp_v20_migrate.ini";
            DeleteFileW(tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"x14", L"5555", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"y14", L"4444", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"x0", L"1234", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"x15", L"3456", tmpIni.c_str());
            ini = tmpIni;
            testing = false;
            p = Pref{};
            settings(false);
            bool migOk = p.px[CLOCK] == 1234 && p.px[WALL] == 5555 && p.py[WALL] == 4444 && p.px[FX] == 3456;
            settings(true);
            p = Pref{};
            settings(false);
            check(migOk && p.px[WALL] == 5555 && p.py[WALL] == 4444 && p.px[FX] == 3456 && p.px[CLOCK] == 1234,
                  "2.0 legacy background positions survive migration");

            // Old settings must never move a current layer, or return on the next save.
            WritePrivateProfileStringW(L"Teto", L"companion", L"1", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"compX", L"7777", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"compY", L"6666", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"compSize", L"145", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"x10", L"2345", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"s11", L"115", tmpIni.c_str());
            WritePrivateProfileStringW(L"Teto", L"lyrics", L"0", tmpIni.c_str());
            p = Pref{};
            settings(false);
            settings(true);
            p = Pref{};
            settings(false);
            check(p.px[DOCK] == 2345 && p.size[ISLAND] == 115 && p.lyrics == 0 && p.px[WALL] == 5555 &&
                      p.py[WALL] == 4444 && p.size[WALL] == 100 && p.px[FX] == 3456 && p.px[CLOCK] == 1234 &&
                      rd(L"companion").empty() && rd(L"compX").empty() && rd(L"compY").empty() && rd(L"compSize").empty(),
                  "2.2 round trip drops retired keys and keeps the Dock, Island, wallpaper and widget settings");
            DeleteFileW(tmpIni.c_str());
            testing = savedTesting;
            ini = savedIni;
            p = savedP;
            // Live Lyrics LRC parser & timestamp sync + Island 2.0 Clipboard History & OSD state
            {
                wstring sampleLrc = L"[00:05.50]Первая строка\n[00:12.00][01:00.25]Припев Касане Тето\n[00:20.00]\n";
                auto parsed = lyrics::parseLrc(sampleLrc);
                wstring curL, nextL;
                bool lrcOk = parsed.size() == 4 &&
                             lyrics::Engine::findLine(parsed, 12.1, curL, nextL) && curL == L"Припев Касане Тето" &&
                             nextL == L"♪" &&
                             lyrics::Engine::findLine(parsed, 60.5, curL, nextL) && curL == L"Припев Касане Тето";
                check(lrcOk, "Live Lyrics LRC multi-tag parser and playback sync");

                auto savedClips = island2::state.clips;
                island2::state.clearClips();
                for (int ci = 0; ci < 10; ++ci)
                    island2::state.pushClipText(fmt(L"  Строка\r\nномер %d  ", ci), L"15:35");
                // Deduplicating an older entry moves it to front cleanly
                island2::state.pushClipText(L"  Строка\r\nномер 5  ", L"15:36");
                bool clipOk = island2::state.clips.size() == island2::State::MAX_CLIPS &&
                              island2::state.clips[0].preview == L"Строка номер 5" &&
                              island2::state.clips[0].timeLabel == L"15:36";
                island2::state.showVolume(64, false);
                bool osdOk = island2::state.osdActive(now()) && island2::state.kind == island2::OSD_VOLUME &&
                             island2::state.title == L"64%";
                island2::state.kind = island2::OSD_NONE;
                island2::state.clips = std::move(savedClips);
                check(clipOk && osdOk, "Island 2.0 Clipboard history dedup/cap and System OSD");
            }

            // Zen mode non-destructive toggle + Smart Focus Auto-Pause on session lock
            int origWidgets = p.widgets;
            focusEnd = now() + 300000;
            remaining = 0;
            focusAutoPaused = false;
            SendMessageW(mainWnd, WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK, 0);
            bool focusPauseOk = (focusEnd == 0 && remaining > 0 && focusAutoPaused);
            SendMessageW(mainWnd, WM_WTSSESSION_CHANGE, WTS_SESSION_UNLOCK, 0);
            focusAutoPaused = false;
            remaining = 0;
            SendMessageW(mainWnd, WM_HOTKEY, 3, 0);
            bool zenOk = zenMode && p.widgets != 0 && !isEnabled(CLOCK) && isEnabled(ISLAND) && isEnabled(DOCK) &&
                         !tiles[CLOCK].handle && tiles[ISLAND].handle && tiles[DOCK].handle;
            SendMessageW(mainWnd, WM_HOTKEY, 3, 0);
            zenOk &= !zenMode && p.widgets == origWidgets && tiles[CLOCK].handle;
            p.widgets = origWidgets;
            check(zenOk && focusPauseOk, "Zen shortcut restores widgets and Smart Focus pauses on lock");

            // 2.3.0 Win10 font/icon fallback, multi-format video/image helpers & Wallpaper Engine pass-through
            {
                bool fmtOk = isVideoFile(L"clip.mkv") && isVideoFile(L"clip.webm") && isVideoFile(L"clip.avi") &&
                             isVideoFile(L"anim.gif") && isGifFile(L"anim.gif") && !isGifFile(L"clip.mp4") &&
                             isImageFile(L"art.webp") && isImageFile(L"art.png") && !isImageFile(L"clip.mp4");
                bool iconOk = safeIconFor(0xeb52, true) == 0xeb52 && safeIconFor(0xeb52, false) == 0xe00b &&
                              safeIconFor(0xeb51, false) == 0xe006 && safeIconFor(0xed1e, false) == 0xe7f0;
                int prevWpe = p.wpePass, prevWall = p.wall, prevDesk = p.desk;
                p.desk = p.wall = 1;
                p.wpePass = 0;
                bool wpeBefore = wallRenderActive();
                useAction(A_WPE_PASS, STUDIO);
                bool wpeOn = p.wpePass == 1 && !wallRenderActive();
                useAction(A_APPLY, STUDIO);
                bool wpeCleared = p.wpePass == 0 && wallRenderActive();
                p.wpePass = prevWpe;
                p.wall = prevWall;
                p.desk = prevDesk;
                check(fmtOk && iconOk && wpeBefore && wpeOn && wpeCleared,
                      "2.3.0 media format matchers, Win10 icon fallback, and Wallpaper Engine pass-through");
            }
            {
                // Dock Hover Window Switcher HUD & Custom Tray Context HUD logic + 12-cycle leak checks
                bool ruOk = ruWindowCount(1) == L"1 окно" && ruWindowCount(2) == L"2 окна" &&
                            ruWindowCount(4) == L"4 окна" && ruWindowCount(5) == L"5 окон" &&
                            ruWindowCount(11) == L"11 окон" && ruWindowCount(21) == L"21 окно";
                bool protOk = systray::isProtectedSystemProcess(L"explorer") &&
                              systray::isProtectedSystemProcess(L"dwm") &&
                              !systray::isProtectedSystemProcess(L"discord") &&
                              !systray::isProtectedSystemProcess(L"steam");
                DockApp sa;
                sa.name = L"TestApp";
                sa.path = L"C:\\test.exe";
                sa.foreground = HWND(0x11);
                sa.windows = {{HWND(0x11), 0, 0, nullptr, L"Window A"}, {HWND(0x22), 0, 0, nullptr, L"Window B"}};
                systray::TrayItem ti;
                ti.name = L"Steam";
                auto exHud = [&] {
                    Buttons b1, b2;
                    int pw = WinPeekMetrics::W, ph = WinPeekMetrics::height(2);
                    Surface s1(pw, ph);
                    { C c(s1.bitmap.get(), 1.f, &b1, 0, DOCK); paintWinPeek(c, sa, pw, ph, A_PEEK_WIN + 1, 1.f); }
                    int cw = systray::ContextMenuMetrics::W, ch = systray::ContextMenuMetrics::height(false, true, false);
                    Surface s2(cw, ch);
                    { C c(s2.bitmap.get(), 1.f, &b2, 0, DOCK); systray::paintContextMenu(c, ti, false, true, false, false, false, cw, ch, A_TRAY_CTX_CLOSE, 1.f); }
                    return b1.hits.size() >= 6 && b2.hits.size() == 4;
                };
                bool hitOk = exHud();
                GuiCounts before;
                bool stable = true;
                for (int n = 0; n < 12; ++n) {
                    hitOk &= exHud();
                    stable &= before.same(GuiCounts{});
                }
                GuiCounts after;
                logTest("WinPeek+TrayCtx 12 cycles GDI %lu -> %lu USER %lu -> %lu", before.gdi, after.gdi, before.user, after.user);
                check(ruOk && protOk && hitOk && stable, "WinPeek HUD & Custom Tray Context HUD zero leaks");
            }

            // End the live desktop fixture before counting process-wide handles in the offscreen paint tests.
            p.desk = 0;
            updateDesk();
            bool released = !videoMgr.desk.isOpen() && !gTaskbarHiddenFlag;
            for (auto &tile : tiles) released &= tile.handle == nullptr;
            check(released, "Zen fixture releases all desktop windows and the wallpaper decoder");
        }
    } else if (mode == L"--draw") {
        drawPreview();
        check(!failures, "all preview PNGs written and decoded");
    } else if (mode == L"--bench" || mode == L"--check") {
        p.desk = 1;
        p.eco = 0;
        updateDesk();
        check(desktop && defView && (!raised || (workerW && wallUseDComp)), "desktop host and compositor");
        check(!gTaskbarHiddenFlag, "QA keeps system taskbar intact");
        if (raised && desktop && defView) {
            HWND wall = tiles[WALL].handle;
            bool above = false;
            for (auto h = GetTopWindow(desktop); h && h != defView; h = GetWindow(h, GW_HWNDNEXT))
                if (h == wall) above = true;
            check(wall && (desktopIconsVisible() ? GetWindow(defView, GW_HWNDNEXT) == wall : above),
                  "wall Z order respects desktop icons");
        }
        logTest("raised=%d desk=%p defview=%p", raised, desktop, defView);
        for (int k = 0; k < NWIN; k++) {
            auto &t = tiles[k];
            if (!isEnabled(k)) continue;
            RECT r{};
            GetWindowRect(t.handle, &r);
            POINT mid{t.x + t.w / 2, t.y + t.h / 2};
            if (k == DOCK) mid.y += 25;
            auto root = mid;
            if (desktop) ScreenToClient(desktop, &root);
            bool isTopmost = (k == ISLAND && p.top) || (k == DOCK && p.dockTop);
            bool hitOk = isTopmost
                             ? ((GetWindowLongPtrW(t.handle, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0 &&
                                (k != ISLAND || r.top == area.top))
                             : (ChildWindowFromPointEx(desktop, root, CWP_SKIPTRANSPARENT | CWP_SKIPINVISIBLE) ==
                                t.handle);
            if (k < WALL) {
                bool dcompOk = isTopmost || !raised || (tileUseDComp[k] && layerTargets[k].surf &&
                    (GetWindowLongPtrW(t.handle, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) &&
                    !(GetWindowLongPtrW(t.handle, GWL_STYLE) & WS_CLIPSIBLINGS));
                check(t.handle && t.visible && IsWindowVisible(t.handle) && hitOk && dcompOk,
                      "interactive layer, hit test and window styles");
            }
            logTest("layer=%d window=%p parent=%p rect=%ld,%ld,%ld,%ld visible=%d hit=%d", k, t.handle,
                    GetParent(t.handle), r.left, r.top, r.right, r.bottom, IsWindowVisible(t.handle),
                    int(hitOk));
        }
        for (HWND h = GetTopWindow(desktop); h; h = GetWindow(h, GW_HWNDNEXT)) {
            wchar_t name[100]{};
            GetClassNameW(h, name, 100);
            logTest("z order %p: %s", h, utf8(name).c_str());
        }
        pump(600);
        dockPerformance();
        if (mode == L"--bench") {
            logPerf("live 60fps desktop", 3300);
            logTest("live video active %d dcomp %d", int(videoMgr.hasVideo(p.bg)), int(wallUseDComp));
            check(wallUseDComp && videoMgr.desk.isOpen() && lastWallVideoSeq > 0, "live frames submitted");
            p.effect = 0;
            updateDesk();
            logPerf("live video no fx", 2300);
            p.effect = 1;
            p.eco = 1;
            updateDesk();
            pump(700);
            logPerf("eco", 2800);
            p.desk = 0;
            updateDesk();
            pump(700);
            logPerf("off", 1800);
            check(!tiles[DOCK].handle && !videoMgr.desk.isOpen(), "off releases Dock and video");
        } else {
            panelVisibilityChecks();
            liveDockCheck();
            auto &t = tiles[CLOCK];
            logTest("simulate drag");
            SendMessageW(t.handle, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 40));
            SendMessageW(t.handle, WM_LBUTTONUP, 0, MAKELPARAM(40, 40));
            islandSize(true);
            pump(360);
            auto &is = tiles[ISLAND];
            RECT ir{};
            GetWindowRect(is.handle, &ir);
            int gapY = clamp(int(roundf(238.f * is.z)), 0, max(0, is.s.h - 1));
            int gapX = is.s.w / 2;
            unsigned gapAlpha = (is.s.data && is.s.w > 0 && is.s.h > 0)
                                    ? ((reinterpret_cast<uint32_t *>(is.s.data)[gapY * is.s.w + gapX] >> 24) & 255)
                                    : 255;
            logTest("opened=%d %dx%d scale=%.2f flushTop=%d gapAlpha=%u dockH=%d iconsVis=%d workerW=%p",
                    expanded, is.w, is.h, is.z, int(ir.top == area.top), gapAlpha, tiles[DOCK].h,
                    int(desktopIconsVisible()), workerW);
            check(expanded && ir.top == area.top && !gapAlpha, "Island top and gap alpha");
            // Dynamic Island drag moves horizontally ONLY and always stays locked to area.top
            {
                int oldIx = is.x, oldPx = p.px[ISLAND], oldPy = p.py[ISLAND];
                LPARAM hitPt = MAKELPARAM(8, 8);
                SendMessageW(is.handle, WM_LBUTTONDOWN, MK_LBUTTON, hitPt);
                origin.x -= 90;
                origin.y -= 180; // simulate downward drag attempt by +180px
                SendMessageW(is.handle, WM_MOUSEMOVE, MK_LBUTTON, hitPt);
                SendMessageW(is.handle, WM_LBUTTONUP, 0, hitPt);
                RECT afterIr{};
                GetWindowRect(is.handle, &afterIr);
                check(is.x != oldIx && is.y == area.top && afterIr.top == area.top && p.py[ISLAND] == 0,
                      "Dynamic Island drags horizontally only and stays locked to top bezel");
                p.px[ISLAND] = oldPx;
                p.py[ISLAND] = oldPy;
                place(ISLAND, is);
                repaint(ISLAND);
            }
            liveMusicCheck();
            islandSize(false);
            useAction(A_STYLE, STUDIO);
            logTest("clock style=%d", p.analog);
            for (int i = 0; i < 6; i++)
                useAction(A_SIGNAL + i, FACE);
            useAction(A_TAPE, FACE);
            logTest("signal modes %d tape switched=%d", p.signal + 1, !p.tape);
            check(!p.analog && p.signal == 5 && !p.tape, "clock, signal and tape");
            {
                // Verify no TetoDesk window (including ShowDeskCorner) sets WDA_EXCLUDEFROMCAPTURE/WDA_MONITOR,
                // which triggers NVFBC_ERROR_PROTECTED_CONTENT and disables NVIDIA Instant Replay.
                bool prevTesting = testing;
                testing = false;
                deskCorner.sync(true);
                DockApp peekSample;
                peekSample.name = L"Peek";
                peekSample.key = L"peek.exe";
                peekSample.windows = {{mainWnd, 0, 0, nullptr, L"Teto Desk"}};
                winPeek.show(peekSample, sw / 2, sh - 60, RECT{sw / 2 - 20, sh - 48, sw / 2 + 20, sh});
                systray::TrayItem ctxSample;
                ctxSample.name = L"Steam";
                systray::ctxMenu.show(ctxSample, sw - 200, sh - 120, sw - 200, sh - 48);
                testing = prevTesting;
                bool affinityClean = true;
                auto checkNoWda = [&](HWND h) {
                    if (!h || !IsWindow(h)) return;
                    DWORD aff = 0;
                    if (GetWindowDisplayAffinity(h, &aff) && aff != WDA_NONE) affinityClean = false;
                };
                checkNoWda(mainWnd);
                checkNoWda(deskCorner.hwnd);
                checkNoWda(winPeek.hwnd);
                checkNoWda(systray::ctxMenu.hwnd);
                for (int k = 0; k < NWIN; ++k) checkNoWda(tiles[k].handle);
                check(deskCorner.hwnd != nullptr && winPeek.hwnd != nullptr && systray::ctxMenu.hwnd != nullptr &&
                          affinityClean,
                      "all TetoDesk windows have WDA_NONE (NVIDIA Instant Replay safe)");
                winPeek.destroy();
                systray::ctxMenu.destroy();
                deskCorner.destroy();
            }
            useAction(A_ENABLE, STUDIO);
            check(!tiles[CLOCK].handle && !tiles[DOCK].handle, "hidden frees tiles");
        }
    } else {
        logTest("audio sample");
        sound.step(true);
        logTest("audio client=%d rate=%u", bool(sound.cap), sound.rate);
        for (int j = 0; j < 1024; j++)
            sound.buf[j] = .25f * sinf(j * TAU * 10 / 1024);
        sound.fft();
        logTest("fft energy=%.2f peak=%.2f", sound.energy, *std::max_element(sound.band, sound.band + 48));
        sound.free();
        notify(L"Ok");
        drawPreview();
        logTest("ok");
    }
    musicResources();
    dockResources();
    trayResources();
    logTest("total failures=%d", failures);
    fclose(logfp);
    return failures ? 5 : 0;
}
