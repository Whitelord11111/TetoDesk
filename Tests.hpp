#include <commctrl.h>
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
    check(wide.count == 32 && wide.index(A_LIST) == -1 && wide.index(A_OVERFLOW) == 26 &&
              wide.index(A_TRASH) == 27 && wide.index(A_MIXER) == 28 && wide.index(A_NETWORK) == 29 &&
              wide.index(A_SYSTRAY) == 30 && wide.index(A_SHOW_DESKTOP) == 31 &&
              extra.size() == 18 && wide.slots[2].divider && wide.slots[14].divider &&
              wide.slots[27].divider && wide.slots[28].divider,
          "32 slots without Settings gear, with Trash, Mixer, Network, System Tray, Show Desktop and complete overflow");
    auto small = makeDockLayout(snap.pins, snap.open, extra, 840);
    check(small.canvas() <= 840 && small.count + int(extra.size()) == 50 && small.index(A_LIST) == -1,
          "narrow-screen overflow without redundant Settings gear");
    auto barWide = makeDockLayout(snap.pins, snap.open, extra, 1920, true);
    check(barWide.canvas() <= 1420 && barWide.index(A_LIST) == -1 && barWide.index(A_TRASH) >= 0 &&
              barWide.index(A_SYSTRAY) == -1 && barWide.index(A_SHOW_DESKTOP) == -1 &&
              barWide.index(A_OVERFLOW) >= 0,
          "full-width bar mode reserves room for left and right tray wings without gear");

    // The visualizer has no music playback controls (A_PREV / A_PLAY / A_NEXT).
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
              "visualizer widget omits music playback controls while keeping mode/tape/fullscreen controls");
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
    check(systray::engine.cachedOverflow.empty(), "tray releases cached icons before GDI+ shutdown");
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
            GetGuiResources(GetCurrentProcess(), 1), bool(sound.captureReady), bool(mediaOk), song.connected,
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
int reads, writes, refreshes;
bool switchId, fail, rejectNextWrite;
wstring verb, target;
spotify::Reply reply(const wstring &method, const wstring &path, const wstring &token, const string &body) {
    if (fail) return {};
    if (method == L"POST" && path == L"/api/token" && token.empty() &&
        (body.find("refresh_token=test%2B%2F%3D") != string::npos ||
         body.find("refresh_token=rotated") != string::npos)) {
        ++refreshes;
        return {200, R"({"access_token":"mock","expires_in":3600,"refresh_token":"rotated"})"};
    }
    if (token != L"mock") return {401};
    if (method == L"GET" && path == L"/v1/me/player/currently-playing") {
        ++reads;
        auto key = utf8(switchId && reads > 1 ? other : id);
        return {200, R"({"currently_playing_type":"track","item":{"album":{"id":"wrong"},"id":")" + key +
                     R"(","uri":"spotify:track:)" + key +
                     R"(","type":"track","is_local":false,"name":"Лунный свет","duration_ms":240000,)"
                     R"("artists":[{"id":"also-wrong","name":"朝の音"}]}})"};
    }
    if (std::exchange(rejectNextWrite, false)) return {401};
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
    int beforeRefresh = refreshes;
    rejectNextWrite = true;
    r = spotify::sync(t, true, cfg, reply, yes, yes);
    check(r.id == id && writes == 3 && refreshes == beforeRefresh + 1,
          "Spotify refreshes an expired authorization and retries a verified write once");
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
    music::Index recoveredIndex;
    check(recoveredIndex.parse("wrong\trow\n" + local.index.tsv(false), false) &&
          recoveredIndex.parse("bad\ttext\n" + local.index.tsv(true), true) &&
          recoveredIndex.liked(original) && !recoveredIndex.marks(snap.key).empty(),
          "corrupt TSV lines preserve valid favorites and bookmarks");
    auto file = local.root + L"\\playlist.m3u";
    music::exportPlaylist(file);
    int resolvedCount = 0;
    bool bom = local.index.playlist(resolvedCount).compare(0, 3, "\xef\xbb\xbf") == 0;
    check(bom && resolvedCount > 0 && flushMusic() && music::readFile(file, bytes) && bytes.find("#EXTM3U") == 0 &&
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
        check(choice == (3 % BUILTIN_BG), "theme next");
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
        check(!p.hover && p.pixel, "dock settings");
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
        wchar_t fixturePath[MAX_PATH]{};
        wstring fixtureArt = qa + L"WinRT-fixture.png";
        bool fixtureReady = writeData(fixtureArt, resource(101)) &&
            GetFullPathNameW(fixtureArt.c_str(), MAX_PATH, fixturePath, nullptr) > 0;
        rt::Hstr file(fixturePath);
        auto sf = rt::result(rt::get(factoryFile, 6, file.h));
        auto ref = rt::get(factoryRef, 6, sf.v);
        auto stream = rt::readArt(ref);
        auto pic = fromData({stream.data(), U(stream.size())}, 156);
        logTest("lock API %d, fixture file %d, art reference %d, stream %d, artwork decoded %d", bool(lock),
                bool(sf), bool(ref), int(stream.size()), bool(pic));
        check(fixtureReady && sf && ref && pic, "decode WinRT fixture");
        DeleteFileW(fixturePath);
        logTest("Audio and FFT");
        sound.step(true);
        AudioCapture fftFixture;
        for (int j = 0; j < 1024; j++)
            fftFixture.buf[j] = .25f * sinf(j * TAU * 10 / 1024);
        fftFixture.fft();
        logTest("fft energy=%.2f peak=%.2f", fftFixture.energy, *std::max_element(fftFixture.band, fftFixture.band + 48));
        check(fftFixture.energy > .5f && *std::max_element(fftFixture.band, fftFixture.band + 48) > .5f, "FFT peak");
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
            // End the live desktop fixture before counting process-wide handles in the offscreen paint tests.
            p.desk = 0;
            updateDesk();
            bool released = !videoMgr.desk.isOpen() && !gTaskbarHiddenFlag;
            for (auto &tile : tiles) released &= tile.handle == nullptr;
            check(released, "Zen fixture releases all desktop windows and the wallpaper decoder");
            pump(40);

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
                    auto menuContainsEndTask = [&](bool verified) {
                        ti.verifiedExe = verified;
                        ti.exePath = L"C:\\Test\\steam.exe";
                        int cw = systray::ContextMenuMetrics::W;
                        int ch = systray::ContextMenuMetrics::height(false, verified, false);
                        Surface s2(cw, ch);
                        C c(s2.bitmap.get(), 1.f, &b2, 0, DOCK);
                        systray::paintContextMenu(c, ti, false, true, false, false, false, cw, ch, A_TRAY_CTX_CLOSE, 1.f);
                        return std::any_of(b2.hits.begin(), b2.hits.end(),
                                           [](const Hit &hit) { return hit.id == A_TRAY_CTX_KILL; });
                    };
                    return b1.hits.size() >= 6 && !menuContainsEndTask(false) && menuContainsEndTask(true);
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
                systray::flyout.show(sw - 200, sh - 48);
                systray::ctxMenu.show(ctxSample, sw - 200, sh - 120, sw - 200, sh - 48);
                // Simulate flyout repaint while context menu is open (hover/mouseleave/scan refresh)
                systray::flyout.paint();
                bool ctxAboveFlyout = false;
                if (systray::ctxMenu.hwnd && systray::flyout.hwnd) {
                    for (HWND w = GetWindow(systray::ctxMenu.hwnd, GW_HWNDNEXT); w; w = GetWindow(w, GW_HWNDNEXT)) {
                        if (w == systray::flyout.hwnd) {
                            ctxAboveFlyout = true;
                            break;
                        }
                    }
                }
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
                checkNoWda(systray::flyout.hwnd);
                checkNoWda(systray::ctxMenu.hwnd);
                for (int k = 0; k < NWIN; ++k) checkNoWda(tiles[k].handle);
                check(deskCorner.hwnd != nullptr && winPeek.hwnd != nullptr && systray::ctxMenu.hwnd != nullptr &&
                          affinityClean && ctxAboveFlyout,
                      "all TetoDesk windows have WDA_NONE and TrayCtx stays strictly above TrayFlyout");
                winPeek.destroy();
                systray::ctxMenu.destroy();
                systray::flyout.destroy();
                deskCorner.destroy();
            }
            useAction(A_ENABLE, STUDIO);
            check(!tiles[CLOCK].handle && !tiles[DOCK].handle, "hidden frees tiles");
        }
    } else {
        logTest("audio sample");
        sound.step(true);
        AudioCapture fftFixture;
        for (int j = 0; j < 1024; j++)
            fftFixture.buf[j] = .25f * sinf(j * TAU * 10 / 1024);
        fftFixture.fft();
        logTest("fft energy=%.2f peak=%.2f", fftFixture.energy, *std::max_element(fftFixture.band, fftFixture.band + 48));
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

// No desktop windows, system hooks, network requests or real settings in this suite.
// No HWND, audio endpoint, profile or live wallpaper is touched here.
void paintCost() {
    Pref saved=p; p.detail=60;p.speed=50;p.intensity=55;
    LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
    for(int k:{FX,GLOBE,FACE,MUSIC}) {
        int W=k==FX?1920:widths[k], H=k==FX?1080:heights[k];
        Surface s(W,H); Buttons b;
        auto batch=[&](){
            LARGE_INTEGER l,r; QueryPerformanceCounter(&l);
            for(int i=0;i<60;i++){
                motion.globeSwirlPhase=i/30.f;
                if(k==FX)particleOverlay(s,1,i/30.f);
                else if(k==GLOBE)paintGlobeLayer(s,1,b);
                else { C tile(s.bitmap.get(),1,&b,0,k); widget(tile,k,false); }
            }
            GdiFlush();QueryPerformanceCounter(&r);
            return 1000.*double(r.QuadPart-l.QuadPart)/hz.QuadPart/60.;
        };
        batch();double samples[5];
        for(double &v:samples)v=batch();
        std::sort(samples,samples+5);
        logTest("paint %s %dx%d median %.4f ms/frame",k==FX?"FX":k==GLOBE?"GLOBE":k==FACE?"FACE":"MUSIC",W,H,samples[2]);
    }
    motion.globeSwirlPhase=0;p=saved;
}
// Opt-in diagnostic. Only query NLM/CoreAudio. Never log names or write levels.
int panelProbe(){
    struct Report {bool endpoint=false,sessions=false,network=false;} report;
    HANDLE h=CreateThread(nullptr,0,[](void *ctx)->DWORD{
        auto &r=*static_cast<Report*>(ctx);
        if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 1;
        quick::Data audio,net;
        quick::readAudio(audio,quick::Job{});
        quick::readNetwork(net);
        r.endpoint=audio.audio;r.sessions=audio.sessions;r.network=net.network;
        CoUninitialize();return 0;
    },&report,0,nullptr);
    if(!h)return 1;
    WaitForSingleObject(h,INFINITE);CloseHandle(h);
    FILE *f=_wfopen((qa+L"panels.txt").c_str(),L"w");
    if(!f)return 1;
    fprintf(f,"Read only. Endpoint %d, session list %d, network status %d\n",report.endpoint,report.sessions,report.network);
    fclose(f);return !(report.endpoint && report.sessions && report.network);
}

void desktopQa(){
    auto old=p;
    auto oldRail=motion.rail;
    int oldPage=page;
    auto oldArea=area;float oldDs=ds;
    int oldSw=sw,oldSh=sh;
    sw=1600;sh=900;area={0,0,1600,900};ds=1;
    p.light=p.language=0;p.lyrics=0;english.store(false);
    p.appMix=1;p.floating=0;p.overlays=1;
    motion.instant=true;
    p.tasks={L"Проверить сборку",L"Сделать перерыв",L"Разобрать почту",L"Настроить док"};
    p.done=8;p.daily=6;
    agenda::loadMonth(today());agenda::notes[4]=L"04";agenda::notes[17]=L"17";
    layoutDock();
    auto bg=artwork(0,2000);
    {
        const int savedMode=p.signal, savedTape=p.tape;
        p.signal=0; p.tape=1;
        Surface faceCard(widths[FACE]*2,heights[FACE]*2);
        Buttons buttons;
        { C c(faceCard.bitmap.get(),2.f,&buttons,0,FACE); widget(c,FACE,true); }
        bool tabs=true;
        for(int i=0;i<6;++i)
            tabs &= buttons.detect(36.f+i*48.f,21.f)==A_SIGNAL+i;
        check(tabs && buttons.detect(299,21)==A_SIGNAL+5 && buttons.detect(302,21)==A_FULL,
              "all six visualizer tabs are reachable and Track stays clear of expand");
        check(buttons.detect(240,96)==A_TAPE && buttons.detect(274,193)==A_VISPREV &&
              buttons.detect(308,193)==A_VISNEXT,"visualizer cassette and footer arrows remain reachable");
        checkPng(faceCard.bitmap.get(),qa+L"Widget-visualizer.png");
        p.signal=savedMode; p.tape=savedTape;
    }
    {
        Surface frame(916,460);
        C canvas(frame.bitmap.get(),1,nullptr,ink);
        canvas.img(bg.get(),0,0,916,460);
        widgetGrid::Box peers[COUNT]{};
        int count=0;
        auto draw=[&](int k,int x,int y,float scale){
            int w=int(ceilf(widths[k]*scale)),h=int(ceilf(heights[k]*scale));
            widgetGrid::Box b{x,y,w,h,widgetInset(scale)};
            POINT q=widgetGrid::solve(b,b,peers,count,RECT{0,0,916,460},1.f,false,true);
            Surface card(w,h);Buttons btns;
            {C ctx(card.bitmap.get(),scale,&btns,0,k);paintContents(ctx,k);}
            canvas.g.DrawImage(card.bitmap.get(),int(q.x),int(q.y),w,h);
            b.x=q.x;b.y=q.y;
            peers[count++]=b;
        };
        draw(MUSIC,36,30,1.25f);
        draw(WORLD,39,233,1.25f);
        draw(GLOBE,448,33,1.25f);
        draw(CLOCK,654,32,1.25f);
        draw(SYSTEMINFO,448,242,1.25f);
        check(peers[0].x==peers[1].x && peers[0].y+peers[0].h-2==peers[1].y &&
              peers[0].x+peers[0].w-2+12==peers[2].x && peers[2].y==peers[3].y &&
              peers[4].x==peers[2].x,"rendered cards join without gap or one exact gutter");
        checkPng(frame.bitmap.get(),qa+L"Widget-grid.png");
    }
    for(int variant=0;variant<2;variant++){
        p.floating=variant;
        Surface s(sw,sh);Buttons b;
        {
            C c(s.bitmap.get(),1,&b,ink);
            c.img(bg.get(),0,0,sw,sh);
            auto at=[&](int k,float x,float y,float zoom=1.f){
                auto st=c.g.Save();c.g.TranslateTransform(x,y);c.g.ScaleTransform(zoom,zoom);
                paintContents(c,k,k!=CALENDAR && k!=NOTES);
                c.g.Restore(st);
            };
            at(ISLAND,(sw-widths[ISLAND])/2.f,islandY(0));
            at(BARL,26,28);at(BARR,sw-widths[BARR]-26,28);
            at(GLOBE,26,87);at(MUSIC,26,262);at(WORLD,26,438);
            at(NOTES,sw-302,87);at(CALENDAR,sw-282,278);at(FACE,sw-362,550);
            at(DOCK,(sw-dockWidth())/2.f,sh-heights[DOCK]);
        }
        checkPng(s.bitmap.get(),qa+(variant?L"Desktop-floating.png":L"Desktop-notch.png"));
        auto has=[&](int action){return std::any_of(b.hits.begin(),b.hits.end(),[&](const auto &hit){return hit.id==action;});};
        check(has(A_DELETE_TASK+3) && has(A_REPEAT_TASK) && has(A_DAY+28) && has(A_NEW_DAILY),"task and calendar controls");
        if(variant==1){
            // Regression check: floating Island must have zero vertical rim spikes outside rounded top corners
            bool cornersClean=true;
            for(bool openState:{false,true}){
                Surface isSurf(ISLAND_EXP_W,ISLAND_EXP_H);
                { C c(isSurf.bitmap.get(),1,nullptr,0,ISLAND); island(c,openState?1.f:0.f,float(ISLAND_EXP_W),true); }
                float curW=openState?float(ISLAND_EXP_W):float(widths[ISLAND]);
                int lx=int(floorf((float(ISLAND_EXP_W)-curW)*.5f+0.5f));
                int rx=int(floorf((float(ISLAND_EXP_W)+curW)*.5f-0.5f));
                auto alphaAt=[&](int px,int py)->unsigned{
                    return (reinterpret_cast<const uint32_t*>(isSurf.data)[py*ISLAND_EXP_W+px]>>24)&255;
                };
                cornersClean &= (alphaAt(lx,1)==0 && alphaAt(rx,1)==0);
            }
            check(cornersClean,"floating Island top corners have zero vertical rim spikes");
        }
    }
    for(bool bar:{false,true}){
        vector<DockApp> extra;
        motion.installDock(makeDockLayout(pins,openApps,extra,1600,bar));
        Surface strip(1600,144);Buttons b;
        {C c(strip.bitmap.get(),1,&b,ink);dock(c,1600,144,true,bar);}
        auto has=[&](int action){return std::any_of(b.hits.begin(),b.hits.end(),[&](const auto &hit){return hit.id==action;});};
        check(has(A_MIXER) && has(A_NETWORK) && has(A_SHOW_DESKTOP) && has(bar?A_SYSTRAY_BAR:A_SYSTRAY) && (!bar || has(A_SWITCH_KBD)),
              "volume, network, layout switcher and tray in dock modes");
        checkPng(strip.bitmap.get(),qa+(bar?L"Dock-bar.png":L"Dock.png"));
    }
    // Render redesigned TetoDesk.Query modal sheet (dark & light) for visual QA verification
    for(int day=0;day<2;day++){
        p.light=day;
        Query sampleQ{};
        sampleQ.label=tr(L"29 декабря 2026",L"December 29, 2026");
        sampleQ.note=tr(L"Заметка на дату. Очистите поле для удаления.",L"Note for this date. Clear to remove.");
        sampleQ.focused=true;
        Surface qs(Query::W*2,Query::H*2);
        {
            C c(qs.bitmap.get(),2,&sampleQ.btns,0,STUDIO);
            paintQuery(c,sampleQ);
            c.tx(L"Собрать релиз TetoDesk 2.4",34.f,84.f,396.f,42.f,15.f,fg);
        }
        check(sampleQ.btns.detect(280,164)==Query::ID_CANCEL && sampleQ.btns.detect(390,164)==Query::ID_SAVE &&
              sampleQ.btns.detect(432,32)==Query::ID_CLOSE,"Query dialog interactive buttons");
        checkPng(qs.bitmap.get(),qa+(day?L"RU-light-Query.png":L"RU-dark-Query.png"));
    }
    p.light=0;
    wchar_t path[MAX_PATH]{};
    auto n=GetFullPathNameW((qa+L"levels-qa.ini").c_str(),MAX_PATH,path,nullptr);
    check(n && n<MAX_PATH && mixMemory::save(path,L"C:\\тест\\music.exe",47) &&
          mixMemory::read(path,L"c:\\ТЕСТ\\MUSIC.EXE")==47 && mixMemory::read(path,L"D:\\music.exe")==-1 &&
          !mixMemory::save(path,L"D:\\music.exe",101),"volume memory isolates paths and handles mixed case");
    if(n && n<MAX_PATH)DeleteFileW(path);
    auto &q=quick::data;
    q={};q.loaded=q.network=q.audio=q.sessions=true;
    q.master={L"device",L"",64,false};
    q.connectivity=NLM_CONNECTIVITY_IPV4_INTERNET;
    q.names={L"Studio Wi-Fi",L"Ethernet"};
    quick::group(q,{L"discord",L"Discord",37,true});
    quick::group(q,{L"discord",L"Discord",55,false,-1,true});
    check(q.apps.size()==1 && q.apps[0].volume==55 && !q.apps[0].muted,"active app grouped across multiple sessions");
    q.apps.push_back({L"player",L"Music",74,false,61});
    q.apps.push_back({L"steam",L"Steam",22,true,22});
    q.apps.push_back({L"browser",L"Browser",42,false,42});
    check(quick::percentage(-100)==0 && quick::percentage(198)==50 && quick::percentage(450)==100,"slider limits");
    p.appMix=0;check(!quick::channel(1) && quick::height()==190,"app controls can be hidden");p.appMix=1;
    for(int lang=0;lang<2;lang++)for(int day=0;day<2;day++){
        english.store(lang!=0);p.light=day;p.language=lang;
        wstring tag=wstring(lang?L"EN-":L"RU-")+(day?L"light-":L"dark-");
        for(bool net:{false,true}){
            quick::network=net;
            Surface s(quick::W*2,quick::height()*2);Buttons b;
            {C c(s.bitmap.get(),2,&b,0,STUDIO);quick::draw(c);}
            checkPng(s.bitmap.get(),qa+tag+(net?L"Network.png":L"Mixer.png"));
            if(!net)check(b.detect(38,97)==quick::mute && b.detect(38,212)==quick::mute+1 &&
                b.detect(200,224)==quick::slider+1 && b.detect(277,250)==quick::recall+2,"master and app volume, mute and recall targets");
            else check(b.detect(60,300)==quick::wifi && b.detect(210,300)==quick::settingsBtn,"network panel shortcuts");
        }
        commands::visible=true;commands::query=L"вернуть панель";commands::filter();
        check(!commands::items.empty() && commands::items[0].id==A_RECOVER,"Russian recovery search");
        commands::query=L"VOLUME";commands::filter();
        check(!commands::items.empty() && commands::items[0].id==A_MIXER,"English audio search");
        commands::query=L"";commands::filter();commands::moveBy(1000);
        check(commands::cursor==int(commands::items.size())-1 && commands::cursor-commands::startRow()<commands::rows,"keyboard navigation to last match");
        commands::filter();page=0;Surface s(DW,DH);Buttons b;
        {C c(s.bitmap.get(),1,&b,ink,STUDIO);studioDraw(c);}
        checkPng(s.bitmap.get(),qa+tag+L"Search.png");
        check(b.detect(12,30)==commands::closeId && b.detect(448,189)==commands::first,"palette blocks underlying commands");
        commands::visible=false;
    }
    q={};quick::network=false;
    agenda::loadMonth(today());p=old;page=oldPage;english.store(p.language!=0);motion.rail=oldRail;
    area=oldArea;sw=oldSw;sh=oldSh;ds=oldDs;
}
// No activation, user windows, audio sessions, shell hooks or synthetic keyboard input.
void closeAndLayoutQa() {
    using taskbar::CloseResult;
    auto first=reinterpret_cast<HKL>(uintptr_t(1)), next=reinterpret_cast<HKL>(uintptr_t(2));
    inputLayout::Pending request{nullptr,0,first,500};
    check(request.waiting(first,150) && !request.waiting(first,500) && !request.waiting(next,30),
          "layout check stops on actual change or timeout");
    WNDCLASSW cls{};
    cls.hInstance=inst;
    cls.lpszClassName=L"TetoDesk.QA.Close";
    cls.lpfnWndProc=[](HWND h,UINT m,WPARAM wp,LPARAM lp)->LRESULT {
        if(m==WM_CLOSE && GetWindowLongPtrW(h,GWLP_USERDATA)) {
            SetWindowLongPtrW(h,GWLP_USERDATA,2); // app has a reason to decline
            return 0;
        }
        return DefWindowProcW(h,m,wp,lp);
    };
    if(!RegisterClassW(&cls)) {check(false,"register isolated fixture");return;}
    auto make=[&](){
        HWND h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,cls.lpszClassName,L"QA",
                               WS_OVERLAPPEDWINDOW,0,0,90,90,nullptr,nullptr,inst,nullptr);
        return AppWindow{h,GetCurrentProcessId(),GetCurrentProcessId(),nullptr,L"QA"};
    };
    auto pump=[](HWND h){
        MSG msg{};
        while(IsWindow(h) && PeekMessageW(&msg,h,0,0,PM_REMOVE)) DispatchMessageW(&msg);
    };
    auto a=make(),b=make();
    if(a.valid() && b.valid()) {
        auto stale=a;
        stale.ownerPid++;
        check(taskbar::requestClose(stale)==CloseResult::Stale,"reject stale HWND/PID combination");
        EnableWindow(a.handle,FALSE);
        check(taskbar::requestClose(a)==CloseResult::Dialog,"disabled owner stays open during modal dialog");
        EnableWindow(a.handle,TRUE);
        auto deny=[](HWND,UINT,WPARAM,LPARAM)->BOOL {SetLastError(ERROR_ACCESS_DENIED);return FALSE;};
        check(taskbar::requestClose(a,deny)==CloseResult::Denied,"Windows refusal reported without retry");
        DockApp app;
        app.key=L"qa";
        app.windows.assign(24,b);
        app.windows.front()=a;
        SetWindowLongPtrW(a.handle,GWLP_USERDATA,1);
        dockCommand(app,DockVerb::Close,0);
        pump(a.handle);
        check(a.valid() && GetWindowLongPtrW(a.handle,GWLP_USERDATA)==2,"menu close honors application cancellation");
        auto &pk=winPeek;
        pk.visible=true;
        pk.appKey=app.key;
        pk.app=app;
        pk.z=1;
        pk.btns.down=A_PEEK_CLOSE;
        pk.btns.hits={{A_PEEK_CLOSE,0,0,24,24}};
        std::swap(app.windows.front(),app.windows.back());
        pk.syncIfOpen(app);
        check(pk.app.windows.front().handle==a.handle,"frozen target while snapshot changes under mouse");
        SetWindowLongPtrW(a.handle,GWLP_USERDATA,0);
        winPeekProc(a.handle,WM_LBUTTONUP,0,MAKELPARAM(12,12));
        bool intact=pk.app.windows.size()==24;
        pump(a.handle);pump(b.handle);
        check(intact && !a.valid() && b.valid(),"preview X closes correct window in 24-window group and waits for snapshot");
        pk.hide();pk.app={};
        dockCommand(app,DockVerb::Close,0);
        pump(b.handle);
        check(!b.valid(),"menu closes second fixture window");
    } else check(false,"create QA windows");
    if(a.valid()) DestroyWindow(a.handle);
    if(b.valid()) DestroyWindow(b.handle);
    UnregisterClassW(cls.lpszClassName,inst);
}

