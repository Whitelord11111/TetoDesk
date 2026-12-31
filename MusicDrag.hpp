#pragma once

// Stage D: lightweight direct on-desktop positioning for the active music wallpaper overlay.
// Uses two compact windows:
//   1) frameWnd: click-through (WS_EX_TRANSPARENT) border around the scene rect only;
//   2) ctrlWnd: compact floating handle + Done / Cancel pill that captures drag input.
// Never captures the full desktop, never turns WALL/FX into input windows, never sets WDA_EXCLUDEFROMCAPTURE.
namespace musicDrag {
constexpr auto frameClass = L"TetoDesk.MusicFrame.1";
constexpr auto ctrlClass = L"TetoDesk.MusicDrag.1";
constexpr int ID_GRAB = 1, ID_DONE = 2, ID_CANCEL = 3;
constexpr int CTRL_W = 296, CTRL_H = 44;

inline HWND frameWnd = nullptr;
inline HWND ctrlWnd = nullptr;
inline Surface frameSurf, ctrlSurf;
inline Buttons ctrlBtns;
inline float ctrlScale = 1.f;
inline bool tracking = false;
inline bool dragging = false;
inline bool releasingCapture = false;
inline POINT grabScreenPt{};
inline MusicPlacement dragStart{};
inline RECT monitorBounds{};

// Pure signed-coordinate drag update (works on negative-X multi-monitor screens without double-DPI).
inline MusicPlacement applyDragDelta(const RECT &mon, const MusicPlacement &start, POINT grab, POINT cur) {
    MusicPlacement out = start;
    out.clampValues();
    if (out.isFullSize()) return out;
    float monW = float(max<LONG>(1, mon.right - mon.left));
    float monH = float(max<LONG>(1, mon.bottom - mon.top));
    auto r0 = musicLayout::computeRect(float(mon.left), float(mon.top), monW, monH, out);
    float nx = r0.x + float(cur.x - grab.x);
    float ny = r0.y + float(cur.y - grab.y);
    musicLayout::posFromTopLeft(float(mon.left), float(mon.top), monW, monH, nx, ny, out.sizePct, out.posX, out.posY);
    return out;
}

inline bool isOurWindow(HWND h) {
    return h && (h == ctrlWnd || h == frameWnd);
}

inline void paintFrame(const RECT &sceneRc) {
    if (!frameWnd || !IsWindow(frameWnd)) return;
    int fw = max(8, int(sceneRc.right - sceneRc.left));
    int fh = max(8, int(sceneRc.bottom - sceneRc.top));
    static bool paintedDragging = false;
    if (frameSurf.bitmap && frameSurf.w == fw && frameSurf.h == fh && paintedDragging == dragging) {
        SetWindowPos(frameWnd, nullptr, sceneRc.left, sceneRc.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    paintedDragging = dragging;
    frameSurf.reset(fw, fh);
    if (!frameSurf.bitmap) return;
    {
        C c(frameSurf.bitmap.get(), 1.f, nullptr, 0, STUDIO);
        c.day = false;
        // High-contrast dark outline + crimson accent border so frame is readable on bright & dark wallpapers.
        c.box(1.f, 1.f, float(fw - 2), float(fh - 2), 8.f, 0, 0x99000000, 3.5f);
        c.box(1.f, 1.f, float(fw - 2), float(fh - 2), 8.f, 0, dragging ? 0xffffffff : op(ac, 240), 1.8f);
        float tk = clamp(min(float(fw), float(fh)) * 0.12f, 10.f, 24.f);
        float x1 = float(fw - 2), y1 = float(fh - 2);
        for (int corner = 0; corner < 4; ++corner) {
            float cx0 = (corner & 1) ? x1 : 2.f;
            float cy0 = (corner & 2) ? y1 : 2.f;
            float dx = (corner & 1) ? -tk : tk;
            float dy = (corner & 2) ? -tk : tk;
            c.line(cx0, cy0, cx0 + dx, cy0, 0xffffffff, 2.5f);
            c.line(cx0, cy0, cx0, cy0 + dy, 0xffffffff, 2.5f);
        }
    }
    frameSurf.present(frameWnd, sceneRc.left, sceneRc.top, -1, 255);
    SetWindowPos(frameWnd, HWND_TOPMOST, sceneRc.left, sceneRc.top, fw, fh, SWP_SHOWWINDOW | SWP_NOACTIVATE);
}

inline void paintCtrl(const RECT &sceneRc) {
    if (!ctrlWnd || !IsWindow(ctrlWnd)) return;
    ctrlScale = clamp(ds, 0.85f, 2.f);
    int cw = max(1, int(ceilf(CTRL_W * ctrlScale)));
    int ch = max(1, int(ceilf(CTRL_H * ctrlScale)));
    ctrlSurf.reset(cw, ch);
    if (!ctrlSurf.bitmap) return;

    const auto &mon = monitorBounds;
    int cx = (sceneRc.left + sceneRc.right - cw) / 2;
    int cy = sceneRc.top - ch - int(lroundf(10.f * ctrlScale));
    if (cy < mon.top + 8) cy = sceneRc.top + int(lroundf(12.f * ctrlScale));
    cx = clamp(cx, int(mon.left) + 8, max(int(mon.left) + 8, int(mon.right) - cw - 8));
    cy = clamp(cy, int(mon.top) + 8, max(int(mon.top) + 8, int(mon.bottom) - ch - 8));

    {
        C c(ctrlSurf.bitmap.get(), ctrlScale, &ctrlBtns, 0, STUDIO);
        c.day = p.light != 0;
        const bool light = p.light != 0;
        {
            bool prevDay = c.day;
            c.day = false;
            c.fade(0.f, 0.f, float(CTRL_W), float(CTRL_H), 12.f,
                   light ? 0xf2fcfcfd : 0xe814151b, light ? 0xf2eff2f7 : 0xec0d0e13, true);
            c.box(0.5f, 0.5f, float(CTRL_W - 1), float(CTRL_H - 1), 12.f, 0,
                  dragging ? op(ac, 235) : (light ? 0x2a000000 : 0x30ffffff), 1.2f);
            c.day = prevDay;
        }

        // Dedicated drag handle area on the left
        bool grabHot = c.hit(ID_GRAB, 4.f, 4.f, 128.f, 36.f);
        if (grabHot || dragging)
            c.box(4.f, 4.f, 128.f, 36.f, 8.f, op(ac, dragging ? 38 : 22), op(ac, dragging ? 140 : 60));
        c.ic(0xe7c2, 22.f, 22.f, 14.5f, dragging ? ac : fg);
        c.tx(tr(L"Перетащить", L"Drag"), 36.f, 4.f, 92.f, 36.f, 12.5f, fg, 1);

        // Cancel & Done compact action buttons
        c.btn(ID_CANCEL, 136.f, 6.f, 72.f, 32.f, tr(L"Отмена", L"Cancel"), 0, 0);
        c.btn(ID_DONE, 212.f, 6.f, 78.f, 32.f, tr(L"Готово", L"Done"), 0xe73e, 1);
    }
    ctrlSurf.present(ctrlWnd, cx, cy, -1, 255);
    SetWindowPos(ctrlWnd, HWND_TOPMOST, cx, cy, cw, ch, SWP_SHOWWINDOW | SWP_NOACTIVATE);
}

inline void sync() {
    if (!musicEditor.onDesktop) return;
    monitorBounds = displays::active.rect;
    float monW = float(max<LONG>(1, monitorBounds.right - monitorBounds.left));
    float monH = float(max<LONG>(1, monitorBounds.bottom - monitorBounds.top));
    RECT sceneRc = musicLayout::toPixelRect(
        musicLayout::computeRect(float(monitorBounds.left), float(monitorBounds.top), monW, monH, musicEditor.draft));
    paintFrame(sceneRc);
    paintCtrl(sceneRc);
}

inline void destroyWindows() {
    dragging = false;
    releasingCapture = false;
    tracking = false;
    ctrlBtns = Buttons{};
    if (ctrlWnd && GetCapture() == ctrlWnd) {
        releasingCapture = true;
        ReleaseCapture();
        releasingCapture = false;
    }
    if (ctrlWnd && IsWindow(ctrlWnd)) DestroyWindow(ctrlWnd);
    if (frameWnd && IsWindow(frameWnd)) DestroyWindow(frameWnd);
    ctrlWnd = nullptr;
    frameWnd = nullptr;
    frameSurf.reset();
    ctrlSurf.reset();
}

inline void stop(bool keepChanges, bool restoreStudio = true) {
    if (!musicEditor.onDesktop && !ctrlWnd && !frameWnd) return;
    bool wasStudio = musicEditor.studioWasVisible;
    if (!keepChanges) musicEditor.draft = musicEditor.beforeDeskDrag;
    musicEditor.onDesktop = false;
    destroyWindows();
    refreshDesktopMusicOverlay();
    if (restoreStudio && wasStudio && !closing && !locked && mainWnd && IsWindow(mainWnd)) {
        showStudio(4);
    }
}

inline LRESULT CALLBACK frameProc(HWND h, UINT m, WPARAM wp, LPARAM lp);
inline LRESULT CALLBACK ctrlProc(HWND h, UINT m, WPARAM wp, LPARAM lp);

inline void ensureClasses() {
    static bool registered = false;
    if (registered) return;
    registered = true;
    auto reg = [](const wchar_t *name, WNDPROC proc) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.hInstance = inst;
        wc.lpfnWndProc = proc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = name;
        RegisterClassExW(&wc);
    };
    reg(frameClass, frameProc);
    reg(ctrlClass, ctrlProc);
}

inline bool start() {
    if (!musicEditor.open || closing || locked || showWnd || paused || !p.overlays || recovery::safe || !deskOn() || !wallRenderActive()) return false;
    if (p.effect != 5 || p.mode != musicEditor.mode) return false;
    if (musicEditor.draft.isFullSize()) return false;
    if (musicEditor.onDesktop) {
        sync();
        return true;
    }
    ensureClasses();

    musicEditor.beforeDeskDrag = musicEditor.draft;
    musicEditor.studioWasVisible = mainWnd && IsWindowVisible(mainWnd) != FALSE;
    musicEditor.startDisplayKey = displays::active.key;
    musicEditor.mockupDragging = false;
    monitorBounds = displays::active.rect;

    if (!testing && mainWnd && IsWindowVisible(mainWnd)) ShowWindow(mainWnd, SW_HIDE);

    frameWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                               frameClass, L"", WS_POPUP, monitorBounds.left, monitorBounds.top, 64, 64,
                               nullptr, nullptr, inst, nullptr);
    ctrlWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                              ctrlClass, L"", WS_POPUP, monitorBounds.left, monitorBounds.top, CTRL_W, CTRL_H,
                              nullptr, nullptr, inst, nullptr);
    if (!frameWnd || !ctrlWnd) {
        destroyWindows();
        if (!testing && musicEditor.studioWasVisible && mainWnd) showStudio(4);
        return false;
    }

