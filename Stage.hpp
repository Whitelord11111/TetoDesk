#pragma once
#include "Desktop.hpp"

// Logical scene numbers may grow independently of the fixed renderer slots.
bool browseScene(int pos) {
    if(pos<0 || pos>=wallLib::total()) return false;
    int old=choice;
    if(pos>=BUILTIN_BG) {
        const auto &file=wallLib::files[pos-BUILTIN_BG];
        if(p.custom!=file) {
            if(p.bg==CUSTOM_BG && p.applied.empty()) p.applied=p.custom;
            videoMgr.forgetCustom(false,true);
            thumb[CUSTOM_BG].reset();
            customImageRetry=0;
            p.custom=file;
            if(old==CUSTOM_BG) motion.snapHero(CUSTOM_BG);
        }
        choice=CUSTOM_BG;
        wallLib::reveal();
    } else choice=pos;
    motion.onHeroChange(old,choice);
    if(videoBridge.onSelect) videoBridge.onSelect(choice);
    return true;
}

void stepScene(int dir) {
    int n=wallLib::total();
    browseScene((wallLib::current()+dir+n)%n);
}

// Fullscreen showcase (Familiar 2.0 immersive HUD, frame_19.png), welcome, and restart countdown overlays.
void stageDraw(C &c, int type, float elapsed, int width, int height, bool demo = false) {
    c.scope = SHOW;
    c.g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    int w = width, h = height;
    bool hello = type == 2;
    float scale = min(w / 1440.f, h / 810.f);
    if (type == 1) {
        if (stageWall) {
            Bitmap *frame = (videoBridge.hasVideo && videoBridge.liveFrame && videoBridge.hasVideo(choice))
                                ? videoBridge.liveFrame(choice)
                                : nullptr;
            c.img(frame ? frame : stageArt.get(), 0, 0, float(w), float(h));
            ambient(c, p.effect, 0, 0, float(w), float(h), phase(), !p.audio || demo);
        } else {
            visual(c, p.mode, 0, 0, float(w), float(h), phase(), !p.audio || demo);
        }
        if (now() <= showHint || demo) {
            auto st = c.g.Save();
            c.g.ScaleTransform(scale, scale);
            float logicalW = w / scale, logicalH = h / scale;

            // Top floating smoked obsidian title banner (frame_19.png)
            float topW = min(560.f, logicalW - 140.f);
            c.fade(36, 28, topW, 64, 14, 0xc80b0d12, 0xd407080b, true);
            c.box(36, 28, topW, 64, 14, 0, 0x2cffffff);
            c.hairlineTop(36, 28, topW, 14, 0x24ffffff);
            c.tetoMark(54, 49, 20, ac);
            wstring title = stageWall ? themeName(choice) : scene[p.mode];
            const wchar_t *sceneDesc[11] = {
                tr(L"3D-тор с аудиореактивной матрицей", L"Audio-reactive 3D torus"),  tr(L"Звёздный гиперпереход и оптика", L"Interstellar jump and lens effects"),
                tr(L"Освещённая планета с кольцами", L"Illuminated ringed planet"),      tr(L"Кристаллическая фрактальная решётка", L"Crystalline fractal lattice"),
                tr(L"Северное сияние над замёрзшим озером", L"Northern lights over a frozen lake"), tr(L"Слоистые металлические волны шёлка", L"Layered metallic silk waves"),
                tr(L"Студийный анализатор спектра", L"Studio spectrum analyzer"),       tr(L"Восходящие искры ритма", L"Rising sparks on the beat"),
                tr(L"Резонансный контур пульса", L"Pulsing resonance contour"),          tr(L"Точный осциллограф сигнала", L"Precision oscilloscope"),
                tr(L"Двойная фазовая спираль", L"Dual phase spiral")};
            wstring sub = stageWall ? (videoBridge.hasVideo && videoBridge.hasVideo(choice)
                                           ? tr(L"Живая видеосцена · Касане Тето", L"Live wallpaper · Kasane Teto")
                                           : tr(L"Интерактивная сцена рабочего стола", L"Interactive desktop scene"))
                                    : sceneDesc[clamp(p.mode, 0, 10)];
            c.tx(title, 86, 36, topW - 102, 24, 17, 0xffffffff, 1);
            c.tx(sub, 86, 61, topW - 102, 18, 12.5f, muted);

            // Top-right close icon button
            c.btn(A_STOP, logicalW - 76, 28, 40, 40, L"", 0xe711, 2);

            // Bottom floating Familiar 2.0 HUD (frame_19.png): now-playing mini bar + 3 pill actions
            float hudX = 36.f;
            float mpY = logicalH - 122.f;
            float mpW = 432.f, mpH = 44.f;
            c.fade(hudX, mpY, mpW, mpH, 12, 0xd00c0d12, 0xdc07080b, true);
            c.box(hudX, mpY, mpW, mpH, 12, 0, 0x2cffffff);
            c.hairlineTop(hudX, mpY, mpW, 12, 0x22ffffff);

            auto mpBtn = [&](int id, float bx, wchar_t ico) {
                c.hit(id, bx, mpY + 8.f, 28.f, 28.f);
                float hv = c.hoverT(id);
                c.box(bx, mpY + 8.f, 28.f, 28.f, 7.f, mix(0x18ffffff, 0x30ffffff, hv), 0x20ffffff);
                c.ic(ico, bx + 14.f, mpY + 22.f, 12.5f, fg);
            };
            mpBtn(A_PREV, hudX + 10.f, 0xe892);
            mpBtn(A_PLAY, hudX + 44.f, song.playing ? 0xe769 : 0xe768);
            mpBtn(A_NEXT, hudX + 78.f, 0xe893);
            c.tx(currentTitle(), hudX + 118.f, mpY + 5.f, mpW - 130.f, 18.f, 12.5f, fg, 1);
            c.tx(currentBy(), hudX + 118.f, mpY + 23.f, mpW - 130.f, 16.f, 11.f, muted);

            // 3 crisp pill buttons directly below (Pause | Switch Scene [white primary] | Exit)
            float pillY = logicalH - 68.f;
            auto hudPill = [&](int id, float px, float pw, const wstring &lbl, bool primary) {
                c.hit(id, px, pillY, pw, 34.f);
                float hv = c.hoverT(id);
                float pr = c.pressT(id);
                auto pst = c.g.Save();
                if (pr > 0.002f) {
                    float sc = 1.f - 0.03f * pr;
                    c.g.TranslateTransform(px + pw * .5f, pillY + 17.f);
                    c.g.ScaleTransform(sc, sc);
                    c.g.TranslateTransform(-(px + pw * .5f), -(pillY + 17.f));
                }
                U fill = primary ? mix(0xfff2f2f5, 0xffffffff, hv) : mix(0xd20b0c10, 0xe61c1d22, hv);
                U border = primary ? 0 : mix(0x2effffff, 0x48ffffff, hv);
                U inkCol = primary ? 0xff0a0a0d : fg;
                c.box(px, pillY, pw, 34.f, 17.f, fill, border);
                c.tx(lbl, px + 8.f, pillY, pw - 16.f, 34.f, 12.5f, inkCol, 1, 1);
                c.g.Restore(pst);
            };
            hudPill(A_PAUSE, hudX, 116.f, paused ? tr(L"Продолжить", L"Resume") : tr(L"Пауза", L"Pause"), false);
            hudPill(stageWall ? A_STEP : A_VISNEXT, hudX + 126.f, 152.f, tr(L"Сменить сцену", L"Change scene"), true);
            hudPill(A_STOP, hudX + 288.f, 96.f, tr(L"Выход", L"Exit"), false);

            c.g.Restore(st);
        }
        return;
    }

    c.img(stageArt.get(), 0, 0, float(w), float(h));
    // Calm neutral dark scrim on left side so typography rests cleanly without color wash
    c.fade(0, 0, w * .68f, float(h), 0, 0xe8141415, 0x00141415, false);
    c.fade(0, 0, float(w), float(h), 0, 0x00141415, 0x64141415, true);

    c.g.ScaleTransform(scale, scale);
    float x = (w / scale) * .076f, y = (h / scale) * .5f - 140.f;

    c.tetoMark(x, y, 28, ac);
    c.tx(L"Teto Desk", x + 38, y + 2, 120, 26, 17, fg, 1);
    c.box(x + 124, y + 5, 28, 20, 4, panel, edge);
    c.mono(L"04", x + 124, y + 5, 28, 20, 11, muted, 1);

    c.tx(hello ? tr(L"С возвращением", L"Welcome back") : tr(L"До скорого", L"See you soon"), x - 2, y + 64, 760, 76, 56, fg, 2);
    float duration = type == 4 ? 10.f : hello ? 3.5f : 5.f;
    wstring caption = hello       ? dateStr(today(), L"dddd, d MMMM") + L" · " + hourStr(today())
                      : type == 4 ? fmt(tr(L"Перезапуск через %d с", L"Restarting in %d s"), max(0, (int)ceilf(10 - elapsed)))
                                  : tr(L"Предпросмотр экрана перезапуска", L"Restart preview");
    c.tx(caption, x, y + 156, 560, 32, 20, muted);

    c.box(x, y + 224, 384, 4, 2, 0x2cffffff);
    c.box(x, y + 224, 384 * min(1.f, elapsed / duration), 4, 2, ac);
    c.tx(type == 4 ? tr(L"Esc или щелчок для отмены", L"Press Esc or click to cancel") : tr(L"Esc или щелчок, чтобы закрыть", L"Press Esc or click to close"), x, y + 244, 480, 24,
         14, muted);
}