void customWallpaperQa() {
    const auto old = p;
    const int oldPage = page, oldChoice = choice;
    const auto file = videoMgr.extractDir() + L"\\Neon Tokyo.png";
    check(writeData(file, resource(103)), "make isolated image for wallpaper removal");
    p.bg = 4;
    importArt(file);
    check(choice == CUSTOM_BG && p.custom == file && thumb[CUSTOM_BG], "import test image for preview");
    useAction(A_REMOVE_WALLPAPER,STUDIO); // confirm() declines in a test build
    check(p.custom == file && choice == CUSTOM_BG && p.bg == 4 && thumb[CUSTOM_BG],
          "cancel keeps imported wallpaper and original desktop");
    videoMgr.pendingConvert.valid = true;
    bool deferred = !removeCustomWallpaper(file);
    videoMgr.pendingConvert.valid = false;
    check(deferred && !removeCustomWallpaper(L"previous.gif") && p.custom == file,
          "queued conversion and changed path block stale removal");
    toastEnd = 0;
    motion.snapHero(choice);
    Surface s(DW,DH);
    Buttons b;
    auto draw = [&](int tab) {
        page = tab;
        motion.snapPage(tab);
        C c(s.bitmap.get(),1,&b,ink,STUDIO);
        studioDraw(c);
    };
    auto hasRemove = [&] {
        return std::any_of(b.hits.begin(),b.hits.end(),[](auto &h){return h.id == A_REMOVE_WALLPAPER;});
    };
    for (int lang=0;lang<2;++lang) for (int day=0;day<2;++day) {
        p.language=lang; english.store(lang!=0); p.light=day;
        draw(1);
        check(b.detect(1032,325)==A_SELECT+CUSTOM_BG && b.detect(631,252)==A_REMOVE_WALLPAPER &&
              b.detect(805,252)==A_APPLY && b.detect(957,252)==A_IMPORT, "custom card, remove, apply and import targets");
        if (lang==day) checkPng(s.bitmap.get(),qa+(lang?L"EN-light-Custom.png":L"RU-dark-Custom.png"));
        draw(0);
        check(b.detect(510,400)==A_REMOVE_WALLPAPER && b.detect(362,400)==A_APPLY, "remove custom from Studio preview");
    }
    commands::query=L"удалить свои"; commands::filter();
    check(commands::items.size()==1 && commands::items[0].id==A_REMOVE_WALLPAPER,"search for imported wallpaper removal");
    choice = 2;
    draw(1);
    check(!hasRemove() && b.detect(1032,325)==A_SELECT+CUSTOM_BG, "built-ins have no remove button, custom card stays reachable");
    choice = CUSTOM_BG;
    check(removeCustomWallpaper(file) && p.custom.empty() && choice==4 && p.bg==4 &&
          !thumb[CUSTOM_BG] && motion.heroFrom==4 && PathFileExistsW(file.c_str()),
          "remove preview only, keep desktop and image file");
    draw(1);
    commands::filter();
    check(!hasRemove() && b.detect(1032,325)==A_SELECT+5 && commands::items.empty(), "empty slot hides card and command");
    commands::query.clear(); commands::filter();
    importArt(file);
    check(p.custom==file && thumb[CUSTOM_BG] && removeCustomWallpaper(file),"reimport original image after removal");

    const auto movie = videoMgr.resolveSlotPath(1);
    importArt(movie);
    p.bg = CUSTOM_BG;
    motion.snapHero(choice);
    draw(0);
    check(b.detect(360,400)==A_REMOVE_WALLPAPER && p.custom==movie && videoMgr.hasVideo(CUSTOM_BG),
          "active imported video has remove button");
    videoMgr.sync(true,CUSTOM_BG,false,true,CUSTOM_BG,false,false);
    auto &desk = videoMgr.desk;
    bool playing = until(4000,[&]{return desk.frameSeq.load()>0;});
    check(removeCustomWallpaper(movie) && choice==0 && p.bg==0 && !videoMgr.posters[CUSTOM_BG] &&
          videoMgr.posterSrc[CUSTOM_BG].empty() && !videoMgr.hasVideo(CUSTOM_BG) && PathFileExistsW(movie.c_str()),
          "remove active video, release custom caches, keep original MP4");
    check(playing && desk.stopFlag.load() && desk.close(4000) && !desk.thread && desk.path.empty(),
          "removing playing wallpaper stops decoder and releases the file");
    p.custom=videoMgr.extractDir()+L"\\missing-image.png"; choice=CUSTOM_BG;
    draw(1);
    check(customImageRetry && b.detect(631,252)==A_REMOVE_WALLPAPER && removeCustomWallpaper(p.custom) &&
          !customImageRetry,"unavailable image stays removable without reading it every frame");
    p.custom=L"missing.gif"; p.bg=CUSTOM_BG; choice=3; p.wpePass=1; p.wall=0;
    check(removeCustomWallpaper(L"missing.gif") && choice==3 && p.bg==0 && p.wpePass && !p.wall,
          "forget unavailable GIF without changing wallpaper mode or unrelated preview");
    p=old; english.store(p.language!=0); page=oldPage; choice=oldChoice;
    motion.snapPage(page); motion.snapHero(choice); toastEnd=0;
}

void wallpaperLibraryQa() {
    auto old=p;
    const auto oldIni=ini;
    const int oldPage=page,oldChoice=choice;
    const auto dir=videoMgr.extractDir()+L"\\library-test";
    CreateDirectoryW(dir.c_str(),nullptr);
    const auto db=dir+L"\\library.v1.txt";
    ini=dir+L"\\library-test.ini";
    DeleteFileW(db.c_str());
    BYTE bom[]={0xff,0xfe};
    check(writeData(ini,{bom,2}),"library isolated prefs");
    const auto movie=videoMgr.resolveSlotPath(4), movieB=videoMgr.resolveSlotPath(3);
    p=Pref{};p.custom=movie;p.bg=choice=CUSTOM_BG;
    check(wallLib::open(db) && wallLib::size()==1 && wallLib::selectedOnDesk(),"library migrates old active path");
    vector<wstring> batchFiles;
    const wchar_t *names[]={L"Токио",L"Sunset",L"Ночной сигнал",L"Machine Love",L"Teto",L"Rhythm"};
    for(int i=0;i<16;++i){
        auto file=dir+L"\\"+names[i%6]+(i<6?wstring():L" "+num(i+1))+L".png";
        auto pic=fromData(resource(101+i%6),540);
        if(pic && savePNG(pic.get(),file)) batchFiles.push_back(file);
    }
    batchFiles.insert(batchFiles.begin()+min(size_t(3),batchFiles.size()),movieB);
    auto again=batchFiles.front();
    CharUpperBuffW(again.data(),DWORD(again.size()));
    batchFiles.push_back(again);
    vector<wchar_t> entries;
    for(auto &file:batchFiles) entries.insert(entries.end(),file.c_str(),file.c_str()+file.size()+1);
    entries.push_back(0);
    auto block=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(DROPFILES)+entries.size()*sizeof(wchar_t));
    if(auto *drop=static_cast<DROPFILES*>(GlobalLock(block))) {
        drop->pFiles=sizeof(DROPFILES); drop->fWide=TRUE;
        memcpy(drop+1,entries.data(),entries.size()*sizeof(wchar_t));
        GlobalUnlock(block);
        page=1;
        drops(reinterpret_cast<HDROP>(block),STUDIO);
    } else check(false,"allocate file drop");
    check(wallLib::size()==18 && wallLib::find(again)==1 &&
          p.custom==batchFiles[0],"library batch over 12 files, no duplicate on different case");
    check(!wallLib::selectedOnDesk() && wallLib::desktopSlot()==wallLib::deskSlot &&
          videoMgr.resolveSlotPath(wallLib::desktopSlot())==movie && !videoMgr.hasVideo(choice),
          "preview image leaves current desktop video intact");
    page=1;motion.snapPage(1);motion.snapHero(choice);
    toastEnd=0;
    Surface s(DW,DH); Buttons b;
    auto draw=[&](){C c(s.bitmap.get(),1,&b,ink,STUDIO);studioDraw(c);};
    auto ready=[&]() {
        for(int i=0;i<wallLib::perPage && wallLib::first+i<wallLib::size();++i) {
            bool done=false;
            if(!wallLib::thumbs.get(i,done) || !done) return false;
        }
        return true;
    };
    draw();
    check(until(8000,ready),"library first page thumbnails ready without opening more players");
    for(int lang=0;lang<2;++lang){
        english.store(lang!=0);p.light=p.language=lang;
        draw();
        check(b.detect(CX+40,441)==A_LIBRARY_ITEM && b.detect(CX+700,641)==A_LIBRARY_ITEM+7 &&
              b.detect(1070,380)==A_LIBRARY_NEXT && b.detect(710,30)==A_LIBRARY &&
              b.detect(625,250)==A_REMOVE_WALLPAPER,"library visible hit targets");
        checkPng(s.bitmap.get(),qa+(lang?L"EN-light-Library.png":L"RU-dark-Library.png"));
    }
    useAction(A_LIBRARY_NEXT,STUDIO);draw();
    useAction(A_LIBRARY_NEXT,STUDIO);draw();
    check(wallLib::first==16 && until(6000,ready) && b.detect(CX+520,441)!=A_LIBRARY_ITEM+2,
          "fast page changes discard stale thumbnails, last page only shows two cards");
    useAction(A_LIBRARY_ITEM+1,STUDIO);
    check(wallLib::current()==BUILTIN_BG+17,"select last card by reusable action id");
    stepScene(1);
    bool wrapped=choice==0;
    stepScene(-1);
    check(wrapped && choice==CUSTOM_BG && p.custom==wallLib::files.back(),"library navigation wraps across built-ins");
    useAction(A_LIBRARY_BACK,STUDIO);useAction(A_LIBRARY_BACK,STUDIO);
    useAction(A_LIBRARY_ITEM+4,STUDIO);
    check(p.custom==movieB && videoMgr.resolveSlotPath(choice)==movieB && videoMgr.resolveSlotPath(wallLib::desktopSlot())==movie,
          "two different user videos resolve independently");
    videoMgr.sync(true,wallLib::desktopSlot(),false,true,choice,false,false);
    auto &desk=videoMgr.desk;
    auto &prev=videoMgr.uiPreview;
    bool playing=until(6000,[&]{return desk.frameSeq.load() && prev.frameSeq.load();});
    check(playing && desk.path==movie && prev.path==movieB,"desktop and preview decode distinct library videos");
    testing=false;settings(true);p=Pref{};settings(false);testing=true;
    check(wallLib::open(db) && p.custom==movie && p.applied==movie && wallLib::size()==18,
          "restarting while previewing another file restores the applied scene");
    browseScene(BUILTIN_BG+4);
    auto deskHandle=desk.thread;
    check(removeCustomWallpaper(movieB) && desk.isOpen() && desk.thread==deskHandle && p.custom==movie &&
          p.bg==CUSTOM_BG && wallLib::size()==17 && wallLib::find(movieB)==-1 && PathFileExistsW(movieB.c_str()),
          "deleting preview preserves running desktop, other entries and source file");
    prev.close(INFINITE);desk.close(INFINITE);
    check(removeCustomWallpaper(movie) && p.bg==0 && choice==0 && wallLib::size()==16 &&
          wallLib::open(db) && wallLib::find(movie)<0,"active deletion falls back without erasing the other 16 entries");
    browseScene(BUILTIN_BG+1);
    wallLib::apply();
    auto image=p.custom;
    browseScene(BUILTIN_BG+2);
    check(wallLib::pathFor(wallLib::desktopSlot())==image && p.custom!=image &&
          artwork(wallLib::desktopSlot(),256) && artwork(CUSTOM_BG,256),"preview image independent from applied custom image");
    int start=wallLib::size();
    for(int i=0;i<5000;++i)wallLib::append(dir+L"\\обои "+num(i)+L".png");
    check(wallLib::saveAdded(start) && wallLib::open(db) && wallLib::size()==5016 &&
          wallLib::find(dir+L"\\обои 4999.png")==5015,"library persists 5016 paths beyond INI limits");
    commands::query=L"ОБОИ 4999";commands::filter();commands::visible=true;
    bool found=commands::items.size()==1 && commands::items[0].wallpaper==5015;
    if(found)useAction(commands::first,STUDIO);
    check(found && wallLib::visible && wallLib::first==5008 && wallLib::current()==BUILTIN_BG+5015,
          "Ctrl+K Unicode filename search opens last page, even for an unavailable file");
    commands::query.clear();commands::visible=false;commands::filter();
    auto previous=wallLib::storeFile;
    wallLib::storeFile=dir+L"\\not-a-directory\\blocked";
    int n=wallLib::size();
    wallLib::append(dir+L"\\extra.jpg");
    check(!wallLib::saveAdded(n) && wallLib::size()==n && !wallLib::erase(1) &&
          wallLib::size()==n,"failed library write rolls back add and remove");
    wallLib::storeFile=previous;
    wallLib::thumbs.stop();
    check(!wallLib::thumbs.thread && !wallLib::thumbs.wake,"library worker closes and frees visible thumbnails");
    check(writeData(db,{bom,2}) && wallLib::open(db) && wallLib::size()==0 && p.custom.empty() && p.bg==0,
          "empty library takes precedence over a stale INI");
    page=1;choice=0;english.store(false);p.light=p.language=0;
    wallLib::visible=true;
    draw();
    check(b.detect(CX+410,590)==A_IMPORT && b.detect(710,30)==A_LIBRARY,
          "empty library has a file picker and a return path to effects");
    checkPng(s.bitmap.get(),qa+L"RU-dark-Library-empty.png");
    check(importWallpapers({batchFiles.front()}) && removeCustomWallpaper(batchFiles.front()) &&
          wallLib::open(db) && !wallLib::size() && PathFileExistsW(batchFiles.front().c_str()),
          "adding then deleting last record leaves a persistent empty library");
    wallLib::files.clear();wallLib::index.clear();wallLib::visible=false;wallLib::first=0;wallLib::storeFile.clear();
    videoMgr.forgetCustom(true,true);thumb[CUSTOM_BG].reset();customImageRetry=0;
    ini=oldIni;p=old;page=oldPage;choice=oldChoice;english.store(p.language!=0);
    motion.snapPage(page);motion.snapHero(choice);toastEnd=0;
}

