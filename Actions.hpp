#pragma once
#include "Stage.hpp"

bool confirm(const wstring &s) {
    if (testing) return false;
    modal = true;
    bool yes = MessageBoxW(IsWindowVisible(mainWnd) ? mainWnd : nullptr, s.c_str(), L"Teto Desk",
                           MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2 | MB_SETFOREGROUND) == IDYES;
    modal = false;
    return yes;
}

struct Query {
    wstring label, note, value;
    bool done = false, ok = false, secret = false;
    HWND edit;
    HFONT font;
    HBRUSH editBg;
    int limit;
};

LRESULT CALLBACK queryProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto *q = (Query *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_CREATE) {
        q = (Query *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)q);
        q->font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, 0, FONT_UI);
        q->editBg = CreateSolidBrush(RGB(0x23, 0x23, 0x25));
        q->edit = CreateWindowExW(0, L"EDIT", q->value.c_str(),
                                  WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP |
                                  (q->secret ? ES_PASSWORD : 0), 24, 80, 432,
                                  32, h, (HMENU)3, inst, nullptr);
        SendMessageW(q->edit, EM_SETLIMITTEXT, q->limit, 0);
        SendMessageW(q->edit, WM_SETFONT, (WPARAM)q->font, 1);
        SendMessageW(q->edit, EM_SETSEL, 0, -1);
        return 0;
    }
    if (q) switch (m) {
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wp;
            SetTextColor(hdc, RGB(0xed, 0xed, 0xed));
            SetBkColor(hdc, RGB(0x23, 0x23, 0x25));
            return (LRESULT)q->editBg;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            auto dc = BeginPaint(h, &ps);
            Surface s(480, 192);
            {
                C c(s.bitmap.get(), 1, nullptr, ink, STUDIO);
                c.box(0, 0, 480, 192, 0, ink, edgeHi);
                c.tetoMark(24, 20, 22, ac);
                c.tx(q->label, 58, 16, 396, 26, 16, fg, 1);
                c.tx(q->note, 58, 42, 396, 20, 12.5f, muted);
                c.btn(-1, 212, 132, 108, 36, L"Отмена", 0, 0);
                c.btn(-1, 332, 132, 124, 36, L"Сохранить", 0xe73e, 1);
            }
            BitBlt(dc, 0, 0, 480, 192, s.dc, 0, 0, SRCCOPY);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            if (y >= 132 && y <= 168 && x >= 212 && x <= 456) {
                q->ok = x >= 332;
                q->done = true;
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            if (GET_Y_LPARAM(lp) < 68) SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, lp);
            return 0;
        case WM_CLOSE:
            q->done = true;
            return 0;
        }
    return DefWindowProcW(h, m, wp, lp);
}

bool ask(wstring title, wstring desc, wstring &text, int limit, bool secret = false) {
    if (testing) return false;
    modal = true;
    Query q{title, desc, text};
    q.limit = limit;
    q.secret = secret;
    HWND prompt = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"TetoDesk.Query", L"Teto Desk",
                                  WS_POPUP, (sw - 480) / 2, (sh - 192) / 2, 480, 192, mainWnd, nullptr, inst,
                                  &q);
    if (!prompt) {
        modal = false;
        return false;
    }
    applyDarkFrame(prompt, true);
    EnableWindow(mainWnd, FALSE);
    ShowWindow(prompt, SW_SHOW);
    SetForegroundWindow(prompt);
    SetFocus(q.edit);
    MSG msg;
    while (!q.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
            q.ok = msg.wParam == VK_RETURN;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (q.ok) {
        vector<wchar_t> a(size_t(limit) + 1);
        GetWindowTextW(q.edit, a.data(), int(a.size()));
        StrTrimW(a.data(), L" \t\r\n");
        text = a.data();
        if (secret) SecureZeroMemory(a.data(), a.size() * sizeof(wchar_t));
    }
    if (secret) SetWindowTextW(q.edit, L"");
    EnableWindow(mainWnd, TRUE);
    DestroyWindow(prompt);
    DeleteObject(q.font);
    if (q.editBg) DeleteObject(q.editBg);
    modal = false;
    return q.ok;
}