    musicEditor.onDesktop = true;
    sync();
    if (!testing && ctrlWnd) SetForegroundWindow(ctrlWnd);
    refreshDesktopMusicOverlay();
    return true;
}

inline LRESULT CALLBACK frameProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, wp, lp);
}

inline LRESULT CALLBACK ctrlProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    float x = float(GET_X_LPARAM(lp)) / max(0.25f, ctrlScale);
    float y = float(GET_Y_LPARAM(lp)) / max(0.25f, ctrlScale);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            bool onGrab = dragging || ctrlBtns.hot == ID_GRAB;
            SetCursor(LoadCursorW(nullptr, onGrab ? IDC_SIZEALL : (ctrlBtns.hot >= 0 ? IDC_HAND : IDC_ARROW)));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        if (!tracking) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
            tracking = TrackMouseEvent(&tme) != FALSE;
        }
        if (dragging) {
            POINT cur{};
            GetCursorPos(&cur);
            MusicPlacement next = applyDragDelta(monitorBounds, dragStart, grabScreenPt, cur);
            if (next != musicEditor.draft) {
                musicEditor.draft = next;
                sync();
                refreshDesktopMusicOverlay();
            }
            return 0;
        }
        int hit = ctrlBtns.detect(x, y);
        if (hit != ctrlBtns.hot) {
            ctrlBtns.hot = hit;
            sync();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        tracking = false;
        if (!dragging && ctrlBtns.hot != -1) {
            ctrlBtns.hot = -1;
            sync();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        int hit = ctrlBtns.detect(x, y);
        ctrlBtns.down = hit;
        if (hit == ID_GRAB) {
            dragging = true;
            GetCursorPos(&grabScreenPt);
            dragStart = musicEditor.draft;
            SetCapture(h);
            sync();
        } else if (hit >= 0) {
            SetCapture(h);
            sync();
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int down = ctrlBtns.down;
        ctrlBtns.down = -1;
        bool wasDrag = dragging;
        dragging = false;
        if (GetCapture() == h) {
            releasingCapture = true;
            ReleaseCapture();
            releasingCapture = false;
        }
        if (wasDrag) {
            sync();
            return 0;
        }
        int hit = ctrlBtns.detect(x, y);
        if (down == ID_DONE && hit == ID_DONE) {
            stop(true, true);
            commitMusicEditor();
            return 0;
        }
        if (down == ID_CANCEL && hit == ID_CANCEL) {
            stop(false, true);
            return 0;
        }
        sync();
        return 0;
    }
    case WM_CANCELMODE:
        if (GetCapture() == h) {
            releasingCapture = true;
            ReleaseCapture();
            releasingCapture = false;
        }
        [[fallthrough]];
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && musicEditor.onDesktop) PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_CAPTURECHANGED:
        if (!releasingCapture && (dragging || ctrlBtns.down >= 0)) {
            dragging = false;
            ctrlBtns.down = -1;
            if (musicEditor.onDesktop) sync();
        }
        return 0;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) {
            stop(false, true);
            return 0;
        }
        if (wp == VK_RETURN) {
            stop(true, true);
            commitMusicEditor();
            return 0;
        }
        int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 500 : 100;
        int dx = (wp == VK_LEFT ? -step : wp == VK_RIGHT ? step : 0);
        int dy = (wp == VK_UP ? -step : wp == VK_DOWN ? step : 0);
        if ((dx || dy) && !musicEditor.draft.isFullSize()) {
            musicEditor.draft.posX = clamp(musicEditor.draft.posX + dx, 0, 10000);
            musicEditor.draft.posY = clamp(musicEditor.draft.posY + dy, 0, 10000);
            sync();
            refreshDesktopMusicOverlay();
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        stop(false, true);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
} // namespace musicDrag