void musicOverlayLayoutQa() {
    const auto savedPref = p;
    const auto savedIni = ini;
    const int savedPage = page, savedChoice = choice;
    const bool savedPaused = paused;
    const auto savedScreen = displays::active;
    const auto savedArea = area;
    const int savedSw = sw, savedSh = sh;
    const float savedDs = ds;

    // 1. Stage A geometry: 16:9, 21:9, vertical, negative multi-monitor, 100% immutability.
    {
        MusicPlacement sat{35, 45, 10000, 10000};
        auto r2560 = musicLayout::toPixelRect(musicLayout::computeRect(0.f, 0.f, 2560.f, 1440.f, sat));
        auto rNeg = musicLayout::toPixelRect(musicLayout::computeRect(-2560.f, 0.f, 2560.f, 1440.f, sat));
        auto r219 = musicLayout::toPixelRect(musicLayout::computeRect(0.f, 0.f, 3440.f, 1440.f, sat));
        auto rVert = musicLayout::toPixelRect(musicLayout::computeRect(0.f, 0.f, 1080.f, 1920.f, {15, 100, 0, 10000}));
        auto rFull = musicLayout::toPixelRect(musicLayout::computeRect(-1920.f, -250.f, 1920.f, 1080.f, {100, 100, 2345, 6789}));
        int px100 = 2345, py100 = 6789;
        musicLayout::posFromTopLeft(0.f, 0.f, 2560.f, 1440.f, 100.f, 200.f, 100, px100, py100);
        int pxInv = 0, pyInv = 0;
        musicLayout::posFromTopLeft(-2560.f, 0.f, 2560.f, 1440.f, -896.f, 936.f, 35, pxInv, pyInv);
        check(r2560.left == 1664 && r2560.top == 936 && (r2560.right - r2560.left) == 896 && (r2560.bottom - r2560.top) == 504 &&
                  rNeg.left == -896 && rNeg.top == 936 && (rNeg.right - rNeg.left) == 896 &&
                  r219.right == 3440 && r219.bottom == 1440 &&
                  rVert.left == 0 && rVert.bottom == 1920 && (rVert.right - rVert.left) == 162 &&
                  rFull.left == -1920 && rFull.top == -250 && rFull.right == 0 && rFull.bottom == 830 &&
                  px100 == 2345 && py100 == 6789 && pxInv == 10000 && pyInv == 10000,
              "musicLayout geometry across 16:9, 21:9, vertical, negative monitor and 100% immutability");

        // Stage D signed drag delta on negative-X monitor & clamping.
        RECT negMon{-2560, -120, 0, 1320};
        MusicPlacement start{35, 45, 5000, 5000};
        auto moved = musicDrag::applyDragDelta(negMon, start, {-1280, 600}, {-448, 1068});
        auto clamped = musicDrag::applyDragDelta(negMon, start, {-1280, 600}, {5000, -5000});
        check(moved.posX == 10000 && moved.posY == 10000 && clamped.posX == 10000 && clamped.posY == 0,
              "musicDrag signed virtual-desktop drag delta and clamping");
    }

    {
        wstring iniPath = qa + L"Audit-settings-copy.ini";
        wchar_t absolute[MAX_PATH]{};
        DWORD length = GetFullPathNameW(iniPath.c_str(), MAX_PATH, absolute, nullptr);
        iniPath = (length > 0 && length < MAX_PATH) ? absolute : L"";
        bool saved = false;
        if (!iniPath.empty()) {
            DeleteFileW(iniPath.c_str());
            wstring profile = L"city=Казань";
            profile.push_back(L'\0');
            bool first = writeSettingsSection(iniPath, profile) &&
                         WritePrivateProfileStringW(L"Other", L"title", L"東京", iniPath.c_str());
            profile = L"city=Санкт-Петербург";
            profile.push_back(L'\0');
            bool second = writeSettingsSection(iniPath, profile);
            wchar_t city[64]{}, other[64]{};
            GetPrivateProfileStringW(L"Teto", L"city", L"", city, 64, iniPath.c_str());
            GetPrivateProfileStringW(L"Other", L"title", L"", other, 64, iniPath.c_str());
            saved = first && second && wstring(city) == L"Санкт-Петербург" && wstring(other) == L"東京";
            DeleteFileW(iniPath.c_str());
        }
        check(saved, "atomic preferences preserve Unicode and unrelated INI sections");
    }

    // 2. Stage A INI serialization: clean install, legacy INI without music keys, corrupted/out-of-range values, all 11 scenes round-trip.
    {
        check(musicLayout::parseStrictInt(L"45", 100, 0, 100) == 45 &&
                  musicLayout::parseStrictInt(L" 0 ", 100, 0, 100) == 0 &&
                  musicLayout::parseStrictInt(L"abc", 100, 0, 100) == 100 &&
                  musicLayout::parseStrictInt(L"45px", 100, 0, 100) == 100 &&
                  musicLayout::parseStrictInt(L"-50", 100, 15, 100) == 15 &&
                  musicLayout::parseStrictInt(L"999", 100, 15, 100) == 100 &&
                  musicLayout::parseStrictInt(L"", 5000, 0, 10000) == 5000,
              "musicLayout strict INI integer parsing and clamping");

        wchar_t path[MAX_PATH]{};
        DWORD n = GetFullPathNameW((qa + L"music-layout-qa.ini").c_str(), MAX_PATH, path, nullptr);
        BYTE bom[] = {0xff, 0xfe};
        if (n && n < MAX_PATH && writeData(path, {bom, 2})) {
            // Legacy INI without any music* keys
            WritePrivateProfileStringW(L"Teto", L"bg", L"2", path);
            WritePrivateProfileStringW(L"Teto", L"opacity", L"77", path);
            Pref legacyPref;
            musicLayout::loadFromIni(legacyPref, path);
            bool legacyDefaults = true;
            for (int i = 0; i < MUSIC_SCENES; ++i) legacyDefaults &= legacyPref.musicLayout[i].isDefault();

            // Corrupted and out-of-range values
            WritePrivateProfileStringW(L"Teto", L"music2Size", L"notanumber", path);
            WritePrivateProfileStringW(L"Teto", L"music2Opacity", L"-12", path);
            WritePrivateProfileStringW(L"Teto", L"music2X", L"99999", path);
            WritePrivateProfileStringW(L"Teto", L"music2Y", L"50px", path);
            Pref corruptPref;
            musicLayout::loadFromIni(corruptPref, path);
            bool corruptSafe = corruptPref.musicLayout[2].sizePct == 100 &&
                               corruptPref.musicLayout[2].opacityPct == 0 &&
                               corruptPref.musicLayout[2].posX == 10000 &&
                               corruptPref.musicLayout[2].posY == 5000;

            // Round-trip all 11 independent scenes through full settings(true) / settings(false)
            ini = path;
            testing = false;
            p = Pref{};
            p.opacity = 79;
            p.intensity = 61;
            for (int i = 0; i < MUSIC_SCENES; ++i) {
                p.musicLayout[i] = {15 + i * 8, i * 10, i * 1000, 10000 - i * 1000};
            }
            p.musicLayout[2] = {35, 45, 10000, 10000};
            settings(true);
            p = Pref{};
            settings(false);
            testing = true;
            bool all11Ok = (p.opacity == 79 && p.intensity == 61 &&
                            p.musicLayout[2] == MusicPlacement{35, 45, 10000, 10000} &&
                            p.musicLayout[0] == MusicPlacement{15, 0, 0, 10000} &&
                            p.musicLayout[10] == MusicPlacement{95, 100, 10000, 0});
            DeleteFileW(path);
            check(legacyDefaults && corruptSafe && all11Ok,
                  "musicLayout INI legacy defaults, corruption recovery, and 11-scene round-trip");
        } else {
            check(false, "create isolated music-layout-qa.ini");
        }
    }

    // 3. Stage B rendering & single-pass opacity on final composited pixels (Saturn 100%, 35%/45%, 0%, Aurora overlay, Globe).
    {
        p = savedPref;
        paused = false;
        p.overlays = 1;
        p.effect = 5;
        p.mode = 2; // Saturn
        const int W = 640, H = 360;
        const float T = 3.6f;

        // 100/100/5000/5000 must match raw visual() pixel-for-pixel.
        Surface rawFull(W, H), overlayFull(W, H);
        p.musicLayout[2] = MusicPlacement{};
        { C c(rawFull.bitmap.get(), 1.f, nullptr, 0, FX); visual(c, 2, 0, 0, float(W), float(H), T, true, true); }
        { C c(overlayFull.bitmap.get(), 1.f, nullptr, 0, FX); ambient(c, 5, 0, 0, float(W), float(H), T, true); }
        bool fullExact = memcmp(rawFull.data, overlayFull.data, size_t(W) * H * 4) == 0;

        // Bright wallpaper background: verify 0% leaves background byte-identical; 35%/45% makes Saturn center translucent!
        Surface bgOnly(W, H), bgZero(W, H), bgHalf(W, H), bgOpaqueSmall(W, H);
        auto fillBrightBg = [&](Surface &s) {
            C c(s.bitmap.get(), 1.f, nullptr, 0, FX);
            c.fade(0, 0, float(W), float(H), 0, 0xfff0f4fc, 0xffd8e4f8, true);
        };
        fillBrightBg(bgOnly);
        fillBrightBg(bgZero);
        fillBrightBg(bgHalf);
        fillBrightBg(bgOpaqueSmall);

        MusicPlacement mpZero{35, 0, 10000, 10000};
        MusicPlacement mpHalf{35, 45, 10000, 10000};
        MusicPlacement mpSolid{35, 100, 10000, 10000};
        { C c(bgZero.bitmap.get(), 1.f, nullptr, 1, FX); drawMusicOverlay(c, 2, 0, 0, float(W), float(H), T, true, mpZero); }
        { C c(bgHalf.bitmap.get(), 1.f, nullptr, 1, FX); drawMusicOverlay(c, 2, 0, 0, float(W), float(H), T, true, mpHalf); }
        { C c(bgOpaqueSmall.bitmap.get(), 1.f, nullptr, 1, FX); drawMusicOverlay(c, 2, 0, 0, float(W), float(H), T, true, mpSolid); }

        bool zeroExact = memcmp(bgOnly.data, bgZero.data, size_t(W) * H * 4) == 0;
        // Top-left quadrant outside bottom-right 35% Saturn must stay 100% untouched wallpaper.
        bool outsideUntouched = true;
        for (int y = 0; y < H / 2 && outsideUntouched; ++y)
            for (int x = 0; x < W / 2; ++x)
                if (memcmp(bgOnly.data + 4 * (size_t(y) * W + x), bgHalf.data + 4 * (size_t(y) * W + x), 4) != 0) {
                    outsideUntouched = false;
                    break;
                }
        // Sample Saturn sphere center inside bottom-right 35% rect: 45% opacity must blend visibly between bgOnly and bgOpaqueSmall!
        auto sr = musicLayout::computeRect(0.f, 0.f, float(W), float(H), mpHalf);
        int scx = int(sr.x + sr.w * 0.5f), scy = int(sr.y + sr.h * 0.5f);
        auto lumaAt = [&](const Surface &s, int cx, int cy) {
            double sum = 0; int cnt = 0;
            for (int dy = -6; dy <= 6; ++dy)
                for (int dx = -6; dx <= 6; ++dx) {
                    const BYTE *px = s.data + 4 * (size_t(cy + dy) * W + (cx + dx));
                    sum += 0.114 * px[0] + 0.587 * px[1] + 0.299 * px[2];
                    ++cnt;
                }
            return sum / max(1, cnt);
        };
        double lBg = lumaAt(bgOnly, scx, scy);
        double lSolid = lumaAt(bgOpaqueSmall, scx, scy);
        double lHalf = lumaAt(bgHalf, scx, scy);
        // At 45% opacity, lHalf should sit squarely between lSolid (dark/colored planet) and lBg (bright background)!
        bool halfBlended = (lBg > 200.0 && lSolid < lBg - 30.0 && lHalf > lSolid + 15.0 && lHalf < lBg - 10.0);

        // Premultiplied BGRA single-pass software fallback scales all 4 channels equally once.
        Surface swTest(16, 16);
        { C c(swTest.bitmap.get(), 1.f, nullptr, 0, FX); c.box(0, 0, 16, 16, 0, 0xffc86432); }
        musicLayout::scalePremulBgraAlpha(swTest.data, 16, 16, 16 * 4, 0.5f);
        bool premulOk = abs(int(swTest.data[3]) - 128) <= 1 && abs(int(swTest.data[2]) - 100) <= 1 &&
                        abs(int(swTest.data[1]) - 50) <= 1 && abs(int(swTest.data[0]) - 25) <= 1;

        // Non-DComp ULW SourceConstantAlpha hook verification + no alpha bleed to non-music effects.
        BYTE capturedAlpha = 0;
        auto prevHook = gPresentHook;
        gPresentHook = [](int, HWND, int, int, const Surface &) -> bool { return true; };
        swTest.present(nullptr, 0, 0, FX, 115);
        capturedAlpha = gLastPresentAlpha;
        swTest.present(nullptr, 0, 0, WALL, 255);
        BYTE wallAlpha = gLastPresentAlpha;
        gPresentHook = prevHook;

        // 0% opacity disables desktop FX scheduling without altering particlesEnabled() or non-music modes.
        p.effect = 5; p.mode = 2; p.musicLayout[2] = mpZero;
        bool zeroHidesDeskFx = !desktopEffectActive() && particlesEnabled();
        p.effect = 4; // Aurora
        bool auroraStillActive = desktopEffectActive();
        // Music Aurora (fx=5, mode=4) stays transparent overlay (no opaque night sky!).
        p.effect = 5; p.mode = 4; p.musicLayout[4] = {60, 100, 5000, 5000}; p.intensity = 50;
        Surface musAur(320, 180);
        { C c(musAur.bitmap.get(), 1.f, nullptr, 0, FX); ambient(c, 5, 0, 0, 320, 180, T, true); }
        double aurCornerA = musAur.data[3]; // top-left outside 60% centered box MUST be 0!
        double aurBotA = 0;
        for (int x = 0; x < 320; ++x) aurBotA += musAur.data[4 * (175 * 320 + x) + 3];
        aurBotA /= 320.0;

        logTest("Saturn luma bg=%.1f solid=%.1f half45=%.1f ulwA=%u/%u aurCorner=%.0f aurBot=%.1f",
                lBg, lSolid, lHalf, unsigned(capturedAlpha), unsigned(wallAlpha), aurCornerA, aurBotA);
        check(fullExact && zeroExact && outsideUntouched && halfBlended && premulOk &&
                  capturedAlpha == 115 && wallAlpha == 255 && zeroHidesDeskFx && auroraStillActive &&
                  aurCornerA == 0.0 && aurBotA < 2.0,
              "Stage B final composited opacity, 100% identity, 0% clean clear, ULW alpha, and Music Aurora transparency");

        // Save comparative Saturn Before (100%/100%) vs After (35%/45% bottom-right) visual QA PNG on real wallpaper!
        const int cw = 640, ch = 360;
        Surface cmp(cw * 2 + 16, ch);
        auto wp = artwork(4, 1280);
        {
            C c(cmp.bitmap.get(), 1.f, nullptr, 0xff0d0e13, FX);
            c.day = false;
            for (int side = 0; side < 2; ++side) {
                float ox = float(side * (cw + 16));
                if (wp) studioRaster::photo(c, wp.get(), ox, 0, float(cw), float(ch), 0.f);
                MusicPlacement mp = side == 0 ? MusicPlacement{100, 100, 5000, 5000}
                                              : MusicPlacement{35, 45, 10000, 10000};
                drawMusicOverlay(c, 2, ox, 0, float(cw), float(ch), T, true, mp);
                c.box(ox + 12, 12, 232, 28, 7, 0xcc0d0e13, 0x30ffffff);
                c.tx(side == 0 ? L"До · Сатурн 100% / 100%" : L"После · Сатурн 35% / 45% (низ-право)",
                     ox + 20, 12, 218, 28, 12.f, 0xffffffff, 1);
            }
        }
        checkPng(cmp.bitmap.get(), qa + L"Saturn-before-after.png");
    }

    // 4. Stage B DComp WallCompositor fxEff opacity lifecycle (when DComp available on host).
    if (compositor.ready || compositor.init()) {
        HWND probe = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP,
                                     L"STATIC", L"", WS_POPUP, -20000, -20000, 128, 72, nullptr, nullptr, inst, nullptr);
        if (probe) {
            WallCompositor wc;
            bool bound = wc.bind(probe, 128, 72);
            bool hasEff = wc.hasFxOpacityEffect();
            bool set45 = wc.setFxOpacity(0.45f) && fabsf(wc.currentFxOpacity() - 0.45f) < 0.002f;
            wc.clearFx();
            bool reset1 = fabsf(wc.currentFxOpacity() - 1.f) < 0.002f;
            wc.reset();
            DestroyWindow(probe);
            check(bound && (!hasEff || (set45 && reset1)), "WallCompositor fxEff applies opacity and resets on clearFx");
        }
    }

    // 5. Stage C & D: Studio editor RU/EN dark/light UI, draft isolation, FACE switch safety, 20 cycles GDI/USER & no extra decoder.
    {
        p = savedPref;
        paused = false;
        p.effect = 5;
        p.mode = 2;
        p.musicLayout[2] = {100, 100, 5000, 5000};
        displays::active = {nullptr, {0, 0, 2560, 1440}, {0, 0, 2560, 1400}, L"qa", 1.f, true, 75};
        area = displays::active.work; sw = 2560; sh = 1440; ds = 1.f;

        // Verify entry button on normal musicPage + editor UI in RU/EN & dark/light
        bool uiOk = true;
        for (int lang = 0; lang < 2; ++lang) for (int day = 0; day < 2; ++day) {
            p.language = lang; english.store(lang != 0); p.light = day;
            page = 4; motion.snapPage(4);
            musicEditor.open = false;
            Surface s(DW, DH);
            Buttons b;
            { C c(s.bitmap.get(), 1.f, &b, ink, STUDIO); studioDraw(c); }
            uiOk &= (b.detect(float(CX + 3 * 208 + 80), 374.f) == A_MUSIC_WALL &&
                     b.detect(float(CX + 3 * 208 + 182), 374.f) == A_MUSIC_EDIT);

            openMusicEditor(2);
            musicEditor.draft = {35, 45, 10000, 10000};
            { C c(s.bitmap.get(), 1.f, &b, ink, STUDIO); studioDraw(c); }
            auto hasId = [&](int id) {
                return std::any_of(b.hits.begin(), b.hits.end(), [id](const Hit &h) { return h.id == id; });
            };
            uiOk &= hasId(A_MUSIC_MOCKUP) && hasId(A_MUSIC_SIZE) && hasId(A_MUSIC_OPACITY) &&
                    hasId(A_MUSIC_ALIGN) && hasId(A_MUSIC_ALIGN + 8) &&
                    hasId(A_MUSIC_CENTER) && hasId(A_MUSIC_RESET) && hasId(A_MUSIC_DESK_MOVE) &&
                    hasId(A_MUSIC_CANCEL) && hasId(A_MUSIC_DONE);
            if (lang == day)
                checkPng(s.bitmap.get(), qa + (lang ? L"EN-light-MusicEditor.png" : L"RU-dark-MusicEditor.png"));
            cancelMusicEditor();
        }
        p.language = 0; english.store(false); p.light = 0;

        // Draft isolation + FACE switch while editor open must NOT corrupt scene 3!
        openMusicEditor(2);
        musicEditor.draft = {35, 45, 10000, 10000};
        useAction(A_VISNEXT, FACE); // switches p.mode to 3 externally
        bool modeLocked = musicEditor.open && musicEditor.mode == 2 &&
                          p.musicLayout[2].isDefault() && p.musicLayout[3].isDefault();
        commitMusicEditor();
        bool committedRight = !musicEditor.open && p.musicLayout[2] == MusicPlacement{35, 45, 10000, 10000} &&
                              p.musicLayout[3].isDefault() && !musicEditor.scratch.bitmap;
        check(uiOk && modeLocked && committedRight,
              "Studio Music Editor RU/EN dark/light targets, draft isolation and FACE switch safety");

        // Slider normalization (15..100% size, true 0..100% opacity) & Ctrl+K discoverability
        {
            Surface s(DW, DH);
            Buttons b;
            openMusicEditor(2);
            { C c(s.bitmap.get(), 1.f, &b, ink, STUDIO); studioDraw(c); }
            auto findHit = [&](int id) -> const Hit * {
                for (const auto &h : b.hits) if (h.id == id) return &h;
                return nullptr;
            };
            const Hit *hs = findHit(A_MUSIC_SIZE);
            const Hit *ho = findHit(A_MUSIC_OPACITY);
            bool sliderOk = hs && ho;
            if (sliderOk) {
                adjust(b, A_MUSIC_SIZE, hs->x + 4.f, false);
                int szMin = musicEditor.draft.sizePct;
                adjust(b, A_MUSIC_SIZE, hs->x + hs->w - 4.f, false);
                int szMax = musicEditor.draft.sizePct;
                adjust(b, A_MUSIC_OPACITY, ho->x + 4.f, false);
                int opMin = musicEditor.draft.opacityPct;
                adjust(b, A_MUSIC_OPACITY, ho->x + ho->w - 4.f, false);
                int opMax = musicEditor.draft.opacityPct;
                sliderOk = (szMin == 15 && szMax == 100 && opMin == 0 && opMax == 100);
            }
            cancelMusicEditor();
            commands::query = L"сатурн"; commands::filter();
            bool cmdFound = std::any_of(commands::items.begin(), commands::items.end(),
                                        [](const auto &e) { return e.id == A_MUSIC_EDIT; });
            commands::query.clear(); commands::filter();
            check(sliderOk && cmdFound, "Music Editor sliders normalize 15..100% and 0..100% cleanly and Ctrl+K finds editor");
        }

        // 20 open -> slider -> align -> nudge -> cancel/done cycles: zero GDI/USER growth & zero second decoder!
        p.mode = 2;
        Surface s(DW, DH);
        Buttons b;
        // One warmup cycle before GuiCounts snapshot (matches dockResources pattern)
        openMusicEditor(2);
        musicEditor.draft = {35, 45, 5000, 5000};
        { C c(s.bitmap.get(), 1.f, &b, ink, STUDIO); studioDraw(c); }
        cancelMusicEditor();
        GuiCounts beforeCycles;
        bool cyclesOk = true;
        for (int i = 0; i < 20; ++i) {
            openMusicEditor(i % MUSIC_SCENES);
            musicEditor.draft = {35, 45, 5000, 5000};
            { C c(s.bitmap.get(), 1.f, &b, ink, STUDIO); studioDraw(c); }
            useAction(A_MUSIC_ALIGN + (i % 9), STUDIO);
            nudgeMusicDraft(100, -100);
            useAction(A_MUSIC_CENTER, STUDIO);
            if (i % 2 == 0) cancelMusicEditor();
            else {
                // Commit without disk write (testing==true skips settings write)
                commitMusicEditor();
            }
            cyclesOk &= !musicEditor.open && !musicEditor.scratch.bitmap && !videoMgr.uiPreview.thread;
        }
        GuiCounts afterCycles;
        logTest("MusicEditor 20 cycles GDI %lu -> %lu USER %lu -> %lu",
                beforeCycles.gdi, afterCycles.gdi, beforeCycles.user, afterCycles.user);
        check(cyclesOk && beforeCycles.same(afterCycles),
              "20 Music Editor cycles hold GDI/USER steady, free scratch, and spawn no second decoder");

        // Stage D direct desktop drag window lifecycle: start -> WM_CANCELMODE -> Esc -> clean destroy.
        {
            p.desk = p.wall = 1; p.wpePass = 0; p.effect = 5; p.mode = 2;
            p.musicLayout[2] = {35, 45, 5000, 5000};
            openMusicEditor(2);
            bool started = musicDrag::start();
            bool hasWindows = started && musicEditor.onDesktop &&
                              IsWindow(musicDrag::frameWnd) && IsWindow(musicDrag::ctrlWnd) &&
                              (GetWindowLongPtrW(musicDrag::frameWnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT);
            musicEditor.draft.posX = 9000;
            SendMessageW(musicDrag::ctrlWnd, WM_CANCELMODE, 0, 0);
            SendMessageW(musicDrag::ctrlWnd, WM_KEYDOWN, VK_ESCAPE, 0);
            bool tornDown = !musicEditor.onDesktop && !musicDrag::frameWnd && !musicDrag::ctrlWnd &&
                            !musicDrag::frameSurf.bitmap && !musicDrag::ctrlSurf.bitmap &&
                            musicEditor.draft.posX == 5000;
            cancelMusicEditor();
            check(hasWindows && tornDown, "Stage D desktop drag frame/control lifecycle, Esc revert, and clean teardown");
        }
    }

    musicEditor.open = false;
    musicEditor.onDesktop = false;
    musicEditor.releaseScratch();
    p = savedPref;
    ini = savedIni;
    page = savedPage;
    choice = savedChoice;
    paused = savedPaused;
    english.store(p.language != 0);
    displays::active = savedScreen;
    area = savedArea;
    sw = savedSw;
    sh = savedSh;
    ds = savedDs;
    motion.snapPage(page);
    motion.snapHero(choice);
    toastEnd = 0;
}