wstring choose(bool pic, bool save = false, const wstring &initialDir = L"") {
    wchar_t a[2048]{};
    if (save) wcscpy(a, L"Teto Desk.png");
    OPENFILENAMEW of{sizeof(of)};
    of.hwndOwner = IsWindowVisible(mainWnd) ? mainWnd : nullptr;
    of.nMaxFile = 2048;
    of.lpstrFile = a;
    of.lpstrDefExt = save ? L"png" : nullptr;
    of.lpstrInitialDir = initialDir.empty() ? nullptr : initialDir.c_str();
    of.lpstrFilter =
        save  ? L"PNG\0*.png\0\0"
        : pic ? L"Обои, видео и GIF\0*.mp4;*.mov;*.wmv;*.mkv;*.webm;*.avi;*.m4v;*.flv;*.ts;*.ogv;*.gif;*.png;*.jpg;*.jpeg;*.webp;*.bmp\0"
                L"Видео и GIF\0*.mp4;*.mov;*.wmv;*.mkv;*.webm;*.avi;*.m4v;*.flv;*.ts;*.ogv;*.gif\0"
                L"Изображения\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0"
                L"Все файлы\0*.*\0\0"
              : L"Программы и ярлыки\0*.exe;*.lnk;*.url\0Все файлы\0*.*\0\0";
    of.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
               (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST | OFN_NODEREFERENCELINKS);
    modal = true;
    auto ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
    modal = false;
    return ok ? wstring(a) : L"";
}

void savePlaylist() {
    if (testing || !music::ui.ready) return;
    wchar_t path[2048] = L"favorites.m3u";
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = IsWindowVisible(mainWnd) ? mainWnd : nullptr;
    dialog.lpstrFile = path;
    dialog.nMaxFile = 2048;
    dialog.lpstrFilter = L"Плейлист M3U\0*.m3u\0\0";
    dialog.lpstrDefExt = L"m3u";
    dialog.Flags = OFN_NOCHANGEDIR | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    modal = true;
    bool ok = GetSaveFileNameW(&dialog);
    modal = false;
    if (ok && PathMatchSpecW(path, L"*.m3u")) music::exportPlaylist(path);
    else if (ok) notify(L"Укажите расширение .m3u");
}
void setupSpotify() {
    if (music::ui.busy || testing) return;
    if (music::ui.configured) {
        if (confirm(L"Отключить синхронизацию Spotify и удалить сохранённый токен?"))
            music::configure({}, {});
        return;
    }
    wstring id, token;
    if (!ask(L"Spotify · Client ID", L"Официальное приложение Spotify для Windows · OAuth PKCE", id, 32))
        return;
    if (!spotify::validClient(id)) return notify(L"Проверьте Client ID Spotify");
    if (!ask(L"Spotify · Refresh token", L"user-read-currently-playing и user-library-modify", token, 8192, true))
        return;
    if (!spotify::tokenText(token)) {
        spotify::wipe(token);
        return notify(L"Проверьте refresh token Spotify");
    }
    music::configure(std::move(id), std::move(token));
}