void finishShow() {
    if (!showWnd) return;
    HWND h = showWnd;
    showWnd = nullptr;
    showType = 0;
    DestroyWindow(h);
    stageBuf.reset();
    stageArt.reset();
    musicEditor.releaseScratch();
    screenButtons = Buttons{};
    nextCheck = 0;
    setTimerRate(32);
    if (!IsWindowVisible(mainWnd)) purge();
}

void loadStageArt() {
    if (stageWall || showType != 1) {
        int lim = max({2048, sw, sh});
        stageArt = artwork(showType == 2 ? 1 : showType == 1 ? choice : 2, lim);
        if (!stageArt) stageArt = artwork(0, lim);
    }
}

void beginShow(int type, bool withWall = false) {
    dockOverflowMenu.hide();
    winPeek.hide();
    if (showWnd) finishShow();
    showType = type;
    stageWall = withWall;
    loadStageArt();
    showStart = now();
    showHint = showStart + 2800;
    screenLast = 0;
    showWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, screenClass, L"Teto Desk", WS_POPUP, displays::active.rect.left, displays::active.rect.top, sw,
                              sh, nullptr, nullptr, inst, nullptr);
    if (!showWnd) {
        showType = 0;
        stageArt.reset();
        notify(tr(L"Не удалось открыть просмотр", L"Could not open preview"));
        return;
    }
    if (testing) {
        SetWindowPos(showWnd, HWND_NOTOPMOST, -sw - 80, -sh - 80, sw, sh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(showWnd, SW_SHOW);
        SetForegroundWindow(showWnd);
        SetFocus(showWnd);
    }
    setTimerRate(type == 1 ? 1000 / displays::fps() : 32);
}