void notesWidgetCopyExpandQa() {
    const auto savedPref = p;
    const int savedFirst = agenda::firstTask;
    const bool savedInstant = motion.instant;
    const bool savedEng = english.load();

    notesAnim::close();
    notesAnim::copiedIdx = -1;
    notesAnim::copiedUntil = 0;
    notesAnim::lastCopiedText.clear();

    p.tasks.clear();
    p.done = 0;
    p.daily = 1;
    const wstring longRu = L"Проверить релиз TetoDesk 2.4.1: заметки должны раскрываться полностью без обрезания и копироваться в буфер обмена в один клик с плавной анимацией.";
    const wstring longEn = L"Verify TetoDesk 2.4.1 release: long notes expand smoothly with full multi-line wrapping, zero ellipsis clipping, and one-click animated clipboard copy.";
    p.tasks.push_back(longRu);
    p.tasks.push_back(L"Собрать релизный ZIP и проверить SHA256SUMS");
    p.tasks.push_back(L"Подготовить план на 2.5");
    agenda::firstTask = 0;
    p.language = 0;
    english.store(false);
    p.light = 0;
    motion.instant = true;

    // 1. Compact mode exposes checkbox, expand, copy, repeat, delete without dropping legacy controls
    {
        Surface s(widths[NOTES], heights[NOTES]);
        Buttons b;
        {
            C c(s.bitmap.get(), 1.f, &b, 0, NOTES);
            widget(c, NOTES, true);
        }
        auto has = [&](int id) {
            return std::any_of(b.hits.begin(), b.hits.end(), [id](const Hit &h) { return h.id == id; });
        };
        // Transparent widget must NOT use ClearType (alpha channel must stay smooth multi-level PARGB)
        bool seenAlpha[256]{};
        int midLevels = 0;
        const auto *px = reinterpret_cast<const uint32_t *>(s.data);
        for (int i = 0; i < s.w * s.h; ++i) {
            unsigned a = (px[i] >> 24) & 255u;
            if (a > 0 && a < 255 && !seenAlpha[a]) {
                seenAlpha[a] = true;
                ++midLevels;
            }
        }
        check(has(A_TODO) && has(A_EXPAND_TASK) && has(A_COPY_TASK) && has(A_REPEAT_TASK) &&
                  has(A_DELETE_TASK) && midLevels >= 16,
              "Notes compact list exposes expand/copy/repeat/delete and preserves smooth PARGB alpha");
    }

    // 2. Smooth animation progression (expand -> copy pulse -> collapse) when !motion.instant
    {
        motion.instant = false;
        int expH = computeExpandedNoteHeight(p.tasks[0]);
        useAction(A_EXPAND_TASK, NOTES);
        bool started = notesAnim::expandedIdx == 0 && notesCanvasHeight() == expH && expH > heights[NOTES];
        Ticks t0 = now();
        notesAnim::lastStepMs = t0;
        float prevT = notesAnim::expandT;
        bool progressed = false;
        for (int step = 1; step <= 40; ++step) {
            notesAnim::step(t0 + Ticks(step) * 16ULL);
            if (notesAnim::expandT > prevT) progressed = true;
            prevT = notesAnim::expandT;
        }
        bool reachedOpen = notesAnim::expandT >= 0.99f && notesAnim::visualHeight(heights[NOTES]) >= float(expH - 1);

        // Copy inside expanded card
        useAction(A_COPY_TASK, NOTES);
        bool copiedOk = notesAnim::lastCopiedText == longRu && notesAnim::copyPulse(0, now()) > 0.1f;

        // Verify expanded card hit targets + render side-by-side RU-dark visual QA PNG
        {
            int cw = widths[NOTES], ch = max(heights[NOTES], expH);
            Surface shot(cw * 2 + 36, ch + 32);
            Buttons bExp;
            {
                C c(shot.bitmap.get(), 1.f, nullptr, ink, STUDIO);
                c.day = false;
                // Left: compact list with active copy pulse
                {
                    auto st = c.g.Save();
                    c.g.TranslateTransform(12.f, 16.f);
                    int savedExp = notesAnim::expandedIdx, savedRen = notesAnim::renderIdx;
                    float savedT = notesAnim::expandT;
                    notesAnim::expandedIdx = -1; notesAnim::renderIdx = -1; notesAnim::expandT = 0.f;
                    widget(c, NOTES, true);
                    notesAnim::expandedIdx = savedExp; notesAnim::renderIdx = savedRen; notesAnim::expandT = savedT;
                    c.g.Restore(st);
                }
                // Right: fully expanded card with active Copied confirmation
                {
                    Surface expSurf(cw, ch);
                    {
                        C ec(expSurf.bitmap.get(), 1.f, &bExp, 0, NOTES);
                        widget(ec, NOTES, true);
                    }
                    c.img(expSurf.bitmap.get(), float(cw + 24), 16.f, float(cw), float(ch), 1.f, false);
                }
            }
            auto hasE = [&](int id) {
                return std::any_of(bExp.hits.begin(), bExp.hits.end(), [id](const Hit &h) { return h.id == id; });
            };
            checkPng(shot.bitmap.get(), qa + L"RU-dark-NotesExpanded.png");
            check(started && progressed && reachedOpen && copiedOk &&
                      hasE(A_COPY_TASK) && hasE(A_COLLAPSE_TASK) && hasE(A_TODO) &&
                      hasE(A_REPEAT_TASK) && hasE(A_DELETE_TASK),
                  "Notes expand/copy animation progresses smoothly and exposes full-card controls");
        }

        // Collapse smoothly back to compact height
        useAction(A_COLLAPSE_TASK, NOTES);
        Ticks t1 = now();
        notesAnim::lastStepMs = t1;
        for (int step = 1; step <= 45; ++step) notesAnim::step(t1 + Ticks(step) * 16ULL);
        bool collapsed = notesAnim::expandedIdx == -1 && notesAnim::expandT <= 0.002f &&
                         notesCanvasHeight() == heights[NOTES];

        // Light EN expanded render + erase safety
        p.language = 1; english.store(true); p.light = 1;
        p.tasks[0] = longEn;
        notesAnim::copiedIdx = -1; notesAnim::copiedUntil = 0;
        motion.instant = true;
        useAction(A_EXPAND_TASK, NOTES);
        {
            int cw = widths[NOTES], ch = notesCanvasHeight();
            Surface shot(cw + 24, ch + 24);
            {
                C c(shot.bitmap.get(), 1.f, nullptr, ink, STUDIO);
                c.day = true;
                c.box(0, 0, float(shot.w), float(shot.h), 0, ink);
                Surface expSurf(cw, ch);
                {
                    C ec(expSurf.bitmap.get(), 1.f, nullptr, 0, NOTES);
                    widget(ec, NOTES, true);
                }
                c.img(expSurf.bitmap.get(), 12.f, 12.f, float(cw), float(ch), 1.f, false);
            }
            checkPng(shot.bitmap.get(), qa + L"EN-light-NotesExpanded.png");
        }
        agenda::erase(p, 0);
        bool eraseSafe = notesAnim::expandedIdx == -1 && notesAnim::renderIdx == -1 &&
                         notesCanvasHeight() == heights[NOTES];
        // Also verify opaque Studio C sets opaque=true while transparent widget C sets opaque=false
        Surface opq(32, 32), trp(32, 32);
        bool opaqueFlagOk = false;
        {
            C co(opq.bitmap.get(), 1.f, nullptr, ink, STUDIO);
            C ct(trp.bitmap.get(), 1.f, nullptr, 0, NOTES);
            opaqueFlagOk = co.opaque && !ct.opaque;
        }
        check(collapsed && eraseSafe && opaqueFlagOk,
              "Notes collapse animation, erase index cleanup, and Studio ClearType opacity flag verified");
    }

    // 3. Calendar multi-note storage, 1-click delete, copy, full expand animation & 3-panel visual render
    {
        auto savedMonth = agenda::month;
        wstring savedNotes[32];
        for (int i = 0; i < 32; ++i) savedNotes[i] = agenda::notes[i];

        p.language = 0;
        english.store(false);
        p.light = 0;
        agenda::month = SYSTEMTIME{2026, 12, 2, 1, 0, 0, 0, 0};
        for (int i = 0; i < 32; ++i) agenda::notes[i].clear();

        // Storage round-trip: legacy single note, multi-note join/split, reliable delete (even repeated)
        wchar_t tmpDir[MAX_PATH]{};
        GetTempPathW(MAX_PATH, tmpDir);
        wstring calIni = wstring(tmpDir) + L"tetodesk-cal-qa.ini";
        DeleteFileW(calIni.c_str());
        SYSTEMTIME d29 = agenda::month;
        d29.wDay = 29;
        vector<wstring> multi = {
            L"Выпустить финальный релиз TetoDesk 2.4.1 на GitHub и проверить SHA256SUMS.txt после загрузки.",
            L"Накидать список фич для крупного апдейта 2.5",
            L"Записать короткий ролик с новыми заметками"
        };
        wstring packed = agenda::joinNotes(multi);
        bool ioOk = agenda::write(calIni, d29, packed) &&
                    agenda::splitNotes(agenda::read(calIni, d29)) == multi &&
                    agenda::write(calIni, d29, L"") &&
                    agenda::read(calIni, d29).empty() &&
                    agenda::write(calIni, d29, L""); // deleting absent key must still succeed
        DeleteFileW(calIni.c_str());

        // Populate 1, 2, 3 notes on different days for grid dots & drawer tests
        agenda::notes[10] = L"Одиночная старая заметка";
        agenda::notes[18] = agenda::joinNotes({L"Первая", L"Вторая"});
        agenda::notes[29] = packed;

        motion.instant = false;
        calAnim::closeDay();
        useAction(A_DAY + 29, CALENDAR);
        Ticks tc = now();
        calAnim::lastStepMs = tc;
        for (int step = 1; step <= 40; ++step) calAnim::step(tc + Ticks(step) * 16ULL);
        bool drawerOpened = calAnim::activeDay == 29 && calAnim::drawerT >= 0.99f;

        // Render 3-panel visual QA: Month Grid (multi-dots) | Day List (3 notes) | Full Expanded Note (copied)
        int cw = widths[CALENDAR];
        int expCalH = computeExpandedNoteHeight(multi[0], cw);
        int ch = max(heights[CALENDAR], expCalH);
        Surface calShot(cw * 3 + 48, ch + 32);
        Buttons bList, bSingle;
        {
            C c(calShot.bitmap.get(), 1.f, nullptr, ink, STUDIO);
            c.day = false;
            // Panel 1: Month grid with 1/2/3 dots
            {
                Surface s1(cw, heights[CALENDAR]);
                int sAct = calAnim::activeDay, sRen = calAnim::renderDay;
                float sDt = calAnim::drawerT;
                calAnim::activeDay = 0; calAnim::renderDay = 0; calAnim::drawerT = 0.f;
                { C g1(s1.bitmap.get(), 1.f, nullptr, 0, CALENDAR); widget(g1, CALENDAR, true); }
                calAnim::activeDay = sAct; calAnim::renderDay = sRen; calAnim::drawerT = sDt;
                c.img(s1.bitmap.get(), 12.f, 16.f, float(cw), float(heights[CALENDAR]), 1.f, false);
            }
            // Panel 2: Day notes list (29 декабря, 3 notes)
            {
                Surface s2(cw, heights[CALENDAR]);
                { C g2(s2.bitmap.get(), 1.f, &bList, 0, CALENDAR); widget(g2, CALENDAR, true); }
                c.img(s2.bitmap.get(), float(cw + 24), 16.f, float(cw), float(heights[CALENDAR]), 1.f, false);
            }
            // Panel 3: Full expanded single note with active Copied pulse
            useAction(A_CAL_EXPAND + 0, CALENDAR);
            Ticks tn = now();
            calAnim::lastStepMs = tn;
            for (int step = 1; step <= 40; ++step) calAnim::step(tn + Ticks(step) * 16ULL);
            useAction(A_CAL_COPY + 0, CALENDAR);
            {
                Surface s3(cw, calCanvasHeight());
                { C g3(s3.bitmap.get(), 1.f, &bSingle, 0, CALENDAR); widget(g3, CALENDAR, true); }
                c.img(s3.bitmap.get(), float(cw * 2 + 36), 16.f, float(cw), float(calCanvasHeight()), 1.f, false);
            }
        }
        checkPng(calShot.bitmap.get(), qa + L"RU-dark-CalendarNotes.png");

        auto hasIn = [](const Buttons &bt, int id) {
            return std::any_of(bt.hits.begin(), bt.hits.end(), [id](const Hit &h) { return h.id == id; });
        };
        bool copyAndExpandOk = calAnim::expandedIdx == 0 && calAnim::noteT >= 0.99f &&
                               calAnim::lastCopiedText == multi[0] && calAnim::copyPulse(0, now()) > 0.1f &&
                               hasIn(bList, A_CAL_BACK) && hasIn(bList, A_CAL_ADD) &&
                               hasIn(bList, A_CAL_EXPAND) && hasIn(bList, A_CAL_COPY) && hasIn(bList, A_CAL_DEL) &&
                               hasIn(bSingle, A_CAL_NOTE_BACK) && hasIn(bSingle, A_CAL_COPY) &&
                               hasIn(bSingle, A_CAL_EDIT) && hasIn(bSingle, A_CAL_DEL);

        // 1-click delete removes note 0 cleanly and collapses back to remaining 2 notes
        useAction(A_CAL_DEL + 0, CALENDAR);
        auto afterDel = agenda::dayList(29);
        bool delOk = afterDel.size() == 2 && afterDel[0] == multi[1] && calAnim::expandedIdx == -1;

        // Back closes drawer cleanly, preserving targetH during collapse easing and signaling final settle frame
        useAction(A_CAL_EXPAND + 0, CALENDAR);
        Ticks te = now();
        calAnim::lastStepMs = te;
        for (int step = 1; step <= 40; ++step) calAnim::step(te + Ticks(step) * 16ULL);
        int expPeakH = calAnim::targetH;
        calAnim::closeNote();
        bool preservedOnFrame0 = calAnim::targetH == expPeakH && calAnim::activeHeight();
        bool finalNoteSettleRepainted = false;
        Ticks tns = now();
        calAnim::lastStepMs = tns;
        for (int step = 1; step <= 60; ++step) {
            bool r = calAnim::step(tns + Ticks(step) * 16ULL);
            if (calAnim::noteT <= 0.002f) {
                finalNoteSettleRepainted = r;
                break;
            }
        }
        useAction(A_CAL_BACK, CALENDAR);
        Ticks tb = now();
        calAnim::lastStepMs = tb;
        bool finalDrawerSettleRepainted = false;
        for (int step = 1; step <= 60; ++step) {
            bool r = calAnim::step(tb + Ticks(step) * 16ULL);
            if (calAnim::drawerT <= 0.002f) {
                finalDrawerSettleRepainted = r;
                break;
            }
        }
        bool closedOk = calAnim::activeDay == 0 && calAnim::drawerT <= 0.002f &&
                        calAnim::noteT <= 0.002f && calCanvasHeight() == heights[CALENDAR] &&
                        preservedOnFrame0 && finalNoteSettleRepainted && finalDrawerSettleRepainted;

        // Verify notesAnim final settle repaint signal too
        notesAnim::open(0, 320);
        Ticks tno = now();
        notesAnim::lastStepMs = tno;
        for (int step = 1; step <= 40; ++step) notesAnim::step(tno + Ticks(step) * 16ULL);
        notesAnim::close();
        bool notesSettleRepainted = false;
        Ticks tnc = now();
        notesAnim::lastStepMs = tnc;
        for (int step = 1; step <= 60; ++step) {
            bool r = notesAnim::step(tnc + Ticks(step) * 16ULL);
            if (notesAnim::expandT <= 0.002f) {
                notesSettleRepainted = r;
                break;
            }
        }

        check(ioOk && drawerOpened && copyAndExpandOk && delOk && closedOk && notesSettleRepainted,
              "Calendar multi-note storage, 1-click delete, copy, expand/collapse animations & final settle repaint verified");

        calAnim::closeDay();
        calAnim::copiedIdx = -1;
        calAnim::copiedUntil = 0;
        calAnim::lastCopiedText.clear();
        agenda::month = savedMonth;
        for (int i = 0; i < 32; ++i) agenda::notes[i] = savedNotes[i];
    }

    notesAnim::close();
    notesAnim::copiedIdx = -1;
    notesAnim::copiedUntil = 0;
    notesAnim::lastCopiedText.clear();
    p = savedPref;
    agenda::firstTask = savedFirst;
    motion.instant = savedInstant;
    english.store(savedEng);
    toastEnd = 0;
}