void toggleShowDesktop() {
    if (testing) return;
    // Native Windows IShellDispatch4::ToggleDesktop() — identical to the far-right taskbar Show Desktop corner!
    struct IMinShellDispatch4 : public IDispatch {
        virtual HRESULT STDMETHODCALLTYPE Application(IDispatch **) = 0;
        virtual HRESULT STDMETHODCALLTYPE Parent(IDispatch **) = 0;
        virtual HRESULT STDMETHODCALLTYPE NameSpace(VARIANT, IDispatch **) = 0;
        virtual HRESULT STDMETHODCALLTYPE BrowseForFolder(long, BSTR, long, VARIANT, IDispatch **) = 0;
        virtual HRESULT STDMETHODCALLTYPE Windows(IDispatch **) = 0;
        virtual HRESULT STDMETHODCALLTYPE Open(VARIANT) = 0;
        virtual HRESULT STDMETHODCALLTYPE Explore(VARIANT) = 0;
        virtual HRESULT STDMETHODCALLTYPE MinimizeAll() = 0;
        virtual HRESULT STDMETHODCALLTYPE UndoMinimizeALL() = 0;
        virtual HRESULT STDMETHODCALLTYPE FileRun() = 0;
        virtual HRESULT STDMETHODCALLTYPE CascadeWindows() = 0;
        virtual HRESULT STDMETHODCALLTYPE TileVertically() = 0;
        virtual HRESULT STDMETHODCALLTYPE TileHorizontally() = 0;
        virtual HRESULT STDMETHODCALLTYPE ShutdownWindows() = 0;
        virtual HRESULT STDMETHODCALLTYPE Suspend() = 0;
        virtual HRESULT STDMETHODCALLTYPE EjectPC() = 0;
        virtual HRESULT STDMETHODCALLTYPE SetTime() = 0;
        virtual HRESULT STDMETHODCALLTYPE TrayProperties() = 0;
        virtual HRESULT STDMETHODCALLTYPE Help() = 0;
        virtual HRESULT STDMETHODCALLTYPE FindFiles() = 0;
        virtual HRESULT STDMETHODCALLTYPE FindComputer() = 0;
        virtual HRESULT STDMETHODCALLTYPE RefreshMenu() = 0;
        virtual HRESULT STDMETHODCALLTYPE ControlPanelItem(BSTR) = 0;
        virtual HRESULT STDMETHODCALLTYPE IsRestricted(BSTR, BSTR, long *) = 0;
        virtual HRESULT STDMETHODCALLTYPE ShellExecute(BSTR, VARIANT, VARIANT, VARIANT, VARIANT) = 0;
        virtual HRESULT STDMETHODCALLTYPE FindPrinter(BSTR, BSTR, BSTR) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetSystemInformation(BSTR, VARIANT *) = 0;
        virtual HRESULT STDMETHODCALLTYPE ServiceStart(BSTR, VARIANT, VARIANT *) = 0;
        virtual HRESULT STDMETHODCALLTYPE ServiceStop(BSTR, VARIANT, VARIANT *) = 0;
        virtual HRESULT STDMETHODCALLTYPE IsServiceRunning(BSTR, VARIANT *) = 0;
        virtual HRESULT STDMETHODCALLTYPE CanStartStopService(BSTR, VARIANT *) = 0;
        virtual HRESULT STDMETHODCALLTYPE ShowBrowserBar(BSTR, VARIANT, VARIANT *) = 0;
        virtual HRESULT STDMETHODCALLTYPE AddToRecent(VARIANT, BSTR) = 0;
        virtual HRESULT STDMETHODCALLTYPE WindowsSecurity() = 0;
        virtual HRESULT STDMETHODCALLTYPE ToggleDesktop() = 0;
    };
    static const CLSID kClsidShell = {0x13709620, 0xC279, 0x11CE, {0xA4, 0x9E, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
    static const IID kIidShell4 = {0xEFD84B2D, 0x4BCF, 0x4298, {0xBE, 0x25, 0xEB, 0x54, 0x2A, 0x59, 0xFB, 0xDA}};
    IMinShellDispatch4 *sh = nullptr;
    if (SUCCEEDED(CoCreateInstance(kClsidShell, nullptr, CLSCTX_INPROC_SERVER, kIidShell4, (void **)&sh)) && sh) {
        HRESULT hr = sh->ToggleDesktop();
        sh->Release();
        if (SUCCEEDED(hr)) return;
    }
    INPUT seq[4]{};
    seq[0].type = seq[1].type = seq[2].type = seq[3].type = INPUT_KEYBOARD;
    seq[0].ki.wVk = VK_LWIN;
    seq[1].ki.wVk = 'D';
    seq[2].ki.wVk = 'D';
    seq[2].ki.dwFlags = KEYEVENTF_KEYUP;
    seq[3].ki.wVk = VK_LWIN;
    seq[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, seq, sizeof(INPUT));
}

void addPin(wstring path) {
    if (path.empty()) return;
    if (p.pins.size() >= MAX_PINS) {
        notify(L"В доке уже 12 ярлыков");
        return;
    }
    if (std::any_of(p.pins.begin(), p.pins.end(), [&](auto &v) { return !_wcsicmp(v.c_str(), path.c_str()); })) {
        notify(L"Ярлык уже в доке");
        return;
    }
    p.pins.push_back(path);
    getPins();
    notify(L"Добавлено в док");
}

void importArt(wstring path) {
    if (path.empty()) return;
    if (isVideoFile(path)) {
        int res = VID_FAILED;
        if (videoBridge.importAnyVideo)
            res = videoBridge.importAnyVideo(path);
        else if (videoBridge.openCustom && videoBridge.openCustom(path))
            res = VID_READY;
        if (res == VID_CONVERTING) return;
        if (res != VID_READY) {
            if (toastText.empty() || now() >= toastEnd) notify(L"Не удалось открыть видеофайл");
            return;
        }
        int old = choice;
        p.custom = path;
        p.wpePass = 0;
        thumb[3].reset();
        choice = 3;
        motion.onHeroChange(old, choice);
        if (videoBridge.onSelect) videoBridge.onSelect(choice);
        paintedPath.clear();
        notify(isGifFile(path) ? L"GIF загружен" : L"Видео загружено");
        return;
    }
    Pic im;
    {
        Bitmap b(path.c_str(), FALSE);
        if (b.GetLastStatus() == Ok) im = shrink(b, 900);
    }
    if (!im) im = loadImageWic(path, 900);
    if (!im) {
        notify(L"Не удалось открыть файл или формат не поддерживается");
        return;
    }
    int old = choice;
    p.custom = path;
    p.wpePass = 0;
    thumb[3] = std::move(im);
    choice = 3;
    motion.onHeroChange(old, choice);
    if (videoBridge.onSelect) videoBridge.onSelect(choice);
    paintedPath.clear();
    notify(L"Изображение загружено");
}

void drops(HDROP files, int from) {
    int n = DragQueryFileW(files, 0xffffffff, nullptr, 0);
    wchar_t name[2048];
    for (int i = 0; i < min(n, 12); i++)
        if (DragQueryFileW(files, i, name, 2048)) {
            if (from == STUDIO && (page == 0 || page == 1) && (isImageFile(name) || isVideoFile(name)))
                importArt(name);
            else if (from != DOCK || PathMatchSpecW(name, L"*.exe;*.lnk"))
                addPin(name);
        }
    DragFinish(files);
    settings(true);
    updateDesk();
    InvalidateRect(mainWnd, nullptr, FALSE);
}

void adjust(Buttons &b, int id, float x, bool commit) {
    for (auto &h : b.hits)
        if (h.id == id) {
            float n = clamp((x - h.x - 4) / max(1.f, h.w - 8), 0.f, 1.f);
            int v = int(roundf(n * 100));
            if (id == A_VOLUME)
                sound.levels(v);
            else if (id == A_SEEK) {
                if (!song.hasTrackMeta || !song.canSeek || song.duration <= 0) return;
                song.position = n * song.duration;
                song.sample = now();
                if (commit) seekTrack(snapshot(song), song.position);
            } else {
                int *values[] = {&p.speed, &p.intensity, &p.detail, &p.gain, &p.opacity};
                if (id >= A_SPEED && id <= A_OPACITY)
                    *values[id - A_SPEED] = max(id == A_OPACITY ? 40 : 5, v);
                if (commit) {
                    settings(true);
                    if (id == A_OPACITY) updateDesk();
                }
            }
            return;
        }
}

void flipPause() {
    if (paused) {
        epoch = now() - Ticks(frozen * 1000);
        paused = false;
    } else {
        frozen = phase();
        paused = true;
        sound.step(false);
    }
}

bool trayDownWasOpen = false;

POINT trayAnchorScreen(int id) {
    auto &d = tiles[DOCK];
    float z = max(0.25f, d.z);
    if (d.handle && d.visible) {
        float lx = (id == A_SYSTRAY_BAR && trayBarBtnX > 0.f) ? trayBarBtnX
                   : (trayRailBtnX > 0.f ? trayRailBtnX : dockWidth() * .5f);
        float ly = (id == A_SYSTRAY_BAR && trayBarBtnTopY > 0.f) ? trayBarBtnTopY
                   : (trayRailBtnTopY > 0.f ? trayRailBtnTopY : float(heights[DOCK]) - 64.f);
        return {d.x + int(lroundf(lx * z)), d.y + int(lroundf(ly * z))};
    }
    POINT cur{};
    GetCursorPos(&cur);
    return {cur.x, max(int(area.top) + 80, sh - 52)};
}

void useAction(int id, int kind) {
    if (id < 1 || closing || modal) return;
    if (id >= A_MARK && (kind == ISLAND || kind == MUSIC)) {
        auto &marks = music::ui.index.marks(song.key);
        if (std::binary_search(marks.begin(), marks.end(), id - A_MARK))
            seekTrack(snapshot(song), id - A_MARK);
        return;
    }
    bool dirty = true, layout = false, hard = false;
    if (id >= A_TAB && id < A_TAB + 7) {
        showStudio(id - A_TAB);
        return;
    }
    if (id >= A_SIGNAL && id < A_SIGNAL + 6) {
        p.signal = id - A_SIGNAL;
        settings(true);
        repaint(FACE);
        setTimerRate(16);
        return;
    }
    if (id >= A_WIDGET && id < A_WIDGET + COUNT) {
        p.widgets ^= 1 << (id - A_WIDGET);
        layout = true;
    } else if (id >= A_SELECT && id < A_SELECT + 4) {
        int old = choice;
        choice = id - A_SELECT;
        motion.onHeroChange(old, choice);
        if (videoBridge.onSelect) videoBridge.onSelect(choice);
        dirty = false;
        if (kind == ISLAND) {
            p.bg = choice;
            p.wall = 1;
            p.wpePass = 0;
            layout = dirty = true;
        }
    } else if (id >= A_COLOR && id < A_COLOR + 4) {
        p.accent = id - A_COLOR;
        ac = accents[p.accent];
        layout = true;
    } else if (id >= A_EFFECT && id < A_EFFECT + 7) {
        p.effect = id - A_EFFECT;
        layout = true;
    } else if (id >= A_MODE && id < A_MODE + 11) {
        p.mode = id - A_MODE;
        layout = true;
    } else if (auto *app = dockApp(id)) {
        clickDockApp(*app);
        return;
    } else if (id == A_OVERFLOW) {
        trayMenu(DOCK, id);
        return;
    } else if (id >= A_UNPIN && id < A_UNPIN + int(pins.size())) {
        auto it = std::find(p.pins.begin(), p.pins.end(), pins[id - A_UNPIN].path);
        if (it == p.pins.end()) return;
        p.pins.erase(it);
        getPins();
    } else if (id >= A_ITAB && id < A_ITAB + 5) {
        isTab = id - A_ITAB;
        repaint(ISLAND);
        setTimerRate(16);
        return;
    } else if (id >= A_CLIP_COPY && id < A_CLIP_COPY + int(island2::State::MAX_CLIPS)) {
        if (island2::state.copyClipBack(size_t(id - A_CLIP_COPY))) {
            repaint(ISLAND);
            setTimerRate(16);
        }
        return;
    } else if (id >= A_TODO && id < A_TODO + int(p.tasks.size())) {
        p.done ^= 1 << (id - A_TODO);
        layout = true;
    } else
        switch (id) {
        case A_HIDE:
        case A_TO_TRAY:
            hideStudio();
            return;
        case A_OPEN:
            showStudio();
            return;
        case A_EXIT:
            PostMessageW(mainWnd, WM_APP + 88, 0, 0);
            return;
        case A_ENABLE:
            p.desk = !p.desk;
            layout = true;
            notify(p.desk ? L"Рабочий стол включён" : L"Элементы Teto Desk скрыты");
            break;
        case A_APPLY:
            p.bg = choice;
            p.wall = p.desk = 1;
            p.wpePass = 0;
            layout = true;
            notify(L"Тема применена на рабочий стол");
            break;
        case A_STEP:
        case A_STEP_BACK: {
            int n = p.custom.empty() ? 3 : 4;
            int old = choice;
            choice = (choice + n + (id == A_STEP ? 1 : -1)) % n;
            motion.onHeroChange(old, choice);
            if (videoBridge.onSelect) videoBridge.onSelect(choice);
            dirty = false;
            break;
        }
        case A_IMPORT:
            importArt(choose(true));
            break;
        case A_WPE_PASS:
            p.wpePass = !p.wpePass;
            layout = true;
            notify(p.wpePass ? L"Режим Wallpaper Engine / внешних обоев включён"
                             : L"Живые обои Teto Desk включены");
            break;
        case A_WPE_IMPORT: {
            wstring wpeDir = findWallpaperEngineDir();
            importArt(choose(true, false, wpeDir));
            break;
        }
        case A_DOCK:
            p.dock = !p.dock;
            layout = true;
            break;
        case A_ISLAND:
            p.island = !p.island;
            expanded = false;
            motion.snapIsland(false);
            layout = true;
            break;
        case A_WALL:
            p.wall = !p.wall;
            layout = true;
            break;
        case A_PIXEL:
            p.pixel = !p.pixel;
            layout = true;
            break;
        case A_OVER:
            p.top = !p.top;
            dropLayer(tiles[ISLAND]);
            layout = true;
            break;
        case A_BAR:
            p.bar = !p.bar;
            layout = true;
            break;
        case A_ZOOM:
            p.zoom = !p.zoom;
            layout = true;
            break;
        case A_HOVER:
            p.hover = !p.hover;
            break;
        case A_AUTOHIDE:
            p.autohide = !p.autohide;
            hiddenDock = false;
            wakeDock = now() + 1600;
            layout = true;
            break;
        case A_HIDETASKBAR:
            p.hideTaskbar = !p.hideTaskbar;
            layout = true;
            break;
        case A_COLLAPSE:
            motion.setIsland(!expanded);
            islandSize(!expanded);
            setTimerRate(16);
            return;
        case A_ISPIN:
            pinnedIsland = !pinnedIsland;
            repaint(ISLAND);
            return;
        case A_LIST:
            showStudio(3);
            return;
        case A_OPEN_START: {
            INPUT a[2]{};
            a[0].type = a[1].type = INPUT_KEYBOARD;
            a[0].ki.wVk = a[1].ki.wVk = VK_LWIN;
            a[1].ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(2, a, sizeof(INPUT));
            return;
        }
        case A_TRASH:
            run(L"explorer.exe", L"shell:RecycleBinFolder");
            return;
        case A_ADD:
            addPin(choose(false));
            layout = true;
            break;
        case A_PAUSE:
            flipPause();
            dirty = false;
            if (showWnd) InvalidateRect(showWnd, nullptr, FALSE);
            break;
        case A_SNAP:
            for (int i = 0; i < WALL; i++) {
                p.px[i] = p.py[i] = -1;
                p.size[i] = 100;
            }
            layout = true;
            notify(L"Позиции виджетов сброшены");
            break;
        case A_STYLE:
            p.analog = !p.analog;
            layout = true;
            break;
        case A_CITY: {
            wstring city = p.city;
            if (!ask(L"Город для погоды", L"Запрос в Open-Meteo, пустое поле отключает погоду", city, 64))
                return;
            p.city = city;
            weather = Weather{};
            weatherDue = 0;
            if (!city.empty()) {
                p.widgets |= 1 << WEATHER;
                askWeather();
            }
            layout = true;
            break;
        }
        case A_TAPE:
            p.tape = !p.tape;
            settings(true);
            repaint(FACE);
            return;
        case A_GLOBE:
            lit = !lit;
            shake = phase();
            motion.triggerGlobe(lit);
            repaint(GLOBE);
            setTimerRate(16);
            return;
        case A_FOCUS:
            focusAutoPaused = false;
            if (focusEnd) {
                remaining = focusLeft();
                focusEnd = 0;
            } else {
                focusEnd = now() + Ticks(focusLeft()) * 1000;
                if (p.osd) island2::state.showFocus(fmt(L"Фокус · %d мин", p.focus));
            }
            layout = true;
            dirty = false;
            break;
        case A_RESET_TIME:
            focusAutoPaused = false;
            focusEnd = 0;
            remaining = 0;
            layout = true;
            dirty = false;
            break;
        case A_FOCUS_LEN:
            p.focus = p.focus == 25 ? 45 : p.focus == 45 ? 60 : p.focus == 60 ? 5 : p.focus == 5 ? 15 : 25;
            focusEnd = 0;
            remaining = 0;
            layout = true;
            break;
        case A_NEW_TASK: {
            if (p.tasks.size() >= 8) {
                notify(L"Сначала уберите завершённые задачи");
                return;
            }
            wstring s;
            if (!ask(L"Новая задача", L"Хранится локально на этом компьютере", s, 120) || s.empty()) return;
            p.tasks.push_back(s);
            layout = true;
            break;
        }
        case A_CLEAR_TASK:
            for (int i = int(p.tasks.size()) - 1; i >= 0; i--)
                if (p.done & (1 << i)) p.tasks.erase(p.tasks.begin() + i);
            p.done = 0;
            layout = true;
            break;
        case A_AUDIO:
            p.audio = !p.audio;
            if (!p.audio) sound.step(false);
            layout = true;
            break;
        case A_LIKE:
            if (music::toggleLike(song)) setTimerRate(16);
            return;
        case A_LYRICS:
            p.lyrics = !p.lyrics;
            if (p.lyrics) lyrics::engine.requestTrack(song);
            if (tiles[ISLAND].visible) repaint(ISLAND);
            setTimerRate(16);
            break;
        case A_OSD:
            p.osd = !p.osd;
            if (tiles[ISLAND].visible) repaint(ISLAND);
            break;
        case A_CLIP_CLEAR:
            island2::state.clearClips();
            if (tiles[ISLAND].visible) repaint(ISLAND);
            return;
        case A_ZEN:
            zenMode = !zenMode;
            layout = true;
            dirty = false;
            notify(zenMode ? L"Режим дзен включён" : L"Режим дзен выключен");
            break;
        case A_FOCUS_AUTOPAUSE:
            p.focusAutoPause = !p.focusAutoPause;
            break;
        case A_DOCK_TOP:
            p.dockTop = !p.dockTop;
            if (p.dockTop) {
                p.px[DOCK] = p.py[DOCK] = -1;
            }
            dropLayer(tiles[DOCK]);
            layout = true;
            break;
        case A_SHOW_DESKTOP:
            toggleShowDesktop();
            dockOverlapped = false;
            hiddenDock = false;
            return;
        case A_SYSTRAY:
        case A_SYSTRAY_BAR: {
            if (testing) return;
            bool wasOpen = std::exchange(trayDownWasOpen, false);
            if (systray::flyout.visible || wasOpen) {
                systray::flyout.hide();
                systray::engine.closeOverflow();
                return;
            }
            POINT anc = trayAnchorScreen(id);
            systray::flyout.show(anc.x, anc.y);
            return;
        }
        case A_TRAY_NATIVE: {
            POINT anc{systray::flyout.anchorX, systray::flyout.anchorTopY};
            systray::flyout.hide();
            if (!testing) systray::engine.openOverflow(anc.x, anc.y);
            return;
        }
        case A_TRAY_SETTINGS:
            systray::flyout.hide();
            run(L"ms-settings:taskbar");
            return;
        case A_OPEN_FAVORITES:
            if (!testing) music::openFavorites();
            return;
        case A_EXPORT_PLAYLIST:
            savePlaylist();
            return;
        case A_SPOTIFY:
            setupSpotify();
            return;
        case A_SHUF:
            ctrl(23);
            return;
        case A_PLAY:
            ctrl(20);
            return;
        case A_REPEAT:
            ctrl(21);
            return;
        case A_PREV:
            ctrl(17);
            return;
        case A_NEXT:
            ctrl(16);
            return;
        case A_MUTE:
            sound.levels(-2);
            layout = true;
            dirty = false;
            break;
        case A_POSITION:
            run(L"ms-settings:sound");
            return;
        case A_VISNEXT:
        case A_VISPREV:
            if (kind == FACE) p.tape = 0;
            p.mode = (p.mode + (id == A_VISNEXT ? 1 : 10)) % 11;
            layout = true;
            break;
        case A_FULL:
            beginShow(1, kind == ISLAND || (kind == STUDIO && page == 1));
            return;
        case A_MUSIC_WALL:
            p.wall = p.desk = 1;
            p.wpePass = 0;
            p.effect = 5;
            p.bg = choice;
            layout = true;
            notify(L"Визуализатор включён на рабочем столе");
            break;
        case A_SCREENSHOT: {
            Surface s(1920, 1080);
            {
                C c(s.bitmap.get(), 1, nullptr, bgSidebar, SHOW);
                visual(c, p.mode, 0, 0, 1920, 1080, phase(), !p.audio);
            }
            auto path = choose(true, true);
            if (!path.empty()) savePNG(s.bitmap.get(), path);
            return;
        }
        case A_STARTLINK:
            linked = startLink(true);
            return;
        case A_AUTO: {
            bool enable = !autoStart;
            autoStart = startup(enable);
            notify(autoStart == enable ? (enable ? L"Автозапуск включён" : L"Автозапуск отключён")
                                       : L"Не удалось изменить автозапуск");
            dirty = false;
            break;
        }
        case A_SPLASH:
            p.splash = !p.splash;
            if (!autoStart && p.splash) notify(L"Для приветствия включите автозапуск");
            break;
        case A_WELCOME:
            beginShow(2);
            return;
        case A_REBOOT_PREVIEW:
            beginShow(3);
            return;
        case A_REBOOT:
            if (confirm(L"Сохраните открытые документы. После заставки Windows начнёт перезагрузку.\n\n"
                        L"Перезапустить компьютер через 10 секунд?"))
                beginShow(4);
            return;
        case A_LOCK: {
            if (choice == 3 && isVideoFile(p.custom)) {
                notify(L"Для экрана блокировки выберите статичное изображение");
                return;
            }
            if (!confirm(L"Поставить «" + themeName(choice) +
                         L"» на экран блокировки Windows? Вернуть прежний фон можно в настройках Windows."))
                return;
            wstring file = choice < 3 ? folder + L"\\" + files[choice] : p.custom;
            if (choice < 3 && !writeData(file, resource(choice + 101))) {
                notify(L"Не удалось сохранить обои");
                return;
            }
            lockAsync(file);
            notify(L"Применяю изображение…");
            return;
        }
        case A_LOCK_SETTINGS:
            run(L"ms-settings:lockscreen");
            return;
        case A_WE_PAUSE:
        case A_WE_PLAY:
            notify(!wpePath.empty() && run(wpePath, id == A_WE_PAUSE ? L"-control pause" : L"-control play")
                       ? L"Команда передана Wallpaper Engine"
                       : L"Не удалось связаться с Wallpaper Engine");
            return;
        case A_ECO:
            p.eco = !p.eco;
            break;
        case A_UPDATE_AUTO:
            p.updateCheck = !p.updateCheck;
            if (!p.updateCheck) updater::engine.hidePopup();
            notify(p.updateCheck ? L"Автопроверка обновлений включена"
                                 : L"Оповещения об обновлениях отключены");
            break;
        case A_UPDATE_CHECK:
            updater::engine.checkAsync(true);
            notify(L"Проверка обновлений на GitHub…");
            return;
        case A_UPDATE_NOW:
            updater::engine.downloadAndInstallAsync();
            return;
        case A_UPDATE_LATER:
            updater::engine.hidePopup();
            return;
        case A_UPDATE_MUTE:
            p.updateCheck = 0;
            updater::engine.hidePopup();
            notify(L"Оповещения об обновлениях отключены (включить можно в Настройках)");
            break;
        case A_UPDATE_WEB: {
            wstring url = updater::REPO_WEB_URL;
            {
                std::lock_guard<std::mutex> g(updater::engine.lock);
                if (!updater::engine.latest.htmlUrl.empty()) url = updater::engine.latest.htmlUrl;
            }
            updater::engine.hidePopup();
            run(url);
            return;
        }
        case A_FPS:
            p.fps = p.fps >= 60 ? 30 : p.fps >= 30 ? 15 : 60;
            break;
        case A_SCALE:
            p.scale = p.scale >= 125   ? 75
                      : p.scale == 75  ? 90
                      : p.scale == 90  ? 100
                      : p.scale == 100 ? 110
                                       : 125;
            layout = true;
            break;
        case A_RESET:
            if (!confirm(L"Сбросить виджеты, оформление и ярлыки дока? Задачи, город и автозапуск сохранятся."))
                return;
            {
                Pref q;
                q.tasks = p.tasks;
                q.done = p.done;
                q.city = p.city;
                q.splash = p.splash;
                p = q;
                defaults();
                getPins();
                choice = 0;
                motion.snapHero(0);
                ac = accents[0];
                expanded = hiddenDock = false;
                motion.snapIsland(false);
                remaining = 0;
                focusEnd = 0;
                paused = false;
                layout = hard = true;
                purge();
            }
            break;
        default:
            return;
        }
    if (dirty) settings(true);
    if (layout) updateDesk(hard);
    InvalidateRect(mainWnd, nullptr, FALSE);
    setTimerRate(16);
    nextCheck = 0;
}