void changeShow(int dir) {
    if (showType != 1) return;
    if (stageWall) {
        stepScene(dir);
        loadStageArt();
    } else
        p.mode = (p.mode + dir + 11) % 11;
    showHint = now() + 2400;
    InvalidateRect(showWnd, nullptr, FALSE);
}

void restartPc() {
    wchar_t path[MAX_PATH];
    if (!GetSystemDirectoryW(path, MAX_PATH)) return;
    wstring f = wstring(path) + L"\\shutdown.exe";
    if ((INT_PTR)ShellExecuteW(nullptr, L"open", f.c_str(), L"/r /t 0", nullptr, SW_HIDE) <= 32)
        notify(tr(L"Windows не приняла команду перезагрузки", L"Windows rejected the restart request"));
}

LRESULT CALLBACK stageProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto stageCoords = [&](LPARAM l) -> std::pair<float, float> {
        float scale = min(sw / 1440.f, sh / 810.f);
        return {GET_X_LPARAM(l) / max(0.25f, scale), GET_Y_LPARAM(l) / max(0.25f, scale)};
    };
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (showType == 1 && LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, screenButtons.hot >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        float seconds = (now() - showStart) / 1000.f;
        int type = showType;
        // Native 1:1 sw x sh rendering with BitBlt (zero nearest-neighbor StretchBlt pixelation!)
        int w = sw, ht = sh;
        int second = int(seconds);
        bool retained = type >= 2 && stageBuf.w == w && stageBuf.h == ht && stageBuf.bitmap &&
                        (type != 4 || screenIndex == second);
        stageBuf.reset(w, ht);
        if (stageBuf.bitmap) {
            if (!retained) {
                C c(stageBuf.bitmap.get(), 1, &screenButtons, bgSidebar, SHOW);
                stageDraw(c, type, seconds, w, ht);
                screenIndex = second;
                BitBlt(dc, 0, 0, sw, sh, stageBuf.dc, 0, 0, SRCCOPY);
            } else {
                float s = min(w / 1440.f, ht / 810.f);
                float duration = type == 4 ? 10.f : type == 2 ? 3.5f : 5.f;
                C c(stageBuf.bitmap.get(), s, nullptr, 1, SHOW);
                float xx = (w / s) * .076f, yy = (ht / s) * .5f - 140.f + 224.f;
                c.box(xx, yy, 384, 4, 2, 0xff2e2e32);
                c.box(xx, yy, 384 * min(1.f, seconds / duration), 4, 2, ac);
                int bx = max(0, int(floorf(xx * s)) - 4);
                int by = max(0, int(floorf(yy * s)) - 4);
                int bw = min(sw - bx, int(ceilf(384.f * s)) + 8);
                int bh = min(sh - by, int(ceilf(4.f * s)) + 8);
                BitBlt(dc, bx, by, bw, bh, stageBuf.dc, bx, by, SRCCOPY);
            }
        }
        EndPaint(h, &ps);
        if ((type == 2 && seconds >= 3.5f) || (type == 3 && seconds >= 5.f))
            finishShow();
        else if (type == 4 && seconds >= 10.f) {
            bool allowed = GetForegroundWindow() == h && !testing && seconds < 12 && !locked;
            finishShow();
            if (allowed)
                restartPc();
            else
                notify(tr(L"Перезапуск отменён", L"Restart canceled"));
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        showHint = now() + 2600;
        if (showType == 1) {
            auto [lx, ly] = stageCoords(lp);
            int hit = screenButtons.detect(lx, ly);
            if (screenButtons.hot != hit) {
                screenButtons.hot = hit;
                InvalidateRect(h, nullptr, FALSE);
            }
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        if (showType != 1) {
            finishShow();
            return 0;
        }
        auto [lx, ly] = stageCoords(lp);
        int hit = screenButtons.detect(lx, ly);
        if (hit < 0 || hit == A_STOP) {
            finishShow();
            return 0;
        }
        screenButtons.down = hit;
        SetCapture(h);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (showType != 1) return 0;
        int id = screenButtons.down;
        screenButtons.down = -1;
        if (GetCapture() == h) ReleaseCapture();
        auto [lx, ly] = stageCoords(lp);
        if (id >= 0 && id == screenButtons.detect(lx, ly)) {
            if (id == A_STOP)
                finishShow();
            else if (id == A_STEP || id == A_VISNEXT)
                changeShow(1);
            else
                useAction(id, SHOW);
        }
        if (showWnd) InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        screenButtons.down = -1;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_RBUTTONDOWN:
    case WM_CLOSE:
        finishShow();
        return 0;
    case WM_KEYDOWN:
        if (showType != 1 || wp == VK_ESCAPE) {
            finishShow();
            return 0;
        }
        if (wp == VK_LEFT || wp == VK_RIGHT) changeShow(wp == VK_LEFT ? -1 : 1);
        if (wp == VK_SPACE) useAction(A_PAUSE, SHOW);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && h == showWnd && showType == 4) PostMessageW(h, WM_CLOSE, 0, 0);
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}