void dockSizeAndOverflowQa() {
    auto savedPref = p;
    auto savedOverflow = dockOverflow;
    auto savedInstant = motion.instant;
    auto savedEng = english.load();
    auto savedPage = page;

    // 1. Studio Dock page hit-targets, slider normalization, quick presets & non-overlapping geometry
    p.language = 0;
    english.store(false);
    p.light = 0;
    p.size[DOCK] = 100;
    page = 3;
    motion.instant = true;
    motion.snapPage(3);
    Buttons sb;
    {
        Surface s(DW, DH);
        C c(s.bitmap.get(), 1.f, &sb, ink, STUDIO);
        studioDraw(c);
    }
    auto findHit = [&](int id) -> const Hit * {
        for (const auto &h : sb.hits)
            if (h.id == id) return &h;
        return nullptr;
    };
    const Hit *hSlider = findHit(A_DOCK_SIZE);
    const Hit *h85 = findHit(A_DOCK_SIZE_85);
    const Hit *h100 = findHit(A_DOCK_SIZE_100);
    const Hit *h120 = findHit(A_DOCK_SIZE_120);
    const Hit *hAuto = findHit(A_AUTOHIDE);
    const Hit *hFloat = findHit(A_FLOAT);
    bool hitsOk = hSlider && h85 && h100 && h120 && hAuto && hFloat &&
                  hSlider->y + hSlider->h < hAuto->y &&
                  hFloat->y + hFloat->h <= float(DH - 16);

    bool sliderOk = false;
    if (hSlider) {
        adjust(sb, A_DOCK_SIZE, hSlider->x + 4.f, false);
        int lo = p.size[DOCK];
        adjust(sb, A_DOCK_SIZE, hSlider->x + hSlider->w * 0.5f, false);
        int mid = p.size[DOCK];
        adjust(sb, A_DOCK_SIZE, hSlider->x + hSlider->w - 4.f, false);
        int hi = p.size[DOCK];
        useAction(A_DOCK_SIZE_85, STUDIO);
        int p85 = p.size[DOCK];
        useAction(A_DOCK_SIZE_120, STUDIO);
        int p120 = p.size[DOCK];
        useAction(A_DOCK_SIZE_100, STUDIO);
        int p100 = p.size[DOCK];
        sliderOk = (lo == 70 && mid == 110 && hi == 150 && p85 == 85 && p120 == 120 && p100 == 100);
    }

    // 2. Scaling Dock from 70% -> 100% -> 135% cleanly recalculates overflow without exceeding screen width
    vector<DockApp> dummyPins, dummyOpen, ov70, ov100, ov135;
    for (int i = 0; i < 10; ++i) {
        DockApp a;
        a.key = L"p" + num(i);
        a.name = L"Pin " + num(i);
        a.pin = i;
        dummyPins.push_back(std::move(a));
    }
    for (int i = 0; i < 20; ++i) {
        DockApp a;
        a.key = L"r" + num(i);
        a.name = L"App " + num(i);
        a.windows.push_back({HWND(INT_PTR(i + 1))});
        dummyOpen.push_back(std::move(a));
    }
    auto l70 = makeDockLayout(dummyPins, dummyOpen, ov70, 1280.f / 0.70f, false);
    auto l100 = makeDockLayout(dummyPins, dummyOpen, ov100, 1280.f / 1.00f, false);
    auto l135 = makeDockLayout(dummyPins, dummyOpen, ov135, 1280.f / 1.35f, false);
    bool scaleCapOk = l70.canvas() * 0.70f <= 1280.f && l100.canvas() * 1.00f <= 1280.f &&
                      l135.canvas() * 1.35f <= 1280.f &&
                      ov70.size() < ov100.size() && ov100.size() < ov135.size() &&
                      l135.index(A_OVERFLOW) >= 0;
    logTest("DockSize QA hits=%d slider=%d scale=%d ov=%zu/%zu/%zu",
            int(hitsOk), int(sliderOk), int(scaleCapOk), ov70.size(), ov100.size(), ov135.size());
    check(hitsOk && sliderOk && scaleCapOk,
          "Dock size slider, presets (85/100/120%), non-overlapping Studio card and overflow scaling verified");

    // 3. Custom Dock Overflow HUD: rich icons, dark/light visual PNGs, scroll, hitboxes, WDA_NONE, leak-free lifecycle
    auto makeBadgeIcon = [](U c1, U c2, wchar_t ch) -> std::shared_ptr<DockIcon> {
        auto di = std::make_shared<DockIcon>();
        auto bmp = std::make_unique<Bitmap>(32, 32, PixelFormat32bppPARGB);
        {
            C ic(bmp.get(), 1.f, nullptr, 0, DOCK);
            ic.fade(2.f, 2.f, 28.f, 28.f, 8.f, c1, c2, true);
            ic.box(2.f, 2.f, 28.f, 28.f, 8.f, 0, 0x44ffffff, 1.f);
            ic.tx(wstring(1, ch), 2.f, 2.f, 28.f, 28.f, 15.f, 0xffffffff, 2, 1);
        }
        di->img = std::move(bmp);
        return di;
    };
    struct SampleRow { const wchar_t *name; int wins; bool fg; bool pinned; U c1; U c2; wchar_t glyph; };
    const SampleRow samples[] = {
        {L"Google Chrome", 3, true, true, 0xff2f80ed, 0xff1c4ec4, L'C'},
        {L"Visual Studio Code", 2, false, true, 0xff0098ff, 0xff005fb8, L'V'},
        {L"Discord", 1, false, false, 0xff6b78ff, 0xff4752c4, L'D'},
        {L"Telegram Desktop", 1, false, false, 0xff34b7f1, 0xff1b88c9, L'T'},
        {L"OBS Studio", 1, false, false, 0xff3b3e4a, 0xff181a22, L'O'},
        {L"Spotify", 1, false, true, 0xff1ed760, 0xff129b42, L'S'},
        {L"Steam", 2, false, false, 0xff2a475e, 0xff172736, L'G'},
        {L"Blender 4.3", 1, false, false, 0xfff5792a, 0xffc44e0f, L'B'},
        {L"Notion", 0, false, true, 0xff353740, 0xff1c1e24, L'N'},
        {L"AIMP Player", 0, false, true, 0xffff9f2e, 0xffd96b00, L'A'},
    };
    vector<DockApp> ovItems;
    for (int i = 0; i < int(std::size(samples)); ++i) {
        DockApp a;
        a.key = L"ov-" + num(i);
        a.name = samples[i].name;
        a.pin = samples[i].pinned ? i : -1;
        for (int w = 0; w < samples[i].wins; ++w) a.windows.push_back({HWND(INT_PTR(100 + i * 10 + w))});
        if (samples[i].fg && !a.windows.empty()) a.foreground = a.windows[0].handle;
        a.icon = (i < int(pins.size()) && pins[i].icon && pins[i].icon->img)
                     ? pins[i].icon
                     : makeBadgeIcon(samples[i].c1, samples[i].c2, samples[i].glyph);
        ovItems.push_back(std::move(a));
    }

    int ovW = DockOverflowMetrics::W;
    int ovH = DockOverflowMetrics::height(int(ovItems.size()));
    Buttons darkBtns, lightBtns;
    // Render Dark RU (top scrolled, row 0 hovered so × close button shows)
    p.language = 0; english.store(false); p.light = 0;
    {
        Surface shot(ovW + 32, ovH + 32);
        {
            C c(shot.bitmap.get(), 1.f, nullptr, ink, STUDIO);
            c.day = false;
            c.fade(0, 0, float(shot.w), float(shot.h), 0, 0xff101116, 0xff08090c, true);
            Surface card(ovW, ovH);
            { C g(card.bitmap.get(), 1.f, &darkBtns, 0, DOCK); paintDockOverflow(g, ovItems, 0, ovW, ovH, A_OV_APP + 0, 1.f); }
            c.img(card.bitmap.get(), 16.f, 16.f, float(ovW), float(ovH), 1.f, false);
        }
        checkPng(shot.bitmap.get(), qa + L"RU-dark-DockOverflow.png");
    }
    // Render Light EN (scrolled +3 so pinned-only rows Notion/AIMP are visible too, row 1 hovered)
    p.language = 1; english.store(true); p.light = 1;
    {
        Surface shot(ovW + 32, ovH + 32);
        {
            C c(shot.bitmap.get(), 1.f, nullptr, 0xffe6e9f0, STUDIO);
            c.day = false;
            c.fade(0, 0, float(shot.w), float(shot.h), 0, 0xffe5e8f0, 0xffd7dce6, true);
            Surface card(ovW, ovH);
            { C g(card.bitmap.get(), 1.f, &lightBtns, 0, DOCK); paintDockOverflow(g, ovItems, 3, ovW, ovH, A_OV_APP + 1, 1.f); }
            c.img(card.bitmap.get(), 16.f, 16.f, float(ovW), float(ovH), 1.f, false);
        }
        checkPng(shot.bitmap.get(), qa + L"EN-light-DockOverflow.png");
    }

    auto hasHitIn = [](const Buttons &bt, int id) {
        return std::any_of(bt.hits.begin(), bt.hits.end(), [id](const Hit &h) { return h.id == id; });
    };
    // Row 0..6 are all running in darkBtns; in lightBtns (scroll=3), rows 5 (Notion) & 6 (AIMP) are non-running pinned -> no close button!
    bool ovHitsOk = hasHitIn(darkBtns, A_OV_APP + 0) && hasHitIn(darkBtns, A_OV_APP + 6) &&
                    hasHitIn(darkBtns, A_OV_CLOSE + 0) && hasHitIn(darkBtns, A_OV_CLOSE + 6) &&
                    hasHitIn(lightBtns, A_OV_APP + 5) && !hasHitIn(lightBtns, A_OV_CLOSE + 5) &&
                    hasHitIn(lightBtns, A_OV_APP + 6) && !hasHitIn(lightBtns, A_OV_CLOSE + 6);

    // Live DockOverflowWindow HWND lifecycle, scrolling, Escape dismiss, WDA_NONE (NVIDIA safe) & GDI/USER cleanup
    p.language = 0; english.store(false); p.light = 0;
    addClass(L"TetoDesk.DockOverflow.1", dockOverflowProc);
    GuiCounts beforeOv;
    dockOverflowMenu.show(ovItems, 1600, 980);
    DWORD aff = 999;
    bool wdaOk = dockOverflowMenu.hwnd && GetWindowDisplayAffinity(dockOverflowMenu.hwnd, &aff) && aff == WDA_NONE;
    bool openOk = dockOverflowMenu.visible && dockOverflowMenu.items.size() == ovItems.size();
    dockOverflowMenu.scrollBy(2);
    bool scrollDownOk = dockOverflowMenu.scroll == 2;
    dockOverflowMenu.scrollBy(99);
    bool scrollClampHi = dockOverflowMenu.scroll == int(ovItems.size()) - DockOverflowMetrics::MAX_VISIBLE;
    dockOverflowMenu.scrollBy(-99);
    bool scrollClampLo = dockOverflowMenu.scroll == 0;
    SendMessageW(dockOverflowMenu.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
    bool escHid = !dockOverflowMenu.visible && dockOverflowMenu.items.empty() && !dockOverflowMenu.surf.bitmap;
    dockOverflowMenu.show(ovItems, 1600, 980);
    dockOverflowMenu.sync({});
    bool syncEmptyHid = !dockOverflowMenu.visible;
    dockOverflowMenu.destroy();
    GuiCounts afterOv;
    bool cleanOv = !dockOverflowMenu.hwnd && beforeOv.same(afterOv);
    logTest("DockOverflow lifecycle GDI %lu -> %lu USER %lu -> %lu wda=%lu",
            beforeOv.gdi, afterOv.gdi, beforeOv.user, afterOv.user, aff);
    check(ovHitsOk && wdaOk && openOk && scrollDownOk && scrollClampHi && scrollClampLo &&
              escHid && syncEmptyHid && cleanOv,
          "Custom Dock Overflow HUD hit-targets, scroll, Escape/sync dismiss, WDA_NONE and zero handle leak verified");

    // 4. HiDPI Win32 icon extraction (128px), sparse-frame normalization, zero-alpha recovery, crisp defaults & upgrade preservation
    {
        bool defCrisp = Pref{}.pixel == 0 && Pref{}.effect == 0;
        // Verify upgrading from an older studio.ini preserves EVERY saved user preference intact (including effect=1, pixel=1, custom sizes/positions)
        bool upgradePreserved = false;
        {
            auto oldP = p;
            auto oldIni = ini;
            bool oldTesting = testing;
            wchar_t upPath[MAX_PATH]{};
            DWORD sz = GetFullPathNameW((qa + L"upgrade-preserve-qa.ini").c_str(), MAX_PATH, upPath, nullptr);
            BYTE bom[] = {0xff, 0xfe};
            if (sz && sz < MAX_PATH && writeData(upPath, {bom, 2})) {
                ini = upPath;
                testing = false;
                WritePrivateProfileStringW(L"Teto", L"cfgVer", L"24", upPath);
                WritePrivateProfileStringW(L"Teto", L"sceneId", L"night-signal", upPath);
                WritePrivateProfileStringW(L"Teto", L"effect", L"3", upPath);
                WritePrivateProfileStringW(L"Teto", L"pixel", L"1", upPath);
                WritePrivateProfileStringW(L"Teto", L"opacity", L"73", upPath);
                WritePrivateProfileStringW(L"Teto", L"s10", L"115", upPath);
                WritePrivateProfileStringW(L"Teto", L"x0", L"2345", upPath);
                WritePrivateProfileStringW(L"Teto", L"y0", L"1234", upPath);
                WritePrivateProfileStringW(L"Teto", L"widgets", L"511", upPath);
                WritePrivateProfileStringW(L"Teto", L"light", L"1", upPath);
                WritePrivateProfileStringW(L"Teto", L"city", L"Tokyo", upPath);
                p = Pref{};
                settings(false);
                upgradePreserved = (p.bg == 2 && p.effect == 3 && p.pixel == 1 && p.opacity == 73 &&
                                    p.size[DOCK] == 115 && p.px[CLOCK] == 2345 && p.py[CLOCK] == 1234 &&
                                    p.widgets == 511 && p.light == 1 && p.city == L"Tokyo");
                DeleteFileW(upPath);
            }
            testing = oldTesting;
            ini = oldIni;
            p = oldP;
            english.store(p.language != 0);
        }
        wchar_t winDir[MAX_PATH]{};
        GetWindowsDirectoryW(winDir, MAX_PATH);
        wstring expExe = wstring(winDir) + L"\\explorer.exe";
        auto expPic = taskbar::extractPeIcon(expExe, 128);
        bool win32HiRes = expPic && expPic->GetWidth() == 128 && expPic->GetHeight() == 128;
        bool ignoredAudioOk = wasapi_media::isIgnoredAudioExe(L"SignalRgb") &&
                              !wasapi_media::isIgnoredAudioExe(L"AIMP");

        // Sparse 32x32 icon centered inside a 128x128 jumbo frame must auto-crop without clipping
        Surface sparse(128, 128);
        for (int y = 48; y < 80; ++y)
            for (int x = 48; x < 80; ++x) {
                BYTE *px = sparse.data + (size_t(y) * 128 + x) * 4;
                px[0] = 255; px[1] = 128; px[2] = 64; px[3] = 255;
            }
        auto cropped = taskbar::normalizeIconSurface(sparse);
        bool croppedOk = cropped && cropped->GetWidth() >= 32 && cropped->GetWidth() <= 44 &&
                         cropped->GetWidth() == cropped->GetHeight();

        // Full-bleed 128x128 icon keeps full resolution & margins untouched
        Surface full(128, 128);
        for (int y = 12; y < 116; ++y)
            for (int x = 12; x < 116; ++x) {
                BYTE *px = full.data + (size_t(y) * 128 + x) * 4;
                px[0] = 200; px[1] = 50; px[2] = 80; px[3] = 255;
            }
        auto kept = taskbar::normalizeIconSurface(full);
        bool keptOk = kept && kept->GetWidth() == 128 && kept->GetHeight() == 128;

        // Legacy 24-bit DIB with zero alpha and non-zero RGB gets alpha promoted to 255
        Surface legacy(32, 32);
        for (int y = 4; y < 28; ++y)
            for (int x = 4; x < 28; ++x) {
                BYTE *px = legacy.data + (size_t(y) * 32 + x) * 4;
                px[0] = 10; px[1] = 200; px[2] = 40; px[3] = 0;
            }
        auto fixed = taskbar::normalizeIconSurface(legacy);
        Color pxSample;
        bool alphaFixed = fixed && fixed->GetPixel(16, 16, &pxSample) == Ok && pxSample.GetA() == 255;

        logTest("HiDPI icon QA defCrisp=%d win32=%ux%u crop=%ux%u full=%ux%u alpha=%d",
                int(defCrisp),
                expPic ? expPic->GetWidth() : 0u, expPic ? expPic->GetHeight() : 0u,
                cropped ? cropped->GetWidth() : 0u, cropped ? cropped->GetHeight() : 0u,
                kept ? kept->GetWidth() : 0u, kept ? kept->GetHeight() : 0u, int(alphaFixed));
        check(defCrisp && upgradePreserved && win32HiRes && croppedOk && keptOk && alphaFixed && ignoredAudioOk,
              "HiDPI 128px Win32 icon extraction, sparse jumbo crop, zero-alpha recovery, clean defaults (pixel=0, effect=0) and full upgrade preservation verified");
    }

    dockOverflow = std::move(savedOverflow);
    p = savedPref;
    motion.instant = savedInstant;
    english.store(savedEng);
    page = savedPage;
}

int offlineTests() {
    CreateDirectoryW(qa.c_str(),nullptr);
    logfp=_wfopen((qa+L"offline.txt").c_str(),L"w");
    if (!logfp) return 1;
    dimensions();
    {
        auto checkRate = [](int source, int cap) {
            MediaCadence cadence;
            int sent = 0;
            for (int i = 0; i < 10 * source; ++i) {
                LONGLONG pts = (10000000LL * i) / source;
                if (cadence.accept(pts, cap)) ++sent;
            }
            logTest("Media cadence %d -> %d: %d frames in 10 s", source, cap, sent);
            check(sent == min(source, cap) * 10, "cadence preserves fractional ratios");
        };
        checkRate(120, 90);
        checkRate(144, 120);
        checkRate(100, 60);
        checkRate(60, 30);
        checkRate(25, 200);
        MediaCadence cadence;
        bool variable = cadence.accept(0, 30) && !cadence.accept(200000, 30) &&
                        cadence.accept(400000, 30) && cadence.accept(700000, 30) &&
                        cadence.accept(3500000, 30) && !cadence.accept(3500001, 30);
        check(variable && cadence.accept(0, 30) && cadence.accept(1, 120),
              "variable frame duration, gap, loop and rate switch");
        check(!Pref{}.panelDiagnostics, "panel diagnostics disabled by default");
    }
    check(allowReplacement(false,false) && !allowReplacement(true,false) &&
          !allowReplacement(false,true) && !allowReplacement(true,true),"yield taskbar to fullscreen and game-originated Start");
    {
        // Panel switching sequence: normal desktop/maximized Start keeps Dock; game -> Start yields to Explorer -> returns cleanly.
        ShellYieldState ys;
        bool normalOk = true;
        Ticks t = 10000;
        for (int cycle = 0; cycle < 10; ++cycle) {
            bool y0 = ys.update(false, false, cycle % 2 == 0, false, t);
            t += 200;
            bool y1 = ys.update(false, true, false, false, t); // Start / Search on desktop or maximized app
            t += 200;
            bool y2 = ys.update(false, false, cycle % 2 == 0, false, t);
            t += 200;
            normalOk &= !y0 && !y1 && !y2 && allowReplacement(false, y1);
        }
        check(normalOk, "10 normal Start cycles on desktop/maximized app keep TetoDesk Dock active");

        // Fullscreen game -> Win -> Start -> Search -> brief null focus gap -> Tray -> launch app -> normal Start later.
        ys.reset();
        t = 50000;
        bool g0 = ys.update(true, false, false, false, t);            // In fullscreen game
        t += 500;
        bool g1 = ys.update(false, true, false, false, t);            // Press Win -> StartMenuExperienceHost
        t += 300;
        bool g2 = ys.update(false, false, false, true, t);            // 100ms null-HWND focus handoff
        t += 100;
        bool g3 = ys.update(false, true, false, false, t);            // SearchHost / Shell_TrayWnd
        t += 400;
        bool g4 = ys.update(false, false, false, false, t);           // Launched app takes focus
        t += 200;
        bool g5 = ys.update(false, true, false, false, t);            // Subsequent normal Start over launched app
        check(!g0 && g1 && g2 && g3 && !g4 && !g5 &&
                  !allowReplacement(true, g0) && !allowReplacement(false, g1) &&
                  allowReplacement(false, g4) && allowReplacement(false, g5),
              "fullscreen game Win->Start->Search yields to Explorer, app launch reclaims cleanly");

        // Fullscreen game -> brief desktop transition within grace -> Start still yields to Explorer.
        ys.reset();
        t = 80000;
        ys.update(true, false, false, false, t);
        t += 300;
        bool midDesk = ys.update(false, false, true, false, t);
        t += 400;
        bool lateStart = ys.update(false, true, false, false, t);
        check(!midDesk && lateStart, "game->desktop->Start within grace yields to Explorer");

        // Stale QUNS_RUNNING_D3D_FULL_SCREEN on focused desktop must NOT hide panels or freeze wallpaper.
        check(!fullscreenForPanels(QUNS_RUNNING_D3D_FULL_SCREEN, true, false) &&
                  !fullscreenForPanels(QUNS_RUNNING_D3D_FULL_SCREEN, true, true) &&
                  fullscreenForPanels(QUNS_RUNNING_D3D_FULL_SCREEN, false, false) &&
                  fullscreenForPanels(QUNS_PRESENTATION_MODE, true, false),
              "stale D3D fullscreen QUNS clears on focused desktop while keeping active game & presentation rules");

        // Multi-monitor bleed & window coverage classifier (Fortnite Alt+Tab / second monitor).
        RECT scr{0, 0, 1920, 1080}, work{0, 0, 1920, 1040};
        int dockTop = 1008;
        RECT otherMonBleed{1914, -8, 3848, 1048}; // Maximized on monitor 2 bleeding 6px into monitor 1
        auto cBleed = classifyWindowOnScreen(otherMonBleed, scr, work, dockTop, false, true, true, false, false, true);
        RECT maxHere{-8, -8, 1928, 1048};
        auto cMax = classifyWindowOnScreen(maxHere, scr, work, dockTop, true, true, true, false, true, true);
        RECT smallLow{600, 500, 1300, 1050};
        auto cLow = classifyWindowOnScreen(smallLow, scr, work, dockTop, true, false, true, false, true, true);
        RECT gameBorderless{0, 0, 1920, 1080};
        RECT drift{1, 0, 1919, 1079}, overscan{-8,-8,1928,1088};
        check(classifyWindowOnScreen(drift,scr,work,dockTop,true,true,true,true,true,true).fullscreen &&
              !matchesMonitorEdges(overscan,scr) &&
              !classifyWindowOnScreen(scr,scr,work,dockTop,true,true,true,false,true,true).fullscreen,
              "fullscreen browser with zoom style vs maximized window");
        check(!classifyWindowOnScreen(scr,scr,work,dockTop,true,true,true,true,false,true).fullscreen &&
              !classifyWindowOnScreen(scr,scr,work,dockTop,false,true,true,true,true,true).fullscreen,
              "fullscreen browser on another monitor or inactive");
        auto cGameAct = classifyWindowOnScreen(gameBorderless, scr, work, dockTop, true, false, false, false, true, false);
        auto cGameBg = classifyWindowOnScreen(gameBorderless, scr, work, dockTop, false, false, false, false, true, false);
        check(!cBleed.covered && !cBleed.dockOverlap && !cBleed.fullscreen &&
                  cMax.covered && cMax.dockOverlap && !cMax.fullscreen &&
                  !cLow.covered && cLow.dockOverlap &&
                  cGameAct.fullscreen && !cGameBg.fullscreen,
              "window coverage ignores second-monitor bleed and distinguishes active fullscreen vs normal/overlapping");
    }
    check(nextFps(60)==30 && nextFps(30)==15 && nextFps(15)==0 && nextFps(0)==200 && nextFps(200)==120 &&
          nextFps(120)==90 && nextFps(90)==60,"FPS cycle");
    {
        HWND probe=CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
                                    0,0,10,10,nullptr,nullptr,inst,nullptr);
        auto top=p.dockTop;
        bool savedShell = shellOpen;
        p.dockTop=1;
        shellOpen=true;
        repairDockOrder(probe,nullptr,false);
        bool respectedShell = probe && !(GetWindowLongPtrW(probe,GWL_EXSTYLE)&WS_EX_TOPMOST);
        shellOpen=false;
        repairDockOrder(probe,nullptr,false);
        bool restoredTop = probe && (GetWindowLongPtrW(probe,GWL_EXSTYLE)&WS_EX_TOPMOST);
        p.dockTop=0;
        SetWindowPos(probe,HWND_NOTOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        repairDockOrder(probe,nullptr,false);
        bool respectedOff = probe && !(GetWindowLongPtrW(probe,GWL_EXSTYLE)&WS_EX_TOPMOST);
        p.dockTop=1;
        repairDockOrder(probe,nullptr,false);
        check(respectedShell && restoredTop && respectedOff,"repairDockOrder recovers topmost and respects Start menu & dockTop=0");
        shellOpen=savedShell;
        DockApp app;
        app.windows.push_back({probe,GetCurrentProcessId(),GetCurrentProcessId()});
        dockCommand(app,DockVerb::Topmost,0);
        check(!(GetWindowLongPtrW(probe,GWL_EXSTYLE)&WS_EX_TOPMOST),"unset always on top via dock");
        dockCommand(app,DockVerb::Topmost,0);
        check((GetWindowLongPtrW(probe,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0,"set always on top via dock");
        if(probe)DestroyWindow(probe);
        p.dockTop=top;
        check(displays::targetFps(0,200)==200 && displays::targetFps(0,144)==144 &&
              displays::targetFps(0,1)==60 && displays::targetFps(0,360)==240 &&
              displays::targetFps(90,200)==90,"display rate and manual override");
        fprintf(logfp,"display Hz %d\n",displays::active.refreshHz);
        for(int hz:{90,120,200}) {
            FrameClock clock;
            auto begin=now();
            bool ok=clock.start(hz);
            for(int i=0;i<60 && ok;i++)
                ok=WaitForSingleObject(clock.handle,250)==WAIT_OBJECT_0 && clock.arm();
            auto elapsed=now()-begin;
            clock.stop();
            fprintf(logfp,"timer %d Hz 60 ticks %llu ms\n",hz,elapsed);
            check(ok && !clock.period && elapsed>=59000/hz && elapsed<2500,"fast timer and cancel");
        }
    }
    {
        // Pump only window messages, like DefWindowProc during a title-bar drag.
        auto savedWindow=mainWnd;
        mainWnd=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,inst,nullptr);
        for(int hz:{75,200}){
            int ticks=0;
            bool ok=mainWnd && frameClock.start(hz);
            nestedFrames.enter();
            nestedFrames.enter();
            nestedFrames.leave();
            Ticks limit=now()+260;
            while(ok && now()<limit){
                MSG msg{};
                if(PeekMessageW(&msg,mainWnd,wmNestedFrame,wmNestedFrame,PM_REMOVE)){
                    ++ticks;
                    ok=frameClock.arm();
                } else MsgWaitForMultipleObjectsEx(0,nullptr,5,QS_POSTMESSAGE,MWMO_INPUTAVAILABLE);
            }
            nestedFrames.leave();
            logTest("nested frame messages at %d Hz: %d in 260 ms",hz,ticks);
            check(ok && ticks>=hz/10 && !nestedFrames.registration && !nestedFrames.depth &&
                  WaitForSingleObject(frameClock.handle,250)==WAIT_OBJECT_0,
                  "native move/menu loop keeps receiving frames and hands clock back");
            frameClock.stop();
        }
        if(mainWnd)DestroyWindow(mainWnd);
        mainWnd=savedWindow;
        auto old=p;
        bool lang=english.load(),hotkeyBefore=zenHotkey;
        zenHotkey=true;
        desktopMenu::Panel panel;
        bool actions=true,bounds=true;
        for(int k: {-1,int(FACE),int(ISLAND),int(CLOCK),int(WEATHER),int(DOCK),int(MUSIC),int(WALL)}){

            panel.model.build(k);
            panel.layout({-2,280},{-1024,0,0,500},1.5f);
            bounds &= panel.x>=-1024 && panel.y>=0 && panel.x+panel.buffer.w<=0 && panel.y+panel.buffer.h<=500;
            bool hide=false,windowsMenu=false;
            for(int j=0;j<int(panel.model.items.size());++j){
                if(panel.model.items[j].id==desktopMenu::windowsCommand)windowsMenu=true;
                auto &a=panel.model.items[j];
                actions &= panel.model.hit(23,a.top+10)==j;
                if(a.id==A_WIDGET+k && k>=0 && k<COUNT)hide=true;
                panel.select(j);
                bounds &= a.top>=panel.scroll && a.top+a.height<=panel.scroll+panel.view;
            }
            actions &= windowsMenu==(k==WALL) && hide==(k>=0 && k<COUNT) && panel.model.items.front().id==A_OPEN &&
                       panel.model.items.back().id==A_EXIT;
        }
        check(actions,"custom menu command hit tests and widget-only hide action");
        check(bounds,"custom menu DPI, negative monitor and keyboard scrolling");
        for(int light:{0,1}) for(int en:{0,1}){
            p.light=light;english.store(en!=0);
            panel.model.build(FACE);panel.layout({0,0},{0,0,1920,1080},1.5f);
            panel.hot=6;panel.render();
            checkPng(panel.buffer.bitmap.get(),qa+wstring(en?L"EN-":L"RU-")+(light?L"light":L"dark")+L"-Menu.png");
            panel.model.build(WALL);
            panel.layout({0,0},{0,0,1920,1080},1.5f);
            panel.hot=int(panel.model.items.size())-2;
            panel.render();
            checkPng(panel.buffer.bitmap.get(),qa+wstring(en?L"EN-":L"RU-")+(light?L"light":L"dark")+L"-Desktop.png");
        }
        {
            auto &m=desktopMenu::menu;
            addClass(desktopMenu::windowClass, desktopMenu::proc);
            m.h=CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW,desktopMenu::windowClass,
                                L"",WS_POPUP,0,0,1,1,nullptr,nullptr,inst,nullptr);
            m.model.build(FACE);
            m.layout({0,0},{0,0,1920,1080},1.f);
            desktopMenuVisible=true;
            SendMessageW(m.h,WM_KEYDOWN,VK_END,0);
            bool end=m.h && m.hot==int(m.model.items.size())-1;
            SendMessageW(m.h,WM_KEYDOWN,VK_DOWN,0);
            bool wrap=m.hot==0;
            SendMessageW(m.h,WM_KEYDOWN,VK_ESCAPE,0);
            check(end && wrap && !desktopMenuVisible && !m.buffer.bitmap,"custom menu HWND navigation, Escape and surface release");
            desktopMenuVisible=true;
            SendMessageW(m.h,WM_ACTIVATE,WA_INACTIVE,0);
            check(m.h && !desktopMenuVisible,"custom menu closes on deactivation");
            m.destroy();
        }
        zenHotkey=hotkeyBefore;p=old;english.store(lang);
    }
    motion.instant=true;
    paintCost();
    closeAndLayoutQa();
    {
        auto cfg=p; bool savedPause=paused;
        Surface x(160,160),y(160,160);
        motion.globeSwirlPhase=1;
        p.wall=p.effect=1;p.speed=5;p.detail=5;p.intensity=10;paused=false;
        {C c(x.bitmap.get());widget(c,GLOBE);}
        p.wall=p.effect=0;p.speed=100;p.detail=100;p.intensity=100;paused=true;
        {C c(y.bitmap.get());widget(c,GLOBE);}
        check(memcmp(x.data,y.data,160*160*4)==0,"globe matches pixel for pixel with wallpaper off, paused and changed sliders");
        motion.globeSwirlPhase=3;
        {C c(y.bitmap.get());widget(c,GLOBE);}
        check(memcmp(x.data,y.data,160*160*4)!=0,"globe keeps moving independently");
        p.effect=1;
        auto empty=[&](){return std::all_of(x.data,x.data+160*160*4,[](BYTE b){return b==0;});};
        particleOverlay(x,1,1);
        check(!particlesEnabled() && empty(),"paused particles clear previous overlay");
        for(int i=1;i<=6;++i){
            {C c(x.bitmap.get());ambient(c,i,0,0,160,160,1);}
            check(empty(),"paused preview has no FX");
        }
        paused=false;
        particleOverlay(x,1,1);
        check(particlesEnabled() && !empty(),"petals resume");
        particleOverlay(x,1,7);particleOverlay(y,1,7);
        check(memcmp(x.data,y.data,160*160*4)==0,"reused particle surface leaves no trails");
        paused=true;particleOverlay(x,1,7);
        check(empty(),"pause clears existing particles");
        paused=false;
        p.overlays=0;
        particleOverlay(x,1,1);
        check(!particlesEnabled() && !paused && empty(),"independent overlay switch clears particles while playback runs");
        p.overlays=1;p.effect=0;
        check(!particlesEnabled(),"disabled effect never schedules a draw");

        // Aurora ("Сияние") transparency & intensity regression across fx=4 and fx=5(mode=4) on bright & dark backgrounds.
        {
            const int aw = 320, ah = 180;
            auto measureAlpha = [&](int fxMode, int visMode, int intensity, bool demoAudio,
                                    double &meanAll, double &meanBottom, double &maxAlpha) {
                Surface s(aw, ah);
                p.overlays = 1;
                p.effect = fxMode;
                p.mode = visMode;
                p.intensity = intensity;
                paused = false;
                {
                    C c(s.bitmap.get(), 1.f, nullptr, 0, FX);
                    ambient(c, fxMode, 0, 0, float(aw), float(ah), 4.2f, demoAudio);
                }
                double sumAll = 0, sumBot = 0;
                int cntAll = aw * ah, cntBot = 0;
                int mx = 0;
                for (int y = 0; y < ah; ++y) {
                    for (int x = 0; x < aw; ++x) {
                        int a = s.data[4 * (size_t(y) * aw + x) + 3];
                        sumAll += a;
                        if (a > mx) mx = a;
                        if (y >= ah * 3 / 4) { sumBot += a; ++cntBot; }
                    }
                }
                meanAll = sumAll / cntAll;
                meanBottom = cntBot ? sumBot / cntBot : 0;
                maxAlpha = mx;
            };

            bool auroraOk = true;
            for (int fxMode : {4, 5}) {
                for (bool demoAudio : {true, false}) {
                    double a5 = 0, b5 = 0, m5 = 0, a50 = 0, b50 = 0, m50 = 0, a100 = 0, b100 = 0, m100 = 0;
                    measureAlpha(fxMode, 4, 5, demoAudio, a5, b5, m5);
                    measureAlpha(fxMode, 4, 50, demoAudio, a50, b50, m50);
                    measureAlpha(fxMode, 4, 100, demoAudio, a100, b100, m100);
                    auroraOk &= (a5 > 0.3 && a5 < a50 && a50 < a100 && a100 > a5 * 2.5 &&
                                 a100 < 95.0 && b100 < 14.0 && m100 < 235.0);
                    logTest("Aurora overlay fx=%d demo=%d alpha mean=%.1f/%.1f/%.1f bot=%.1f max=%.0f",
                            fxMode, int(demoAudio), a5, a50, a100, b100, m100);
                }
            }
            // Standalone visual(..., overlay=false) keeps full opaque arctic night sky + mountains + lake.
            Surface standalone(aw, ah);
            p.intensity = 50;
            {
                C c(standalone.bitmap.get(), 1.f, nullptr, 0, SHOW);
                visual(c, 4, 0, 0, float(aw), float(ah), 4.2f, true, false);
            }
            double standTop = 0, standBot = 0;
            for (int y = 0; y < ah / 4; ++y)
                for (int x = 0; x < aw; ++x) standTop += standalone.data[4 * (size_t(y) * aw + x) + 3];
            for (int y = ah * 3 / 4; y < ah; ++y)
                for (int x = 0; x < aw; ++x) standBot += standalone.data[4 * (size_t(y) * aw + x) + 3];
            standTop /= (aw * (ah / 4));
            standBot /= (aw * (ah - ah * 3 / 4));

            // Composite Aurora overlay over bright white photo & dark background and verify background shines through + save QA strips!
            auto renderStrip = [&](U bgTop, U bgBot, const wstring &outFile, double &lumaAt50) {
                const int pw = 360, ph = 202;
                Surface strip(pw * 3, ph);
                int levels[3] = {5, 50, 100};
                double midLuma = 0;
                for (int idx = 0; idx < 3; ++idx) {
                    p.overlays = 1; p.effect = 4; p.mode = 4; p.intensity = levels[idx]; paused = false;
                    C c(strip.bitmap.get(), 1.f, nullptr, 1, FX);
                    float ox = float(idx * pw);
                    c.fade(ox, 0, float(pw), float(ph), 0, bgTop, bgBot, true);
                    // High-contrast grid/landmarks to prove wallpaper detail stays crisp underneath Aurora.
                    c.box(ox + 26, 26, 110, 46, 10, bgTop == 0xfff4f6fb ? 0xff222836 : 0xffeef2f8);
                    c.box(ox + pw - 136, ph - 72, 110, 46, 10, 0xffe63b5a);
                    ambient(c, 4, ox, 0, float(pw), float(ph), 4.2f, true);
                    c.tx(fmt(L"Сияние %d%%", levels[idx]), ox + 12, ph - 26, 140, 20, 12.f,
                         bgTop == 0xfff4f6fb ? 0xff161820 : 0xffffffff, 1);
                }
                for (int y = ph / 2; y < ph - 24; ++y) {
                    for (int x = pw + 20; x < pw * 2 - 20; ++x) {
                        BYTE *px = strip.data + 4 * (size_t(y) * (pw * 3) + x);
                        midLuma += (0.114 * px[0] + 0.587 * px[1] + 0.299 * px[2]);
                    }
                }
                lumaAt50 = midLuma / double((ph - 24 - ph / 2) * (pw - 40));
                checkPng(strip.bitmap.get(), qa + outFile);
            };
            double brightLuma = 0, darkLuma = 0;
            renderStrip(0xfff4f6fb, 0xffdde5f2, L"Aurora-bright-5-50-100.png", brightLuma);
            renderStrip(0xff0b0f18, 0xff171d2c, L"Aurora-dark-5-50-100.png", darkLuma);
            checkPng(standalone.bitmap.get(), qa + L"Aurora-standalone.png");

            // Turning Aurora off / pausing clears reused FX surface to 0 bytes.
            Surface reuse(aw, ah);
            p.overlays = 1; p.effect = 4; p.intensity = 100; paused = false;
            { C c(reuse.bitmap.get(), 1.f, nullptr, 0, FX); ambient(c, 4, 0, 0, float(aw), float(ah), 4.2f, true); }
            p.effect = 0;
            { C c(reuse.bitmap.get(), 1.f, nullptr, 0, FX); ambient(c, 0, 0, 0, float(aw), float(ah), 4.2f, true); }
            bool cleanClear = std::all_of(reuse.data, reuse.data + aw * ah * 4, [](BYTE b) { return b == 0; });

            logTest("Aurora standalone top=%.1f bot=%.1f brightLuma=%.1f darkLuma=%.1f cleanClear=%d",
                    standTop, standBot, brightLuma, darkLuma, int(cleanClear));
            check(auroraOk && standTop > 240.0 && standBot > 110.0 && brightLuma > 185.0 && darkLuma < 85.0 && cleanClear,
                  "Aurora overlay is transparent & intensity-scaled in fx=4 and fx=5(mode=4), preserves bright/dark wallpaper and standalone scene");
        }
        p=cfg;paused=savedPause;
        Pref tmp;tmp.tasks={L"1",L"2",L"3"};tmp.daily=6;tmp.done=7;tmp.taskDay=20261231;
        check(!agenda::newDay(tmp,20261231) && tmp.done==7 && agenda::newDay(tmp,20270101) && tmp.done==1,"only daily tasks reset");
        agenda::erase(tmp,1);
        check(tmp.daily==2 && tmp.done==1 && tmp.tasks[1]==L"3" && agenda::order(tmp)[0]==1,"delete task and realign masks");
        SYSTEMTIME dt{};dt.wYear=2024;dt.wMonth=2;dt.wDay=29;
        auto other=agenda::offset(dt,-2);
        check(agenda::days(dt)==29 && other.wYear==2023 && other.wMonth==12,"leap day and January boundary");
        wchar_t file[MAX_PATH]{};
        auto n=GetFullPathNameW((qa+L"date-qa.ini").c_str(),MAX_PATH,file,nullptr);
        wstring note=L"Тето 04 = 'note' ✓ 🎵";
        check(n && n<MAX_PATH && agenda::write(file,dt,note) && agenda::read(file,dt)==note &&
              agenda::read(file,other).empty() && agenda::write(file,dt,L"") && agenda::read(file,dt).empty(),"calendar note save, isolate, delete");
        if(n && n<MAX_PATH)DeleteFileW(file);
        check(gridPosition(-975,-1000,0,1.25f,true)==-970 && gridPosition(-975,-1000,0,1.25f,false)==-975 &&
              gridPosition(103,0,100,1,true)==100,"grid switch, negative origin, DPI and bounds");
        {
            using namespace widgetGrid;
            RECT bounds{-3000,-1800,1000,1200};
            bool sides=true, scaleOk=true, saved=true;
            for(float zoom:{.75f,1.f,1.25f,1.33333f,1.5f,2.f}){
                Box o{-1537,-833,427,291,widgetInset(zoom)};
                int gap=int(lroundf(12*zoom));
                for(int g:{0,gap}) for(int kind=0;kind<COUNT;++kind) {
                    float z=zoom*(kind%2?1.15f:.8f);
                    Box n{0,0,int(ceilf(widths[kind]*z)),int(ceilf(heights[kind]*z)),widgetInset(z)};
                    int tx=o.x+o.w-o.pad+g-n.pad,ty=o.y+o.pad-n.pad;
                    auto match=[&](int x,int y){
                        n.x=x+1; n.y=y-1;
                        auto q=solve(n,n,&o,1,bounds,zoom,false);
                        return q.x==x && q.y==y;
                    };
                    sides &= match(tx,ty) && match(o.x+o.pad-g-n.w+n.pad,o.y+o.h-o.pad-n.h+n.pad)
                          && match(o.x+o.pad-n.pad,o.y+o.h-o.pad+g-n.pad)
                          && match(o.x+o.w-o.pad-n.w+n.pad,o.y+o.pad-g-n.h+n.pad);
                    n.x=tx;n.y=ty;
                    Box larger=n; larger.w+=17; larger.h+=13; larger.pad++; larger.x-=8;
                    auto q=solve(larger,n,&o,1,bounds,zoom,true);
                    scaleOk &= q.x+larger.pad==tx+n.pad && q.y+larger.pad==ty+n.pad;
                }
            }
            for(int span:{1366,1440,1920,2560,3440,3840,5120,7680})
                for(int i=0;i<=span;++i) saved &= layoutPixels(layoutFraction(i,span),span)==i;
            Box remote{-2512,-1313,320,160,1},card{-2508,227,260,221,1};
            auto across=solve(card,card,&remote,1,bounds,1.f,false);
            check(across.x==remote.x,"same edge across a distant row on a negative-coordinate screen");
            auto oldArea=area;float oldDs=ds;
            area={-1920,0,0,1080};ds=1.f;
            Tile &left=tiles[MUSIC], &below=tiles[WORLD];
            left.kind=MUSIC;below.kind=WORLD;
            left.visible=below.visible=true;
            left.x=-1820;left.y=100;left.w=below.w=320;left.h=160;
            below.x=-1816;below.y=259;below.h=120;
            bool tidy=tidyVisible()==1 && below.x==left.x && below.y==258;
            Tile savedTile;place(WORLD,savedTile);
            check(tidy && savedTile.x==below.x && savedTile.y==below.y && tidyVisible()==0,
                  "one-shot widget alignment survives placement and a second pass");
            left.visible=below.visible=false;area=oldArea;ds=oldDs;
            check(sides,"all four visible edges, flush and spaced, across ten widgets and mixed DPI");
            check(scaleOk,"resize preserves an existing widget corner contact");
            check(saved,"widget position round trip on displays through 8K without drift");
        }
        check(recovery::shouldUseSafe(true,0)&&recovery::shouldUseSafe(false,2)&&!recovery::shouldUseSafe(false,1),"boot policy");
        p.desk=p.dock=p.hideTaskbar=p.autohide=1;
        recovery::safe=true;check(!deskOn()&&!replaceBar(),"safe mode does not own desktop or taskbar");
        recovery::safe=false;recovery::rescue=true;
        check(deskOn()&&dockAbove()&&!dockAuto()&&!replaceBar()&&p.autohide&&p.hideTaskbar,"rescue keeps settings");
        recovery::rescue=false;p=cfg;
    }
    {
        HWND root=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
                                   -22000,-22000,400,240,nullptr,nullptr,inst,nullptr);
        HWND list=CreateWindowExW(0,L"SysListView32",L"",WS_CHILD|WS_VISIBLE|LVS_LIST,
                                   0,0,400,240,root,nullptr,inst,nullptr);
        LVITEMW li{};
        li.mask=LVIF_TEXT;
        wchar_t label[]=L"TetoDesk";
        li.pszText=label;
        if(list)SendMessageW(list,LVM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&li));
        ShowWindow(root,SW_SHOWNOACTIVATE);
        POINT onItem{16,8},blank{260,160};
        ClientToScreen(list,&onItem);
        ClientToScreen(list,&blank);
        check(list && deskClick::blankList(list,blank) && !deskClick::blankList(list,onItem),
              "desktop click accessibility distinguishes item and background");
        deskClick::SurfaceIds ids{root,root,nullptr,nullptr};
        check(ids.matches(list,list) && ids.matches(root,list) && !ids.matches(nullptr,list) &&
              !ids.matches(GetDesktopWindow(),list),"desktop click rejects unrelated windows");
        deskClick::Press press{root,{-1750,460}};
        check(press.isClick(root,{-1749,459}) && !press.isClick(root,{-1400,600}) &&
              !press.isClick(list,{-1750,460}),"desktop click preserves signed positions, cancels drags and stale hosts");
        DestroyWindow(root);
    }
    wheelInput::Targets zones;
    zones.dock={-1600,970,-300,1060};
    zones.bar={-300,35,-20,90};
    check(zones.hit({-800,1040})==DOCK && zones.hit({-25,60})==BARR &&
          zones.hit({-1600,960})<0 && zones.hit({-300,1000})<0 && zones.hit({0,0})<0,
          "wheel hit testing at negative desktop coordinates and edges");
    {
        LiveVideo v;
        v.vidW=v.vidH=4;
        v.cpuPixels.assign(64,255);
        v.frameSeq=1;
        Surface dst(4,4);
        uint64_t last=0;
        check(v.presentToSurface(dst,last)&&last==1&&!v.presentToSurface(dst,last),"only present a new frame");
        auto lastBmp=v.getPreviewBitmap();
        struct LockCase { CRITICAL_SECTION *cs; HANDLE ready; HANDLE release; };
        LockCase f{&v.frameLock,CreateEventW(nullptr,TRUE,FALSE,nullptr),CreateEventW(nullptr,TRUE,FALSE,nullptr)};
        HANDLE holder=CreateThread(nullptr,0,[](void *raw)->DWORD {
            auto &q=*static_cast<LockCase*>(raw);
            EnterCriticalSection(q.cs);
            SetEvent(q.ready);
            WaitForSingleObject(q.release,2000);
            LeaveCriticalSection(q.cs);
            return 0;
        },&f,0,nullptr);
        bool held=holder && WaitForSingleObject(f.ready,2000)==WAIT_OBJECT_0;
        v.frameSeq=2;
        Ticks t=now();
        bool skipped=held && !v.presentToSurface(dst,last) && last==1 && lastBmp && v.getPreviewBitmap()==lastBmp;
        Ticks ms=now()-t;
        SetEvent(f.release);
        if(holder){ WaitForSingleObject(holder,INFINITE); CloseHandle(holder); }
        CloseHandle(f.release); CloseHandle(f.ready);
        logTest("busy decoder: %llu ms",ms);
        check(skipped && ms<100 && v.presentToSurface(dst,last) && last==2,"busy decoder does not block; retry succeeds");
    }
    {
        auto oldScreen=displays::active;
        auto oldArea=area; auto oldDs=ds;
        int oldW=sw,oldH=sh;
        displays::Screen left{nullptr,{-1920,-250,0,830},{-1920,-250,0,790},L"left",1.25f,false};
        displays::Screen right{nullptr,{0,0,2560,1440},{0,0,2560,1400},L"main",1.5f,true};
        check(displays::pick({left,right},L"left")==0 && displays::pick({right},L"left")==0 &&
              displays::pick({right,left},L"left")==1 && displays::pick({left,right},L"")==1,
              "pinned screen, disconnect, reconnect, follow primary");
        check(displays::studioScale(left)<=1.25f && displays::studioScale(right)==1.5f,"mixed DPI studio sizing");
        displays::active=left; area=left.work; sw=1920; sh=1080; ds=1.25f;
        bool inside=true;
        for(int k=0;k<NWIN;k++) {
            Tile t; place(k,t);
            RECT bounds=k>=WALL?left.rect:left.work;
            inside &= t.x>=bounds.left && t.y>=bounds.top && t.x+t.w<=bounds.right && t.y+t.h<=bounds.bottom;
        }
        check(inside,"all tile bounds on left and raised display");
        // Verify 21:9 ultrawide (2560x1080 @ 100% and 3440x1440 @ 125%) tile & Studio layout bounds.
        bool ultraOk = true;
        for (auto &uw : {displays::Screen{nullptr,{0,0,2560,1080},{0,0,2560,1040},L"uw2560",1.f,true,144},
                         displays::Screen{nullptr,{0,0,3440,1440},{0,0,3440,1400},L"uw3440",1.25f,true,144}}) {
            displays::active = uw; area = uw.work; sw = uw.rect.right; sh = uw.rect.bottom;
            ds = min(max(uw.scale, sh / 1080.f) * p.scale * .01f, min(sw / 1110.f, sh / 650.f));
            float stScale = displays::studioScale(uw);
            ultraOk &= (stScale >= uw.scale - 0.01f && DW * stScale <= uw.work.right && DH * stScale <= uw.work.bottom);
            for (int k = 0; k < NWIN; ++k) {
                Tile t; place(k, t);
                RECT bnd = k >= WALL ? uw.rect : uw.work;
                ultraOk &= t.x >= bnd.left && t.y >= bnd.top && t.x + t.w <= bnd.right && t.y + t.h <= bnd.bottom;
            }
        }
        check(ultraOk, "21:9 ultrawide (2560x1080 and 3440x1440) tile and Studio layout bounds");
        displays::active=oldScreen;area=oldArea;ds=oldDs;sw=oldW;sh=oldH;
    }
    {
        auto old=p;
        wchar_t path[MAX_PATH]{};
        DWORD size=GetFullPathNameW((qa+L"prefs-preview.ini").c_str(),MAX_PATH,path,nullptr);
        BYTE bom[]={0xff,0xfe};
        if(size && size<MAX_PATH && writeData(path,{bom,2})){
            ini=path;
            testing=false;
            p.light=p.language=1;
            p.panelDiagnostics=1;
            p.fps=0; // Auto display-Hz FPS must persist as 0 across restart.
            p.display=L"test-monitor";p.overlays=p.magnet=p.appMix=0;p.floating=1;p.tasks={L"QA"};p.daily=1;p.taskDay=20270102;
            settings(true);
            p=Pref{};
            settings(false);
            testing=true;
            check(p.panelDiagnostics == 1, "panel diagnostics opt-in persists");
            check(!p.overlays && !p.magnet && !p.appMix && p.floating && p.daily==1 && p.taskDay==20270102 && p.fps==0,"new preferences and Auto FPS persist in isolated profile");
            check(p.light && p.language && p.display==L"test-monitor" && wstring(pages[0])==L"My studio",
                  "round trip: light, language, display in QA prefs only");
            testing=false;
            auto legacy=[&](bool previewBuild) {
                WritePrivateProfileStringW(L"Teto",nullptr,nullptr,path);
                WritePrivateProfileStringW(L"Teto",L"cfgVer",L"23",path);
                WritePrivateProfileStringW(L"Teto",L"bg",L"3",path);
                WritePrivateProfileStringW(L"Teto",L"custom",L"C:\\test\\old.png",path);
                if(previewBuild) WritePrivateProfileStringW(L"Teto",L"magnet",L"1",path);
                p=Pref{};settings(false);
            };
            legacy(false);
            bool migrated=p.bg==CUSTOM_BG && !p.resolveScene;
            settings(true);
            p=Pref{};settings(false);
            check(migrated && p.bg==CUSTOM_BG && rd(L"sceneId")==L"custom" && rd(L"cfgVer")==L"24",
                  "legacy custom wallpaper survives migration and restart");
            bool removed=removeCustomWallpaper(p.custom);
            settings(true);p=Pref{};settings(false);
            check(removed && p.bg==0 && p.custom.empty() && !p.resolveScene && rd(L"sceneId")==L"protocol-04",
                  "removed custom wallpaper stays removed after saving and reopening profile");
            legacy(true);
            settings(true);p=Pref{};settings(false);
            bool pending=p.resolveScene && p.bg==3;
            p.resolveScene=0;settings(true);
            p=Pref{};settings(false);
            check(pending && !p.resolveScene && p.bg==3 && rd(L"sceneId")==L"machine-love" && !p.custom.empty(),
                  "ambiguous preview keeps Machine Love until explicit choice, prompt only once");
            testing=true;
            DeleteFileW(path);
        }else check(false,"isolated prefs file");
        p=old;
        english.store(false);
    }
    song=sampleTrack();
    trackMetadata(song,song.sourceAumid,L"Tetoris",L"Hiiragi Magnetite");
    song.playing=true;
    song.duration=143;
    song.position=58;
    song.sample=now();
    for(const auto &file:p.pins) {
        DockApp item;
        auto icon=std::make_shared<DockIcon>();
        icon->img=taskbar::shellImage(file,item.name);
        item.icon=icon;
        pins.push_back(item);
    }
    load.read();
    hotkey=zenHotkey=true;
    desktopQa();
    for(int lang=0;lang<2;lang++)for(int day=0;day<2;day++){
        p.language=lang;
        english.store(lang!=0);
        p.light=day;
        for(page=0;page<=6;page++){
            motion.snapPage(page);
            Surface s(DW,DH);
            { C c(s.bitmap.get(),1,&studioButtons,ink,STUDIO); studioDraw(c); }
            wstring tag=wstring(lang?L"EN-":L"RU-")+(day?L"light-":L"dark-")+num(page);
            checkPng(s.bitmap.get(),qa+tag+L".png");
            if(page==2) check(studioButtons.detect(CX+546,98)==A_ALIGN_WIDGETS &&
                             studioButtons.detect(CX+704,98)==A_SNAP,"align and reset are distinct actions");
            if(page==0){
                auto at=[](int x,int y){return studioButtons.detect(float(x),float(y));};
                check(at(525,634)==A_IMPORT && at(967,464)==A_PLAY && at(113,402)==A_TAB+1 &&
                      at(891,30)==A_THEME && at(847,30)==A_LANG && at(767,30)==A_SCREEN &&
                      at(155,641)==A_SELECT+1 && at(326,641)==A_SELECT+2 &&
                      at(896,639)==A_DOCK && at(1051,639)==A_ISLAND && at(1060,561)==A_ENABLE,
                      "poster navigation, import, player, language, theme, screen and switches");
            }
        }
    }
    page=0;
    customWallpaperQa();
    wallpaperLibraryQa();
    musicOverlayLayoutQa();
    notesWidgetCopyExpandQa();
    dockSizeAndOverflowQa();
    {
        constexpr int width=1343, height=101, stride=width+3;
        vector<uint32_t> pixels(stride*height);
        for (size_t i=0; i<pixels.size(); ++i) pixels[i]=U(i);
        vector<uint8_t> out;
        bool identical=true;
        for (int direction : {1,-1}) for (int cap : {900,1280,1300,1440}) {
            int w=0,h=0;
            downsampleBgraOpaque(reinterpret_cast<const uint8_t*>(pixels.data()),direction*stride*4,
                                 width,height,out,w,h,cap);
            identical &= w==min(cap,width) && h>0 && out.size()==size_t(w)*h*4;
            for (int y=0;y<h && identical;++y) {
                int row=y*height/h;
                if (direction<0) row=height-1-row;
                for (int x=0;x<w;++x) {
                    U expected=pixels[row*stride+x*width/w] | 0xff000000u;
                    if (reinterpret_cast<const U*>(out.data())[y*w+x]!=expected) { identical=false; break; }
                }
            }
        }
        check(identical,"preview pixels exact for padded, inverted, full-size and scaled input");
    }
    {
        IdleGraphicsBudget idle;
        check(!idle.due(true, 1) && !idle.due(true, 9999) && !idle.due(false, 10002) &&
              !idle.due(true, 10100) && idle.due(true, 20100) && !idle.due(true, 30100) &&
              !idle.due(false, 30200) && !idle.due(true, 30300) && idle.due(true, 40300),
              "idle trim waits ten seconds, runs once and resets on activity");
        IdleGraphicsBudget clockBudget;
        bool deferred=true;
        for (Ticks t=1;t<=10001;t+=1000) {
            deferred &= !clockBudget.due(true,t,true);
            if(t<10001) deferred &= !clockBudget.due(true,t+16,false);
        }
        check(deferred && clockBudget.due(true,10017,false) && !clockBudget.due(true,11017,false),
              "periodic dock clock repaint defers idle trim without starving it");
        Surface src(211,137), dst(903,531), reference(903,531);
        for (int j=0; j<src.h; ++j)
            for (int i=0; i<src.w; ++i)
                reinterpret_cast<U*>(src.data)[j*src.w+i]=0xff000000u | (j<<16) | (i*j);
        bool exact=true;
        for (bool fade : {false,true}) {
            float radius=fade?12.f:0.f, alpha=fade?.65f:1.f;
            {
                C c(reference.bitmap.get(),1,nullptr,ink);
                exact &= studioRaster::draw<4096>(c,*src.bitmap,0,0,903,531,radius,.5f,.5f,alpha);
            }
            studioRaster::release();
            {
                C c(dst.bitmap.get(),1,nullptr,ink);
                exact &= studioRaster::draw(c,*src.bitmap,0,0,903,531,radius,.5f,.5f,alpha);
            }
            if (memcmp(reference.data,dst.data,size_t(dst.w)*dst.h*4)!=0) {
                for (int i=0;i<dst.w*dst.h;i++) {
                    if (memcmp(reference.data+4*i,dst.data+4*i,4)!=0) {
                        logTest("Studio pixel mismatch at %d,%d fade=%d",i%dst.w,i/dst.w,int(fade));
                        break;
                    }
                }
                exact=false;
            }
        }
        // TransformPoints includes device rounding (e.g. 903 logical -> 904 device pixels).
        check(exact, "Studio bands match full-frame pixels for opaque and translucent photos");
        check(!studioRaster::mapX.empty() && studioRaster::buffer.capacity()<=studioRaster::mapX.size()*64,
              "Studio scratch is bounded by 64 device rows");
    }
    mainBuf.reset(48,48);
    releaseStudioSurfaces();
    bool inactiveReleased=!mainBuf.bitmap;
    for(int i=0;i<BUILTIN_BG;++i)
        if(i!=p.bg)inactiveReleased &= !videoMgr.posters[i] && !thumb[i];
    check(inactiveReleased && preview((p.bg+1)%BUILTIN_BG),"minimized Studio releases off-screen bitmaps and restores on demand");
    check(!videoMgr.uiPreview.thread && !videoMgr.desk.thread,"painting four studios does not open a decoder");
    {
        LiveVideo v;
        HANDLE hold=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        v.thread=CreateThread(nullptr,0,[](void *e)->DWORD {
            WaitForSingleObject(e,1500); return 0;
        },hold,0,nullptr);
        v.path=L"synthetic";
        v.cpuPixels.assign(64,255);
        v.previewPx.resize(4096); v.uiPreviewData.resize(4096);
        bool deferred=!v.close() && !v.isOpen() && v.thread && v.cpuPixels.size()==64;
        SetEvent(hold);
        bool done=v.close(INFINITE) && !v.thread && !v.cpuPixels.capacity() && !v.previewPx.capacity() && !v.uiPreviewData.capacity();
        check(deferred && done,"defer cleanup until reader exits, then release");
        CloseHandle(hold);
    }
    if (videoRuntime.ensure()) {
        bool ok=true;
        for(int i:{0,1,2,3,4,5,0}) {
            wstring wanted=videoMgr.resolveSlotPath(i);
            Ticks until=now()+4000;
            auto &v=videoMgr.uiPreview;
            do {
                videoMgr.sync(false,0,false,true,i,false,false);
                if(v.path==wanted && v.isOpen() && v.frameSeq.load())break;
                Sleep(12);
            } while(now()<until);
            ok &= v.isOpen() && v.path==wanted && v.frameSeq.load()>0 && v.getPreviewBitmap() && v.cpuPixels.capacity()==0;
            HANDLE handle=v.thread;
            videoMgr.liveFrame((i+1)%BUILTIN_BG);
            ok &= handle==v.thread && v.path==wanted && !v.stopFlag.load();
        }
        check(ok,"decode 0..5,0 and hold current stream during crossfade");
        auto &v=videoMgr.uiPreview;
        v.setPaused(true);
        Sleep(120);
        auto n=v.frameSeq.load();
        Sleep(120);
        bool stopped=n==v.frameSeq.load();
        v.setPaused(false);
        for(int j=0;j<90 && v.frameSeq.load()==n;j++)Sleep(12);
        check(stopped && n<v.frameSeq.load(),"video pause and resume");
        v.setPaused(true);
        EnterCriticalSection(&v.frameLock);
        v.setWantPreview(false);
        bool released=!v.uiPreviewBmp && !v.uiPreviewData.capacity() && !v.previewPx.capacity();
        LeaveCriticalSection(&v.frameLock);
        check(released,"hidden preview returns pixel storage without closing player");
        // Verify maxFps pacing throttles published frame rate without stalling playback.
        v.setPaused(false);
        v.setMaxFps(15);
        Sleep(100);
        uint64_t pubStart = v.publishedFrames.load();
        Ticks paceT0 = now();
        Sleep(700);
        uint64_t pubDelta = v.publishedFrames.load() - pubStart;
        Ticks paceMs = max<Ticks>(1, now() - paceT0);
        double pubFps = double(pubDelta) * 1000.0 / double(paceMs);
        logTest("Video maxFps=15 pacing: published=%llu in %llu ms (%.1f fps, source=%d)",
                (unsigned long long)pubDelta, paceMs, pubFps, v.sourceFps.load());
        check(pubDelta >= 5 && pubFps <= 20.0, "Video maxFps caps published frame rate cleanly");
        v.close(INFINITE);
        // 20 rapid wallpaper switches: verify zero GDI/USER growth and clean video teardown.
        GuiCounts swBefore;
        bool swOk = true;
        for (int s = 0; s < 20; ++s) {
            int slot = s % BUILTIN_BG;
            wstring wp = videoMgr.resolveSlotPath(slot);
            videoMgr.sync(false, 0, false, true, slot, false, false);
            Ticks lim = now() + 2500;
            while (now() < lim && !(v.isOpen() && v.path == wp && v.frameSeq.load() > 0)) {
                videoMgr.sync(false, 0, false, true, slot, false, false);
                Sleep(10);
            }
            swOk &= v.isOpen() && v.path == wp && v.frameSeq.load() > 0;
        }
        v.close(INFINITE);
        GuiCounts swAfter;
        logTest("20 wallpaper video switches GDI %lu -> %lu USER %lu -> %lu",
                swBefore.gdi, swAfter.gdi, swBefore.user, swAfter.user);
        check(swOk && swBefore.same(swAfter), "20 wallpaper switches hold GDI/USER steady with clean teardown");
    } else {
        logTest("SKIP Media Foundation runtime unavailable on this host");
    }
    pins.clear();
    RECT oldWork{0,0,1920,1040},expanded{0,0,1920,1080},smaller{0,0,1280,720};
    check(canRestoreWorkArea(oldWork,expanded,expanded) && !canRestoreWorkArea(oldWork,expanded,smaller)
        && !canRestoreWorkArea(RECT{},expanded,expanded),"restore only matching work area geometry");
    POINT menu=systray::clampPopupPos(-1300,-740,300,400,RECT{-1280,-720,0,0},8);
    check(menu.x>=-1272 && menu.y>=-712 && menu.x+300<=-8 && menu.y+400<=-8,"negative monitor popup clamped");
    check(updater::isNewerVersion(L"v2.4.1", L"2.4.1-rc2") &&
          !updater::isNewerVersion(L"v2.4.0", L"2.4.1-rc2"), "RC accepts stable release without downgrade");
    check(updater::isNewerVersion(L"v2.4.0",L"2.4.0-preview") &&
          !updater::isNewerVersion(L"2.3.1",L"2.4.0-preview"),"stable update after preview");
    check(studioRaster::pack(studioRaster::split(0xa0987301u))==0xa0987301u &&
          studioRaster::pack(studioRaster::blend(studioRaster::split(0xff0000ff),studioRaster::split(0xffff0000),128))==0xff800080,
          "premultiplied pixel lanes and half-weights");
    {
        p.light=0; english.store(false); motion.snapPage(0);
        bool inRange=true;
        for(float scale:{.75f,1.25f,1.5f}){
            Surface s(int(DW*scale),int(DH*scale));
            for(int i:{1,2,3,4,5,0}){
                choice=i;
                motion.snapHero(i);
                { C c(s.bitmap.get(),scale,&studioButtons,ink,STUDIO);studioDraw(c); }
                for(auto &b:studioButtons.hits) inRange &= b.x>=0&&b.y>=0&&b.x+b.w<=DW&&b.y+b.h<=DH;
                if(scale==1.5f)checkPng(s.bitmap.get(),qa+L"Scene-"+num(i)+L".png");
            }
        }
        check(inRange,"poster controls are inside window across DPI and scenes");
        studioRaster::release();
    }
    // OFFLINE_STUDIO
    logTest("total failures=%d",failures);
    fclose(logfp);
    return failures?5:0;
}
