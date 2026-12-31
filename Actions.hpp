#pragma once
#include "Stage.hpp"
#include "QuickPanel.hpp"
#include <imm.h>
void startDesktopServices();

bool confirm(const wstring &s) {
    if (testing) return false;
    ScopedModal modalScope(modal);
    bool yes = MessageBoxW(IsWindowVisible(mainWnd) ? mainWnd : nullptr, s.c_str(), L"Teto Desk",
                           MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2 | MB_SETFOREGROUND) == IDYES;
    return yes;
}

struct Query {
    static constexpr int W = 464, H = 204;
    static constexpr int ID_CLOSE = 10, ID_CANCEL = 11, ID_SAVE = 12;
    wstring label, note, value;
    bool done = false, ok = false, secret = false, focused = true;
    HWND edit = nullptr;
    HFONT font = nullptr;
    HBRUSH editBg = nullptr;
    int limit = 64;
    float z = 1.f;
    Buttons btns;
    Surface surf;
    Ticks openAt = 0;
    bool fading = false;
    bool tracking = false;
};

void paintQuery(C &c, Query &q) {
    c.day = p.light;
    const bool light = p.light != 0;
    // Deep smoked-obsidian / clean frosted-paper card surface (explicit palette -> bypass c.day inversion)
    {
        bool prevDay = c.day;
        c.day = false;
        if (light) {
            c.fade(0.f, 0.f, float(Query::W), float(Query::H), 0.f, 0xfffcfcfd, 0xfff1f3f8, true);
        } else {
            c.fade(0.f, 0.f, float(Query::W), float(Query::H), 0.f, 0xff16171d, 0xff0d0e13, true);
        }
        c.radialGlow(36.f, 34.f, 110.f, op(ac, light ? 22 : 30));
        c.hairlineTop(1.f, 0.f, float(Query::W - 2), 10.f, light ? 0xb0ffffff : 0x26ffffff);
        c.box(0.5f, 0.5f, float(Query::W - 1), float(Query::H - 1), isWin11() ? 8.f : 12.f, 0,
              light ? 0x1e000000 : 0x22ffffff, 1.f);
        c.day = prevDay;
    }

    // Header badge + Teto mark + title + description + close button
    c.box(20.f, 18.f, 30.f, 30.f, 9.f, op(ac, light ? 22 : 28), op(ac, light ? 52 : 76));
    c.tetoMark(25.f, 23.f, 20.f, ac);
    c.tx(q.label, 60.f, 16.f, 350.f, 24.f, 15.5f, fg, 1);
    c.tx(q.note, 60.f, 40.f, 350.f, 18.f, 12.f, muted);

    bool closeHot = c.hit(Query::ID_CLOSE, 418.f, 18.f, 28.f, 28.f);
    bool closeDown = c.pressed(Query::ID_CLOSE);
    if (closeHot || closeDown) {
        c.box(418.f, 18.f, 28.f, 28.f, 8.f,
              closeDown ? op(fg, light ? 28 : 30) : op(fg, light ? 16 : 18),
              op(fg, light ? 22 : 24));
    }
    c.ic(0xe711, 432.f, 32.f, 11.5f, closeHot ? fg : muted);
    c.line(20.f, 68.f, float(Query::W - 20), 68.f, edge);

    // Custom rounded input field container (hosts borderless native EDIT centered inside)
    {
        bool prevDay = c.day;
        c.day = false;
        U fieldFill = light ? 0xffffffff : 0xff1c1d24;
        if (q.focused) {
            c.box(19.f, 83.f, 426.f, 44.f, 11.f, 0, op(ac, light ? 44 : 52), 2.5f);
        }
        c.box(20.f, 84.f, 424.f, 42.f, 10.f, fieldFill,
              q.focused ? op(ac, 215) : (light ? 0x28000000 : edgeHi), q.focused ? 1.25f : 1.f);
        c.day = prevDay;
    }

    // Footer: subtle keycap hint on left + interactive Cancel / crimson Save on right
    float kx = 20.f;
    kx += c.keycap(kx, 154.f, L"Enter", 20.f) + 6.f;
    c.tx(tr(L"сохранить", L"save"), kx, 154.f, 70.f, 20.f, 11.f, dim);
    kx += c.measureW(tr(L"сохранить", L"save"), 11.f) + 12.f;
    c.keycap(kx, 154.f, L"Esc", 20.f);

    // Cancel button
    bool canHot = c.hit(Query::ID_CANCEL, 232.f, 146.f, 96.f, 36.f);
    bool canDown = c.pressed(Query::ID_CANCEL);
    {
        auto st = c.g.Save();
        if (canDown) {
            c.g.TranslateTransform(280.f, 164.f);
            c.g.ScaleTransform(0.97f, 0.97f);
            c.g.TranslateTransform(-280.f, -164.f);
        }
        c.box(232.f, 146.f, 96.f, 36.f, 9.f,
              canHot ? surfRaisedHi : surfRaised,
              canHot ? edgeHi : edge);
        if (!light) c.hairlineTop(232.f, 146.f, 96.f, 9.f, 0x16ffffff);
        c.tx(tr(L"Отмена", L"Cancel"), 232.f, 146.f, 96.f, 36.f, 13.f, fg, 1, 1);
        c.g.Restore(st);
    }

    // Primary crimson Save button
    bool okHot = c.hit(Query::ID_SAVE, 338.f, 146.f, 106.f, 36.f);
    bool okDown = c.pressed(Query::ID_SAVE);
    {
        auto st = c.g.Save();
        if (okDown) {
            c.g.TranslateTransform(391.f, 164.f);
            c.g.ScaleTransform(0.97f, 0.97f);
            c.g.TranslateTransform(-391.f, -164.f);
        }
        bool prevDay = c.day;
        c.day = false;
        U btnTop = okHot ? mix(ac, 0xffffffff, 0.14f) : ac;
        U btnBot = okHot ? ac : mix(ac, 0xff000000, 0.14f);
        c.fade(338.f, 146.f, 106.f, 36.f, 9.f, btnTop, btnBot, true);
        c.box(338.f, 146.f, 106.f, 36.f, 9.f, 0, okHot ? 0x48ffffff : 0x26ffffff, 1.f);
        c.hairlineTop(338.f, 146.f, 106.f, 9.f, 0x38ffffff);
        wstring saveLbl = tr(L"Сохранить", L"Save");
        float tw = c.measureW(saveLbl, 13.f, FONT_UI_MED);
        float gw = min(92.f, 18.f + tw);
        float gx = 338.f + (106.f - gw) * 0.5f;
        c.ic(0xe73e, gx + 6.f, 164.f, 13.5f, 0xffffffff);
        c.tx(saveLbl, gx + 17.f, 146.f, 106.f - (gx + 17.f - 338.f) - 4.f, 36.f, 13.f, 0xffffffff, 1, 0);
        c.day = prevDay;
        c.g.Restore(st);
    }
}

LRESULT CALLBACK queryProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto *q = (Query *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_CREATE) {
        q = (Query *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)q);
        float z = max(1.f, q->z);
        q->font = CreateFontW(-int(lroundf(15.f * z)), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, 0, FONT_UI);
        q->editBg = CreateSolidBrush(p.light ? RGB(255, 255, 255) : RGB(0x1c, 0x1d, 0x24));
        int ex = int(lroundf(34.f * z)), ey = int(lroundf(96.f * z));
        int ew = int(lroundf(396.f * z)), eh = int(lroundf(20.f * z));
        q->edit = CreateWindowExW(0, L"EDIT", q->value.c_str(),
                                  WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP |
                                  (q->secret ? ES_PASSWORD : 0),
                                  ex, ey, ew, eh, h, (HMENU)3, inst, nullptr);
        SendMessageW(q->edit, EM_SETLIMITTEXT, q->limit, 0);
        SendMessageW(q->edit, WM_SETFONT, (WPARAM)q->font, 1);
        SendMessageW(q->edit, EM_SETSEL, 0, -1);
        return 0;
    }
    if (q) switch (m) {
        case WM_ERASEBKGND:
            return 1;
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wp;
            SetTextColor(hdc, p.light ? RGB(22, 22, 28) : RGB(0xf2, 0xf2, 0xf5));
            SetBkColor(hdc, p.light ? RGB(255, 255, 255) : RGB(0x1c, 0x1d, 0x24));
            return (LRESULT)q->editBg;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 3 && (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)) {
                q->focused = (HIWORD(wp) == EN_SETFOCUS);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_TIMER:
            if (wp == 1 && q->fading) {
                float raw = clamp(float(now() - q->openAt) / 135.f, 0.f, 1.f);
                float t = MotionEngine::easeOut(raw);
                SetLayeredWindowAttributes(h, 0, BYTE(clamp(int(lroundf(255.f * t)), 1, 255)), LWA_ALPHA);
                if (raw >= 1.f) {
                    q->fading = false;
                    KillTimer(h, 1);
                }
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            auto dc = BeginPaint(h, &ps);
            RECT r{};
            GetClientRect(h, &r);
            q->surf.reset(max(1, int(r.right)), max(1, int(r.bottom)));
            if (q->surf.bitmap) {
                {
                    C c(q->surf.bitmap.get(), q->z, &q->btns, 0, STUDIO);
                    paintQuery(c, *q);
                }
                BitBlt(dc, 0, 0, r.right, r.bottom, q->surf.dc, 0, 0, SRCCOPY);
            }
            EndPaint(h, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!q->tracking) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
                TrackMouseEvent(&tme);
                q->tracking = true;
            }
            float x = GET_X_LPARAM(lp) / q->z, y = GET_Y_LPARAM(lp) / q->z;
            int id = q->btns.detect(x, y);
            if (q->btns.hot != id) {
                q->btns.hot = id;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            q->tracking = false;
            if (q->btns.hot != -1) {
                q->btns.hot = -1;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, q->btns.hot >= 0 ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN: {
            float x = GET_X_LPARAM(lp) / q->z, y = GET_Y_LPARAM(lp) / q->z;
            int id = q->btns.detect(x, y);
            if (id >= 0) {
                q->btns.down = id;
                SetCapture(h);
                InvalidateRect(h, nullptr, FALSE);
            } else if (x >= 20.f && x <= 444.f && y >= 84.f && y <= 126.f) {
                SetFocus(q->edit);
            } else if (y < 68.f) {
                SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, lp);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            float x = GET_X_LPARAM(lp) / q->z, y = GET_Y_LPARAM(lp) / q->z;
            int down = q->btns.down;
            q->btns.down = -1;
            if (GetCapture() == h) ReleaseCapture();
            int hit = q->btns.detect(x, y);
            InvalidateRect(h, nullptr, FALSE);
            if (down >= 0 && down == hit) {
                if (down == Query::ID_SAVE) {
                    q->ok = true;
                    q->done = true;
                } else if (down == Query::ID_CANCEL || down == Query::ID_CLOSE) {
                    q->ok = false;
                    q->done = true;
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            q->btns.down = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            q->done = true;
            return 0;
        }
    return DefWindowProcW(h, m, wp, lp);
}

bool ask(wstring title, wstring desc, wstring &text, int limit, bool secret = false) {
    if (testing) return false;
    ScopedModal modalScope(modal);
    Query q{};
    q.label = title;
    q.note = desc;
    q.value = text;
    q.limit = limit;
    q.secret = secret;
    q.z = clamp(ds, 1.f, 2.f);
    int pw = int(ceilf(Query::W * q.z));
    int ph = int(ceilf(Query::H * q.z));
    int px = displays::active.rect.left + (sw - pw) / 2;
    int py = displays::active.rect.top + (sh - ph) / 2;
    HWND prompt = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                                  L"TetoDesk.Query", L"Teto Desk", WS_POPUP,
                                  px, py, pw, ph, mainWnd, nullptr, inst, &q);
    if (!prompt) return false;
    applyDarkFrame(prompt, true, p.light);
    if (isWin11()) {
        COLORREF bc = p.light ? RGB(206, 210, 222) : RGB(52, 54, 66);
        DwmSetWindowAttribute(prompt, 34, &bc, sizeof(bc)); // DWMWA_BORDER_COLOR
    } else {
        int r = int(lroundf(24.f * q.z));
        HRGN round = CreateRoundRectRgn(0, 0, pw + 1, ph + 1, r, r);
        if (round && !SetWindowRgn(prompt, round, TRUE)) DeleteObject(round);
    }
    q.openAt = now();
    q.fading = true;
    SetLayeredWindowAttributes(prompt, 0, 1, LWA_ALPHA);
    SetTimer(prompt, 1, 16, nullptr);
    bool ownerEnabled = IsWindowEnabled(mainWnd) != FALSE;
    if (ownerEnabled) EnableWindow(mainWnd, FALSE);
    ShowWindow(prompt, SW_SHOW);
    SetForegroundWindow(prompt);
    SetFocus(q.edit);
    MSG msg{};
    while (!q.done) {
        BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result <= 0) {
            q.ok = false;
            if (result == 0) PostQuitMessage(int(msg.wParam));
            break;
        }
        if (msg.message == WM_KEYDOWN) {
            bool composing = false;
            if (msg.hwnd == q.edit && (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
                if (HIMC context = ImmGetContext(q.edit)) {
                    composing = ImmGetCompositionStringW(context, GCS_COMPSTR, nullptr, 0) > 0;
                    ImmReleaseContext(q.edit, context);
                }
            }
            if (!composing && (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
                q.ok = msg.wParam == VK_RETURN;
                break;
            }
            if (msg.wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                SendMessageW(q.edit, EM_SETSEL, 0, -1);
                continue;
            }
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
    KillTimer(prompt, 1);
    if (ownerEnabled && IsWindow(mainWnd)) EnableWindow(mainWnd, TRUE);
    DestroyWindow(prompt);
    if (q.font) DeleteObject(q.font);
    if (q.editBg) DeleteObject(q.editBg);
    return q.ok;
}

vector<wstring> chooseWallpapers(const wstring &initialDir = L"") {
    vector<wstring> paths;
    IFileOpenDialog *dialog=nullptr;
    HRESULT hr=CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog));
    if(FAILED(hr)) {
        notify(tr(L"Перетащите файлы в Студию",L"Drag your files into Studio"));
        return paths;
    }
    COMDLG_FILTERSPEC types[]={
        {tr(L"Обои, видео и GIF",L"Wallpapers, videos and GIFs"),L"*.mp4;*.mov;*.wmv;*.mkv;*.webm;*.avi;*.m4v;*.flv;*.ts;*.ogv;*.gif;*.png;*.jpg;*.jpeg;*.webp;*.bmp"},
        {tr(L"Изображения",L"Images"),L"*.png;*.jpg;*.jpeg;*.webp;*.bmp"},
        {tr(L"Видео и GIF",L"Videos and GIFs"),L"*.mp4;*.mov;*.wmv;*.mkv;*.webm;*.avi;*.m4v;*.flv;*.ts;*.ogv;*.gif"}};
    FILEOPENDIALOGOPTIONS opts=0;
    dialog->GetOptions(&opts);
    dialog->SetOptions(opts|FOS_ALLOWMULTISELECT|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_NOCHANGEDIR);
    dialog->SetFileTypes(ARRAYSIZE(types),types);
    dialog->SetTitle(tr(L"Добавить свои обои",L"Add wallpapers"));
    dialog->SetOkButtonLabel(tr(L"Добавить",L"Add"));
    IShellItem *dir=nullptr;
    if(!initialDir.empty() && SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(),nullptr,IID_PPV_ARGS(&dir)))) {
        dialog->SetFolder(dir);
        dir->Release();
    }
    ScopedModal modalScope(modal);
    hr=dialog->Show(mainWnd);
    IShellItemArray *results=nullptr;
    if(SUCCEEDED(hr) && SUCCEEDED(dialog->GetResults(&results))) {
        DWORD count=0;
        results->GetCount(&count);
        for(DWORD i=0;i<count;++i) {
            IShellItem *item=nullptr;
            if(FAILED(results->GetItemAt(i,&item)))continue;
            PWSTR file=nullptr;
            if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&file))) {
                paths.emplace_back(file);
                CoTaskMemFree(file);
            }
            item->Release();
        }
        results->Release();
    }
    dialog->Release();
    return paths;
}

wstring choose(bool save) {
    wchar_t a[2048]{};
    if (save) wcscpy(a, L"Teto Desk.png");
    OPENFILENAMEW of{sizeof(of)};
    of.hwndOwner = IsWindowVisible(mainWnd) ? mainWnd : nullptr;
    of.nMaxFile = 2048;
    of.lpstrFile = a;
    of.lpstrDefExt = save ? L"png" : nullptr;
    of.lpstrFilter =
        save  ? L"PNG\0*.png\0\0"
              : tr(L"Программы и ярлыки\0*.exe;*.lnk;*.url\0Все файлы\0*.*\0\0", L"Apps and shortcuts\0*.exe;*.lnk;*.url\0All files\0*.*\0\0");
    of.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
               (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST | OFN_NODEREFERENCELINKS);
    ScopedModal modalScope(modal);
    auto ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
    return ok ? wstring(a) : L"";
}

void savePlaylist() {
    if (testing || !music::ui.ready) return;
    wchar_t path[2048] = L"favorites.m3u";
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = IsWindowVisible(mainWnd) ? mainWnd : nullptr;
    dialog.lpstrFile = path;
    dialog.nMaxFile = 2048;
    dialog.lpstrFilter = tr(L"Плейлист M3U\0*.m3u\0\0", L"M3U playlist\0*.m3u\0\0");
    dialog.lpstrDefExt = L"m3u";
    dialog.Flags = OFN_NOCHANGEDIR | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ScopedModal modalScope(modal);
    bool ok = GetSaveFileNameW(&dialog);
    if (ok && PathMatchSpecW(path, L"*.m3u")) music::exportPlaylist(path);
    else if (ok) notify(tr(L"Укажите расширение .m3u", L"Use the .m3u extension"));
}
void setupSpotify() {
    if (music::ui.busy || testing) return;
    if (music::ui.configured) {
        if (confirm(tr(L"Отключить синхронизацию Spotify и удалить сохранённый токен?", L"Disconnect Spotify and delete the saved token?")))
            music::configure({}, {});
        return;
    }
    wstring id, token;
    if (!ask(L"Spotify · Client ID", tr(L"Официальное приложение Spotify для Windows · OAuth PKCE", L"Spotify for Windows · OAuth PKCE"), id, 32))
        return;
    if (!spotify::validClient(id)) return notify(tr(L"Проверьте Client ID Spotify", L"Check your Spotify client ID"));
    if (!ask(L"Spotify · Refresh token", tr(L"user-read-currently-playing и user-library-modify", L"user-read-currently-playing and user-library-modify"), token, 8192, true))
        return;
    if (!spotify::tokenText(token)) {
        spotify::wipe(token);
        return notify(tr(L"Проверьте refresh token Spotify", L"Check your Spotify refresh token"));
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

void desktopNotice(const wchar_t *message) {
    notify(message);
    if (testing || !mainWnd || (IsWindowVisible(mainWnd) && !IsIconic(mainWnd))) return;
    NOTIFYICONDATAW ni{sizeof(ni)};
    ni.hWnd=mainWnd;
    ni.uID=1;
    ni.uFlags=NIF_INFO;
    ni.dwInfoFlags=NIIF_INFO;
    wcscpy(ni.szInfoTitle,L"TetoDesk");
    lstrcpynW(ni.szInfo,message,int(std::size(ni.szInfo)));
    Shell_NotifyIconW(NIM_MODIFY,&ni);
}

namespace inputLayout {
constexpr UINT_PTR timer=5;
struct Pending {
    HWND window=nullptr;
    DWORD tid=0;
    HKL old=nullptr;
    Ticks until=0;
    bool waiting(HKL actual,Ticks t) const {return actual==old && t<until;}
};
inline Pending pending;
inline void check() {
    HWND fg=GetForegroundWindow();
    DWORD tid=fg ? GetWindowThreadProcessId(fg,nullptr) : 0;
    bool same=fg && fg==pending.window && tid==pending.tid;
    HKL actual=GetKeyboardLayout(tid);
    if(same && pending.waiting(actual,now())) return;
    KillTimer(mainWnd,timer);
    bool changed=same && actual && actual!=pending.old;
    if (same && !changed)
        desktopNotice(tr(L"Приложение не сменило раскладку. Нажмите Win + Пробел.",
                         L"The app did not switch layouts. Press Win + Space."));
    pending={};
    if(changed && p.osd) {
        island2::state.lastLang=hklLangName(actual);
        island2::state.showLang(island2::state.lastLang);
    }
    motion.dockNeedsPaint=true;
    if(tiles[BARR].visible) repaint(BARR);
    if(tiles[ISLAND].visible) repaint(ISLAND);
    setTimerRate(16);
}
}

void switchKeyboardLayout() {
    if (testing || inputLayout::pending.window) return;
    int n = GetKeyboardLayoutList(0, nullptr);
    if (n <= 1) {
        notify(tr(L"Установлена одна раскладка клавиатуры", L"Only one keyboard layout is installed"));
        return;
    }
    vector<HKL> list(static_cast<size_t>(n));
    n = GetKeyboardLayoutList(n, list.data());
    if (n <= 1) return;

    HWND fg = GetForegroundWindow();
    DWORD tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    HKL cur = GetKeyboardLayout(tid);
    int curIdx = -1;
    for (int i = 0; i < n; ++i) {
        if (list[i] == cur) {
            curIdx = i;
            break;
        }
    }
    if (curIdx < 0) {
        LANGID curLang = LOWORD(reinterpret_cast<uintptr_t>(cur));
        for (int i = 0; i < n; ++i) {
            if (LOWORD(reinterpret_cast<uintptr_t>(list[i])) == curLang) {
                curIdx = i;
                break;
            }
        }
    }
    HKL next = list[size_t((curIdx + 1) % n)];

    if (!fg || !tid || !cur) return;
    wchar_t cls[64]{};
    GetClassNameW(fg,cls,64);
    bool shell=!_wcsicmp(cls,L"Progman") || !_wcsicmp(cls,L"WorkerW") ||
               !_wcsicmp(cls,L"Shell_TrayWnd") || !_wcsicmp(cls,L"Shell_SecondaryTrayWnd") ||
               !_wcsicmp(cls,tileClass);
    GUITHREADINFO info{sizeof(info)};
    HWND target=fg;
    if(GetGUIThreadInfo(tid,&info) && info.hwndFocus &&
       GetWindowThreadProcessId(info.hwndFocus,nullptr)==tid) target=info.hwndFocus;
    if(GetForegroundWindow()!=fg) return;
    bool sent=false;
    if(shell) {
        // Only the shell uses the OS shortcut. Never send it after a posted request.
        INPUT seq[4]{};
        for(auto &key:seq) key.type=INPUT_KEYBOARD;
        seq[0].ki.wVk=seq[3].ki.wVk=VK_LWIN;
        seq[1].ki.wVk=seq[2].ki.wVk=VK_SPACE;
        seq[2].ki.dwFlags=seq[3].ki.dwFlags=KEYEVENTF_KEYUP;
        sent=SendInput(4,seq,sizeof(INPUT))==4;
    } else {
        sent=PostMessageW(target,WM_INPUTLANGCHANGEREQUEST,0,reinterpret_cast<LPARAM>(next))!=FALSE;
    }
    if(!sent) {
        desktopNotice(tr(L"Windows отклонила смену раскладки. Нажмите Win + Пробел.",
                         L"Windows declined the layout change. Press Win + Space."));
        return;
    }
    if(SetTimer(mainWnd,inputLayout::timer,25,nullptr))
        inputLayout::pending={fg,tid,cur,now()+500};
}

void addPin(wstring path) {
    if (path.empty()) return;
    if (p.pins.size() >= MAX_PINS) {
        notify(tr(L"В доке уже 12 ярлыков", L"The dock already has 12 shortcuts"));
        return;
    }
    if (std::any_of(p.pins.begin(), p.pins.end(), [&](auto &v) { return !_wcsicmp(v.c_str(), path.c_str()); })) {
        notify(tr(L"Ярлык уже в доке", L"Already pinned"));
        return;
    }
    p.pins.push_back(path);
    getPins();
    notify(tr(L"Добавлено в док", L"Pinned to dock"));
}

bool importWallpapers(const vector<wstring> &paths) {
    if(paths.empty()) return false;
    int before=wallLib::size(), selected=-1;
    for(const auto &file:paths) {
        if(!isImageFile(file) && !isVideoFile(file)) continue;
        wallLib::append(file);
        selected=wallLib::find(file);
    }
    if(!wallLib::saveAdded(before)) {
        notify(tr(L"Не удалось сохранить библиотеку обоев",L"Could not save your wallpaper library"));
        return false;
    }
    if(selected<0) {
        notify(tr(L"Выберите изображения, видео или GIF",L"Select images, videos or GIFs"));
        return false;
    }
    int added=wallLib::size()-before;
    if(p.custom==wallLib::files[selected]) {
        videoMgr.forgetCustom(false,true);
        thumb[CUSTOM_BG].reset();
        customImageRetry=0;
    }
    browseScene(BUILTIN_BG+selected);
    wallLib::thumbs.clear();
    if(paths.size()>1 || wallLib::size()>1) wallLib::visible=true;
    const auto &file=wallLib::files[selected];
    if(!preview(CUSTOM_BG)) {
        if(isVideoFile(file) && !videoMgr.customImportPending() && PathFileExistsW(file.c_str()))
            videoMgr.importAnyVideo(file);
        else notify(tr(L"Файл добавлен, предпросмотр недоступен",L"File listed, preview unavailable"));
    } else if(!added) notify(tr(L"Эти обои уже есть в библиотеке",L"Already in your library"));
    else notify(fmt(tr(L"Добавлено обоев: %d", L"Wallpapers added: %d"),added));
    if(page!=1 && paths.size()>1 && !testing)showStudio(1);
    return true;
}

void importArt(const wstring &path) {
    if(!path.empty()) importWallpapers({path});
}

bool canApplyScene() {
    if(choice!=CUSTOM_BG) return true;
    if(p.custom.empty()) return false;
    if(preview(CUSTOM_BG)) return true;
    if(isVideoFile(p.custom) && !videoMgr.customImportPending() && PathFileExistsW(p.custom.c_str())) {
        const wstring file=p.custom;
        return videoMgr.importAnyVideo(file)==VID_READY;
    }
    notify(tr(L"Обои недоступны. Проверьте файл или дождитесь импорта",L"Wallpaper unavailable. Check the file or wait for import"));
    return false;
}

bool removeCustomWallpaper(const wstring &expected) {
    if (expected.empty() || p.custom != expected || videoMgr.customImportPending()) return false;
    const bool active = wallLib::selectedOnDesk();
    const bool selected = choice == CUSTOM_BG;
    const int pos=wallLib::find(expected);
    if(pos>=0 && !wallLib::erase(pos)) return false;
    if(active) {p.bg=0;p.applied.clear();}
    if(selected) choice=p.bg;
    if(selected || motion.heroFrom==CUSTOM_BG || motion.heroTo==CUSTOM_BG)
        motion.snapHero(choice);
    p.custom.clear();
    if(p.bg==CUSTOM_BG) p.custom=p.applied;
    else if(wallLib::size()) p.custom=wallLib::files[clamp(pos,0,wallLib::size()-1)];
    p.resolveScene = 0;
    if(active) paintedPath.clear();
    customImageRetry = 0;
    thumb[CUSTOM_BG].reset();
    videoMgr.forgetCustom(active, selected);
    wallLib::thumbs.clear();
    return true;
}

void drops(HDROP files, int from) {
    UINT n=DragQueryFileW(files,0xffffffff,nullptr,0);
    bool pinsChanged=false;
    vector<wstring> paths;
    for(UINT i=0;i<n;++i) {
        UINT len=DragQueryFileW(files,i,nullptr,0);
        wstring name(len+1,L'\0');
        if(!len || !DragQueryFileW(files,i,name.data(),len+1))continue;
        name.resize(len);
        if(from==STUDIO && (page==0 || page==1) && (isImageFile(name) || isVideoFile(name)))
            paths.push_back(std::move(name));
        else if(i<12 && (from!=DOCK || PathMatchSpecW(name.c_str(),L"*.exe;*.lnk"))) {
            addPin(name);pinsChanged=true;
        }
    }
    DragFinish(files);
    if(!paths.empty()) importWallpapers(paths);
    settings(true);
    if(pinsChanged)updateDesk();
    if(mainWnd)InvalidateRect(mainWnd, nullptr, FALSE);
}

void openMusicEditor(int modeIdx) {
    int m = clamp(modeIdx, 0, MUSIC_SCENES - 1);
    if (musicEditor.onDesktop) musicDrag::stop(false, false);
    musicEditor.open = true;
    musicEditor.mode = m;
    musicEditor.draft = p.musicLayout[m];
    musicEditor.draft.clampValues();
    musicEditor.mockupDragging = false;
    page = 4;
    if (mainWnd) InvalidateRect(mainWnd, nullptr, FALSE);
    setTimerRate(16);
}

void cancelMusicEditor() {
    if (musicEditor.onDesktop) musicDrag::stop(false, false);
    if (!musicEditor.open) return;
    musicEditor.open = false;
    musicEditor.mockupDragging = false;
    musicEditor.releaseScratch();
    refreshDesktopMusicOverlay();
    if (mainWnd) InvalidateRect(mainWnd, nullptr, FALSE);
}

void flipPause();

bool activateMusicOverlay(int mode) {
    if (recovery::safe) return false;
    bool needsLayout = !deskOn() || !wallRenderActive();
    p.wall = p.desk = p.overlays = 1;
    p.wpePass = 0;
    p.effect = 5;
    p.mode = mode;
    if (paused) flipPause();
    if (needsLayout && !testing) updateDesk();
    fxTime = 0;
    return true;
}

void commitMusicEditor() {
    if (musicEditor.onDesktop) musicDrag::stop(true, false);
    if (!musicEditor.open) return;
    int m = clamp(musicEditor.mode, 0, MUSIC_SCENES - 1);
    musicEditor.draft.clampValues();
    p.musicLayout[m] = musicEditor.draft;
    activateMusicOverlay(m);
    musicEditor.open = false;
    musicEditor.mockupDragging = false;
    musicEditor.releaseScratch();
    settings(true);
    refreshDesktopMusicOverlay();
    notify(tr(L"Настройки сцены сохранены", L"Scene layout saved"));
    if (mainWnd) InvalidateRect(mainWnd, nullptr, FALSE);
}

void nudgeMusicDraft(int dxUnits, int dyUnits) {
    if (!musicEditor.open) return;
    if (musicEditor.draft.isFullSize()) {
        notify(tr(L"Уменьши размер, чтобы переместить", L"Reduce size to move"), 2200);
        return;
    }
    musicEditor.draft.posX = clamp(musicEditor.draft.posX + dxUnits, 0, 10000);
    musicEditor.draft.posY = clamp(musicEditor.draft.posY + dyUnits, 0, 10000);
    if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
    if (mainWnd) InvalidateRect(mainWnd, nullptr, FALSE);
}

void adjust(Buttons &b, int id, float x, bool commit) {
    for (auto &h : b.hits)
        if (h.id == id) {
            float n = clamp((x - h.x - 4) / max(1.f, h.w - 8), 0.f, 1.f);
            if (id == A_MUSIC_SIZE || id == A_MUSIC_OPACITY) {
                if (!musicEditor.open) return;
                if (id == A_MUSIC_SIZE)
                    musicEditor.draft.sizePct = clamp(15 + int(lroundf(n * 85.f)), 15, 100);
                else
                    musicEditor.draft.opacityPct = clamp(int(lroundf(n * 100.f)), 0, 100);
                if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
                return;
            }
            if (id == A_DOCK_SIZE) {
                int next = clamp(70 + int(lroundf(n * 80.f)), 70, 150);
                if (p.size[DOCK] != next) {
                    p.size[DOCK] = next;
                    if (dockOverflowMenu.visible) dockOverflowMenu.hide();
                    layoutDock();
                    motion.dockNeedsPaint = true;
                    if (tiles[DOCK].visible) repaint(DOCK);
                    setTimerRate(16);
                }
                if (commit) settings(true);
                return;
            }
            int v = int(roundf(n * 100));
            if (id == A_VOLUME)
                sound.levels(v);
            else if (id == A_SEEK) {
                if (b.pressedTrack != trackGeneration || !song.hasTrackMeta || !song.canSeek || song.duration <= 0) return;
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
bool overflowDownWasOpen = false;

POINT overflowAnchorScreen() {
    auto &d = tiles[DOCK];
    float z = max(0.25f, d.z);
    if (d.handle && d.visible) {
        float lx = overflowBtnX > 0.f ? overflowBtnX : dockWidth() * .5f;
        float ly = overflowBtnTopY > 0.f ? overflowBtnTopY : float(heights[DOCK]) - 64.f;
        return {d.x + int(lroundf(lx * z)), d.y + int(lroundf(ly * z))};
    }
    POINT cur{};
    GetCursorPos(&cur);
    return {cur.x, max(int(area.top) + 80, int(displays::active.rect.bottom) - 52)};
}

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
    return {cur.x, max(int(area.top) + 80, int(displays::active.rect.bottom) - 52)};
}

void useAction(int id, int kind) {
    if (id < 1 || closing || modal) return;
    if(kind==STUDIO && (id==A_COMMANDS || commands::visible)){
        if(id==commands::ignoreId)return;
        int idx=commands::startRow()+id-commands::first;
        bool run=id>=commands::first && id<commands::first+commands::rows && idx<int(commands::items.size());
        commands::visible=id==A_COMMANDS && !commands::visible;
        if(commands::visible){commands::query.clear();commands::filter();}
        studioButtons.down=studioButtons.hot=-1;
        studioButtons.hits.clear();
        InvalidateRect(mainWnd,nullptr,FALSE);
        if(!run)return;
        id=commands::items[idx].id;
        if(id==A_LIBRARY) {
            int pos=commands::items[idx].wallpaper;
            if(pos>=0) browseScene(BUILTIN_BG+pos);
            wallLib::visible=true;wallLib::reveal();
            showStudio(1);
            return;
        }
        if (id == commands::panelDiagnostics) {
            p.panelDiagnostics = !p.panelDiagnostics;
            panelDiag.initialized = false;
            settings(true);
            nextCheck = 0;
            notify(p.panelDiagnostics ? tr(L"Журнал панелей включён", L"Panel diagnostics enabled")
                                      : tr(L"Журнал панелей выключен", L"Panel diagnostics disabled"));
            return;
        }
        if(id>=commands::fps30 && id<=commands::fpsAuto){
            constexpr int rates[] = {30,60,90,120,200,0};
            p.fps = rates[id-commands::fps30];
            settings(true);
            setTimerRate(16);
            return;
        }
    }
    if (id >= A_MARK && (kind == ISLAND || kind == MUSIC)) {
        auto &marks = music::ui.index.marks(song.key);
        if (std::binary_search(marks.begin(), marks.end(), id - A_MARK))
            seekTrack(snapshot(song), id - A_MARK);
        return;
    }
    if (id > A_DAY && id <= A_DAY + 31) {
        auto dt = agenda::month;
        if (!dt.wYear || id - A_DAY > agenda::days(dt)) return;
        dt.wDay = WORD(id - A_DAY);
        calAnim::openDay(dt);
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        setTimerRate(16);
        return;
    }
    if (id == A_CAL_BACK) {
        calAnim::closeDay();
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        setTimerRate(16);
        return;
    }
    if (id == A_CAL_NOTE_BACK) {
        calAnim::closeNote();
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        setTimerRate(16);
        return;
    }
    if (id == A_CAL_PAGE) {
        calAnim::pageFirst = calAnim::pageFirst ? 0 : 4;
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        return;
    }
    if (id == A_CAL_ADD) {
        if (calAnim::activeDay < 1 || calAnim::activeDay > 31) return;
        SYSTEMTIME dt = calAnim::activeDate.wYear ? calAnim::activeDate : agenda::month;
        dt.wDay = WORD(calAnim::activeDay);
        auto list = agenda::dayList(calAnim::activeDay);
        if (int(list.size()) >= agenda::MAX_DAY_NOTES) {
            notify(tr(L"Максимум 8 заметок на одну дату", L"Maximum 8 notes per date"));
            return;
        }
        wstring value;
        if (!ask(dateStr(dt, L"d MMMM yyyy"),
                 tr(L"Новая заметка на эту дату (до 320 символов)", L"New note for this date (up to 320 chars)"),
                 value, 320) || value.empty()) return;
        list.push_back(value);
        if (!agenda::saveDayList(dt, list)) {
            notify(tr(L"Не удалось сохранить заметку", L"Could not save note"));
            return;
        }
        calAnim::pageFirst = int(list.size()) > 4 ? 4 : 0;
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        setTimerRate(16);
        return;
    }
    if (id >= A_CAL_EXPAND && id < A_CAL_EXPAND + agenda::MAX_DAY_NOTES) {
        int idx = id - A_CAL_EXPAND;
        auto list = agenda::dayList(calAnim::activeDay);
        if (idx >= 0 && idx < int(list.size())) {
            int h = computeExpandedNoteHeight(list[idx], widths[CALENDAR]);
            calAnim::openNote(idx, h);
            if (tiles[CALENDAR].visible) repaint(CALENDAR);
            setTimerRate(16);
        }
        return;
    }
    if (id >= A_CAL_COPY && id < A_CAL_COPY + agenda::MAX_DAY_NOTES) {
        int idx = id - A_CAL_COPY;
        auto list = agenda::dayList(calAnim::activeDay);
        if (idx >= 0 && idx < int(list.size())) {
            bool copied = island2::state.copyText(list[idx]);
            if (copied || testing) {
                calAnim::onCopied(idx, list[idx]);
                notify(tr(L"Заметка скопирована", L"Note copied"), 1800);
                if (tiles[CALENDAR].visible) repaint(CALENDAR);
                setTimerRate(16);
            }
        }
        return;
    }
    if (id >= A_CAL_EDIT && id < A_CAL_EDIT + agenda::MAX_DAY_NOTES) {
        int idx = id - A_CAL_EDIT;
        if (calAnim::activeDay < 1 || calAnim::activeDay > 31) return;
        SYSTEMTIME dt = calAnim::activeDate.wYear ? calAnim::activeDate : agenda::month;
        dt.wDay = WORD(calAnim::activeDay);
        auto list = agenda::dayList(calAnim::activeDay);
        if (idx < 0 || idx >= int(list.size())) return;
        wstring value = list[idx];
        if (!ask(dateStr(dt, L"d MMMM yyyy"),
                 tr(L"Изменить заметку. Очистите поле, чтобы удалить.", L"Edit note. Leave empty to delete."),
                 value, 320)) return;
        if (value.empty()) {
            list.erase(list.begin() + idx);
            if (!agenda::saveDayList(dt, list)) {
                notify(tr(L"Не удалось удалить заметку", L"Could not delete note"));
                return;
            }
            calAnim::onEraseNote(idx, int(list.size()));
        } else {
            list[idx] = value;
            if (!agenda::saveDayList(dt, list)) {
                notify(tr(L"Не удалось сохранить заметку", L"Could not save note"));
                return;
            }
            if (calAnim::expandedIdx == idx) {
                calAnim::openNote(idx, computeExpandedNoteHeight(value, widths[CALENDAR]));
            }
        }
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        setTimerRate(16);
        return;
    }
    if (id >= A_CAL_DEL && id < A_CAL_DEL + agenda::MAX_DAY_NOTES) {
        int idx = id - A_CAL_DEL;
        if (calAnim::activeDay < 1 || calAnim::activeDay > 31) return;
        SYSTEMTIME dt = calAnim::activeDate.wYear ? calAnim::activeDate : agenda::month;
        dt.wDay = WORD(calAnim::activeDay);
        auto list = agenda::dayList(calAnim::activeDay);
        if (idx < 0 || idx >= int(list.size())) return;
        list.erase(list.begin() + idx);
        if (!agenda::saveDayList(dt, list)) {
            notify(tr(L"Не удалось удалить заметку", L"Could not delete note"));
            return;
        }
        calAnim::onEraseNote(idx, int(list.size()));
        if (tiles[CALENDAR].visible) repaint(CALENDAR);
        setTimerRate(16);
        return;
    }
    if(id==A_MONTH_BACK || id==A_MONTH_NEXT || id==A_TODAY) {
        calAnim::closeDay();
        if(id==A_TODAY)agenda::loadMonth(today());
        else agenda::loadMonth(agenda::month,id==A_MONTH_NEXT?1:-1);
        repaint(CALENDAR);return;
    }
    if (id == A_COLLAPSE_TASK) {
        notesAnim::close();
        if (tiles[NOTES].visible) repaint(NOTES);
        setTimerRate(16);
        return;
    }
    if (id >= A_COPY_TASK && id < A_COPY_TASK + 8) {
        int i = id - A_COPY_TASK;
        if (i >= 0 && i < int(p.tasks.size())) {
            bool copied = island2::state.copyText(p.tasks[i]);
            if (copied || testing) {
                notesAnim::onCopied(i, p.tasks[i], kind == ISLAND);
                notify(tr(L"Заметка скопирована", L"Note copied"), 1800);
                if (tiles[NOTES].visible) repaint(NOTES);
                if (tiles[ISLAND].visible) repaint(ISLAND);
                setTimerRate(16);
            }
        }
        return;
    }
    if (id >= A_EXPAND_TASK && id < A_EXPAND_TASK + 8) {
        int i = id - A_EXPAND_TASK;
        if (i >= 0 && i < int(p.tasks.size())) {
            int h = computeExpandedNoteHeight(p.tasks[i]);
            notesAnim::toggle(i, h);
            if (tiles[NOTES].visible) repaint(NOTES);
            setTimerRate(16);
        }
        return;
    }
    if(id==A_TASK_PAGE || (id>=A_DELETE_TASK && id<A_DELETE_TASK+8) ||
       (id>=A_REPEAT_TASK && id<A_REPEAT_TASK+8) || (id>=A_TODO && id<A_TODO+8)){
        if(id==A_TASK_PAGE)agenda::firstTask=agenda::firstTask?0:4;
        else {
            int i=id>=A_REPEAT_TASK?id-A_REPEAT_TASK:id>=A_DELETE_TASK?id-A_DELETE_TASK:id-A_TODO;
            if(i>=int(p.tasks.size()))return;
            agenda::newDay(p,agenda::dateKey(today()));
            if(id>=A_REPEAT_TASK)p.daily^=1<<i;
            else if(id>=A_DELETE_TASK)agenda::erase(p,i);
            else p.done^=1<<i;
            if(agenda::firstTask>=int(p.tasks.size()))agenda::firstTask=0;
            settings(true);
        }
        if(tiles[NOTES].visible)repaint(NOTES);
        if(tiles[ISLAND].visible)repaint(ISLAND);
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
    } else if (id>=A_LIBRARY_ITEM && id<A_LIBRARY_ITEM+wallLib::perPage+2) {
        int row=id-A_LIBRARY_ITEM;
        int pos=row<wallLib::perPage ? BUILTIN_BG+wallLib::first+row :
            (wallLib::current()+row-wallLib::perPage+1)%wallLib::total();
        if(!browseScene(pos)) return;
        dirty=false;
    } else if (id >= A_SELECT && id < A_SELECT + BG_SLOTS) {
        int item=id-A_SELECT;
        if(item==CUSTOM_BG) {
            if(p.custom.empty()) return;
            if(wallLib::size()>1)wallLib::visible=true;
            item+=max(0,wallLib::find(p.custom));
        }
        if(!browseScene(item)) return;
        dirty = false;
        if (kind == ISLAND) {
            wallLib::apply();
            p.wall = 1;
            p.wpePass = 0;
            layout = dirty = true;
        }
    } else if (id >= A_COLOR && id < A_COLOR + 4) {
        p.accent = id - A_COLOR;
        ac = accents[p.accent];
        layout = true;
    } else if (id >= A_EFFECT && id < A_EFFECT + 7) {
        if (musicEditor.onDesktop) cancelMusicEditor();
        p.effect = id - A_EFFECT;
        layout = true;
    } else if (id >= A_MODE && id < A_MODE + 11) {
        if (musicEditor.onDesktop) cancelMusicEditor();
        p.mode = id - A_MODE;
        layout = true;
    } else if (id >= A_MUSIC_ALIGN && id < A_MUSIC_ALIGN + 9) {
        if (!musicEditor.open) return;
        if (musicEditor.draft.isFullSize()) {
            notify(tr(L"Уменьши размер, чтобы переместить", L"Reduce size to move"), 2200);
            return;
        }
        static constexpr int gridVals[3] = {0, 5000, 10000};
        int cell = id - A_MUSIC_ALIGN;
        musicEditor.draft.posX = gridVals[cell % 3];
        musicEditor.draft.posY = gridVals[cell / 3];
        if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
        InvalidateRect(mainWnd, nullptr, FALSE);
        return;
    } else if (auto *app = dockApp(id)) {
        clickDockApp(*app);
        return;
    } else if (id == A_OVERFLOW) {
        bool wasOpen = std::exchange(overflowDownWasOpen, false);
        if (dockOverflowMenu.visible || wasOpen) {
            dockOverflowMenu.hide();
            return;
        }
        if (dockOverflow.empty()) return;
        winPeek.hide();
        systray::hideAll();
        POINT anc = overflowAnchorScreen();
        dockOverflowMenu.show(dockOverflow, anc.x, anc.y);
        setTimerRate(16);
        return;
    } else if (id == A_DOCK_SIZE_85 || id == A_DOCK_SIZE_100 || id == A_DOCK_SIZE_120) {
        p.size[DOCK] = id == A_DOCK_SIZE_85 ? 85 : id == A_DOCK_SIZE_100 ? 100 : 120;
        if (dockOverflowMenu.visible) dockOverflowMenu.hide();
        layoutDock();
        motion.dockNeedsPaint = true;
        layout = true;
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
    } else
        switch (id) {
        case A_HIDE:
            ShowWindow(mainWnd,SW_MINIMIZE);
            return;
        case A_TO_TRAY:
            hideStudio();
            return;
        case A_OPEN:
            showStudio();
            return;
        case A_EXIT:
            PostMessageW(mainWnd, WM_APP + 88, 0, 0);
            return;
        case A_LANG:
            p.language=!p.language;
            english.store(p.language!=0);
            weather=Weather{};
            weatherDue=0;
            getPins();
            toastText.clear();
            layout=true;
            break;
        case A_THEME:
            p.light=!p.light;
            applyDarkFrame(mainWnd,true,p.light);
            break;
        case A_SCREEN: {
            if (musicEditor.onDesktop) cancelMusicEditor();
            ScopedModal modalScope(modal);
            bool picked=displays::selectScreen();
            if (!picked) return;
            syncTaskbar(true);
            gOrigWorkArea={};
            dockBarFill=false;
            layout=hard=true;
            break;
        }
        case A_RECOVER:
        case A_SAFE: {
            if (musicEditor.onDesktop) cancelMusicEditor();
            bool recover=id==A_RECOVER;
            quick::hide();
            if(showWnd)finishShow();
            recovery::safe=!recover && !recovery::safe;
            recovery::rescue=recover;
            if(!recovery::safe){
                recovery::healthy();
                recovery::begin(false);
                startDesktopServices();
            }
            if(recover){p.dock=p.desk=1;settings(true);}
            syncTaskbar(true);
            deskCorner.destroy();
            hiddenDock=dockBarFill=expanded=false;
            motion.dockHideT=0;
            motion.snapIsland(false);
            if(!testing)showStudio(0);
            layoutDock();
            updateDesk(true);
            nextCheck=0;
            setTimerRate(16);
            notify(recover?tr(L"Док восстановлен. Панель Windows доступна до перезапуска",L"Dock restored. Windows taskbar kept for this session"):
                recovery::safe?tr(L"Безопасный режим. Настройки сохранены",L"Safe mode. Layout preserved"):tr(L"Обычный режим",L"Normal mode"));
            return;
        }
        case A_ENABLE:
            if(recovery::safe){p.desk=1;settings(true);useAction(A_SAFE,kind);return;}
            p.desk = !p.desk;
            layout = true;
            notify(p.desk ? tr(L"Рабочий стол включён", L"Desktop enabled") : tr(L"Элементы Teto Desk скрыты", L"TetoDesk hidden"));
            break;
        case A_APPLY:
            if(!canApplyScene())return;
            wallLib::apply();
            p.wall = p.desk = 1;
            p.wpePass = 0;
            layout = true;
            notify(tr(L"Тема применена на рабочий стол", L"Wallpaper applied"));
            break;
        case A_STEP:
        case A_STEP_BACK: {
            stepScene(id==A_STEP ? 1 : -1);
            dirty=false;
            break;
        }
        case A_LIBRARY:
            wallLib::visible=!wallLib::visible;
            if(wallLib::visible) wallLib::reveal();
            else wallLib::thumbs.clear();
            dirty=false;
            break;
        case A_LIBRARY_BACK:
        case A_LIBRARY_NEXT:
            if(!wallLib::visible) return;
            wallLib::first=clamp(wallLib::first+(id==A_LIBRARY_NEXT?1:-1)*wallLib::perPage,
                                0,wallLib::pageStart(wallLib::size()-1));
            studioButtons.down=-1;
            dirty=false;
            break;
        case A_IMPORT:
            if(!importWallpapers(chooseWallpapers()))return;
            break;
        case A_REMOVE_WALLPAPER: {
            const auto file = p.custom;
            if (file.empty()) return;
            if (videoMgr.customImportPending()) {
                notify(tr(L"Дождитесь окончания импорта видео", L"Wait for the video import to finish"));
                return;
            }
            wstring question = tr(L"Удалить обои из TetoDesk?", L"Remove this wallpaper from TetoDesk?");
            question += L"\n\n" + wstring(PathFindFileNameW(file.c_str())) + L"\n\n";
            question += tr(L"Исходный файл останется на диске.", L"The original file will stay on disk.");
            if (wallLib::selectedOnDesk())
                question += tr(L"\nТекущая сцена сменится на «Протокол 04».", L"\nProtocol 04 will become the current scene.");
            if (!confirm(question)) return;
            layout = wallLib::selectedOnDesk();
            if (!removeCustomWallpaper(file)) {
                notify(tr(L"Не удалось удалить обои. Проверьте библиотеку", L"Could not remove wallpaper. Check the library"));
                return;
            }
            notify(tr(L"Обои удалены из TetoDesk", L"Wallpaper removed from TetoDesk"));
            break;
        }
        case A_WPE_PASS:
            p.wpePass = !p.wpePass;
            layout = true;
            notify(p.wpePass ? tr(L"Режим Wallpaper Engine / внешних обоев включён", L"External wallpapers enabled")
                             : tr(L"Живые обои Teto Desk включены", L"TetoDesk wallpapers enabled"));
            break;
        case A_WPE_IMPORT: {
            wstring wpeDir = findWallpaperEngineDir();
            if(!importWallpapers(chooseWallpapers(wpeDir)))return;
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
            p.autohide=!dockAuto();
            recovery::rescue=false;
            hiddenDock = false;
            wakeDock = now() + 1600;
            layout = true;
            break;
        case A_HIDETASKBAR:
            p.hideTaskbar=!replaceBar();
            recovery::rescue=false;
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
        case A_OVERLAYS:
            p.overlays=!p.overlays;
            layout=true;
            fxTime=0;
            if(showWnd)InvalidateRect(showWnd,nullptr,FALSE);
            break;
        case A_PAUSE:
            flipPause();
            // Recompose immediately, including the static legacy backing on Win10.
            layout = true;
            fxTime=0;
            dirty = false;
            if (showWnd) InvalidateRect(showWnd, nullptr, FALSE);
            break;
        case A_GRID:
            p.magnet=!p.magnet;
            break;
        case A_FLOAT:
            p.floating=!p.floating;
            layout=true;
            break;
        case A_MIXER:
        case A_NETWORK:
            quick::open(id==A_NETWORK);
            return;
        case A_ALIGN_WIDGETS: {
            int movedCount=widgetGrid::tidyVisible();
            layout=dirty=movedCount>0;
            notify(movedCount?tr(L"Края виджетов выровнены",L"Widget edges aligned")
                             :tr(L"Нет близких краёв для выравнивания",L"No nearby edges to align"));
            break;
        }
        case A_SNAP:
            for (int i = 0; i < WALL; i++) {
                p.px[i] = p.py[i] = -1;
                p.size[i] = 100;
            }
            layout = true;
            notify(tr(L"Позиции виджетов сброшены", L"Widget positions reset"));
            break;
        case A_STYLE:
            p.analog = !p.analog;
            layout = true;
            break;
        case A_CITY: {
            wstring city = p.city;
            if (!ask(tr(L"Город для погоды", L"Weather location"), tr(L"Запрос в Open-Meteo, пустое поле отключает погоду", L"Uses Open-Meteo. Clear the field to disable weather."), city, 64))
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
                if (p.osd) island2::state.showFocus(fmt(tr(L"Фокус · %d мин", L"Focus · %d min"), p.focus));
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
        case A_NEW_DAILY:
        case A_NEW_TASK: {
            if (p.tasks.size() >= 8) {
                notify(tr(L"Сначала уберите завершённые задачи", L"Clear completed tasks first"));
                return;
            }
            wstring s;
            if (!ask(id==A_NEW_DAILY?tr(L"Каждый день",L"Every day"):tr(L"Новая задача", L"New task"), tr(L"Хранится локально на этом компьютере", L"Stored locally on this computer"), s, 320) || s.empty()) return;
            notesAnim::close();
            agenda::newDay(p,agenda::dateKey(today()));
            int bit=1<<int(p.tasks.size());
            p.done&=~bit;
            p.daily=(p.daily&~bit)|(id==A_NEW_DAILY?bit:0);
            p.tasks.push_back(s);
            auto sorted=agenda::order(p);
            agenda::firstTask=std::find(sorted.begin(),sorted.end(),int(p.tasks.size()-1))-sorted.begin()>=4?4:0;
            layout = true;
            break;
        }
        case A_CLEAR_TASK:
            for (int i = int(p.tasks.size()) - 1; i >= 0; i--)
                if ((p.done & (1 << i)) && !(p.daily & (1 << i))) agenda::erase(p,i);
            agenda::firstTask=0;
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
            notify(zenMode ? tr(L"Режим дзен включён", L"Zen mode on") : tr(L"Режим дзен выключен", L"Zen mode off"));
            break;
        case A_FOCUS_AUTOPAUSE:
            p.focusAutoPause = !p.focusAutoPause;
            break;
        case A_DOCK_TOP:
            p.dockTop=!dockAbove();
            recovery::rescue=false;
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
        case A_SWITCH_KBD:
            switchKeyboardLayout();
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
            if (musicEditor.onDesktop) cancelMusicEditor();
            if (kind == FACE) p.tape = 0;
            p.mode = (p.mode + (id == A_VISNEXT ? 1 : 10)) % 11;
            layout = true;
            break;
        case A_FULL:
            if (musicEditor.onDesktop) cancelMusicEditor();
            beginShow(1, kind == ISLAND || (kind == STUDIO && (page == 0 || page == 1)));
            return;
        case A_MUSIC_EDIT:
            openMusicEditor(p.mode);
            if (!testing && mainWnd && (!IsWindowVisible(mainWnd) || IsIconic(mainWnd))) showStudio(4);
            return;
        case A_MUSIC_CENTER:
            if (!musicEditor.open) return;
            musicEditor.draft.posX = 5000;
            musicEditor.draft.posY = 5000;
            if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
            InvalidateRect(mainWnd, nullptr, FALSE);
            return;
        case A_MUSIC_RESET:
            if (!musicEditor.open) return;
            musicEditor.draft = MusicPlacement{};
            if (p.effect == 5 && p.mode == musicEditor.mode) refreshDesktopMusicOverlay();
            InvalidateRect(mainWnd, nullptr, FALSE);
            return;
        case A_MUSIC_CANCEL:
            cancelMusicEditor();
            return;
        case A_MUSIC_DONE:
            commitMusicEditor();
            return;
        case A_MUSIC_DESK_MOVE: {
            if (!musicEditor.open) return;
            if (!deskOn() || !wallRenderActive() || !p.overlays || paused ||
                p.effect != 5 || p.mode != musicEditor.mode) {
                notify(tr(L"Сначала примените сцену на рабочий стол",
                          L"Apply the scene to the desktop first"), 4500);
                return;
            }
            if (musicEditor.draft.isFullSize()) {
                notify(tr(L"Уменьши размер, чтобы переместить", L"Reduce size to move"), 2600);
                return;
            }
            musicDrag::start();
            return;
        }
        case A_MUSIC_WALL:
            if (musicEditor.onDesktop) cancelMusicEditor();
            if (!activateMusicOverlay(p.mode)) return;
            layout = true;
            notify(tr(L"Визуализатор включён на рабочем столе", L"Visualizer applied to desktop"));
            break;
        case A_SCREENSHOT: {
            Surface s(1920, 1080);
            {
                C c(s.bitmap.get(), 1, nullptr, bgSidebar, SHOW);
                visual(c, p.mode, 0, 0, 1920, 1080, phase(), !p.audio);
            }
            auto path = choose(true);
            if (!path.empty()) savePNG(s.bitmap.get(), path);
            return;
        }
        case A_STARTLINK:
            linked = startLink(true);
            return;
        case A_EARLY:
        case A_AUTO: {
            using loginStart::Mode;
            Mode want=id==A_AUTO ? (autoStart ? Mode::none : Mode::normal) :
                      (loginStart::mode==Mode::early ? Mode::normal : Mode::early);
            if(loginStart::mode==Mode::anotherCopy) {
                wstring prev = loginStart::otherCopyTarget();
                wstring q = tr(L"Автозапуск сейчас привязан к другой копии TetoDesk",
                               L"Startup is currently registered to another copy of TetoDesk");
                if (!prev.empty()) q += L":\n" + prev;
                q += tr(L"\n\nПеренести автозапуск на эту версию?",
                        L"\n\nSwitch startup to this version?");
                if (!confirm(q)) {
                    autoStart = loginStart::refresh();
                } else if (!loginStart::change(want, true)) {
                    notify(tr(L"Windows не разрешила смену режима. Проверьте автозапуск.",
                              L"Windows could not change the mode. Check startup settings."));
                } else {
                    notify(tr(L"Автозапуск перенесён на текущую версию",
                              L"Startup switched to this version"));
                }
            } else if(!loginStart::change(want))
                notify(tr(L"Windows не разрешила смену режима. Проверьте автозапуск.",L"Windows could not change the mode. Check startup settings."));
            else notify(want==Mode::none ? tr(L"Автозапуск отключён", L"Startup disabled") : tr(L"Автозапуск включён", L"Startup enabled"));
            dirty=false;
            break;
        }
        case A_SPLASH:
            p.splash = !p.splash;
            if (!autoStart && p.splash) notify(tr(L"Для приветствия включите автозапуск", L"Enable startup for the welcome screen"));
            break;
        case A_WELCOME:
            beginShow(2);
            return;
        case A_REBOOT_PREVIEW:
            beginShow(3);
            return;
        case A_REBOOT:
            if (confirm(tr(L"Сохраните открытые документы. После заставки Windows начнёт перезагрузку.\n\n"
                        L"Перезапустить компьютер через 10 секунд?", L"Save your work. Windows will restart after the countdown.\n\nRestart this computer in 10 seconds?")))
                beginShow(4);
            return;
        case A_LOCK: {
            if (choice == CUSTOM_BG && isVideoFile(p.custom)) {
                notify(tr(L"Для экрана блокировки выберите статичное изображение", L"Choose a still image for the lock screen"));
                return;
            }
            if (!confirm(tr(L"Поставить «", L"Set “") + themeName(choice) +
                         tr(L"» на экран блокировки Windows? Вернуть прежний фон можно в настройках Windows.", L"” as the Windows lock screen? Restore your previous image in Windows Settings.")))
                return;
            wstring file = choice < BUILTIN_BG ? folder + L"\\" + files[choice] : p.custom;
            if (choice < BUILTIN_BG && !writeData(file, resource(choice + 101))) {
                notify(tr(L"Не удалось сохранить обои", L"Could not save wallpaper"));
                return;
            }
            lockAsync(file);
            notify(tr(L"Применяю изображение…", L"Applying image…"));
            return;
        }
        case A_LOCK_SETTINGS:
            run(L"ms-settings:lockscreen");
            return;
        case A_WE_PAUSE:
        case A_WE_PLAY:
            notify(!wpePath.empty() && run(wpePath, id == A_WE_PAUSE ? L"-control pause" : L"-control play")
                       ? tr(L"Команда передана Wallpaper Engine", L"Sent to Wallpaper Engine")
                       : tr(L"Не удалось связаться с Wallpaper Engine", L"Could not reach Wallpaper Engine"));
            return;
        case A_ECO:
            p.eco = !p.eco;
            break;
        case A_UPDATE_AUTO:
            p.updateCheck = !p.updateCheck;
            if (!p.updateCheck) updater::engine.hidePopup();
            notify(p.updateCheck ? tr(L"Автопроверка обновлений включена", L"Automatic update checks enabled")
                                 : tr(L"Оповещения об обновлениях отключены", L"Update notifications disabled"));
            break;
        case A_UPDATE_CHECK:
            updater::engine.checkAsync(true);
            notify(tr(L"Проверка обновлений на GitHub…", L"Checking GitHub for updates…"));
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
            notify(tr(L"Оповещения об обновлениях отключены (включить можно в Настройках)", L"Notifications off. Enable them in Settings."));
            break;
        case A_UPDATE_WEB: {
            wstring url = updater::REPO_WEB_URL;
            {
                std::lock_guard<std::mutex> g(updater::engine.lock);
                if (!updater::engine.latest.htmlUrl.empty()) url = updater::engine.latest.htmlUrl;
            }
            updater::engine.hidePopup();
            run(updater::sanitizeHtmlUrl(url));
            return;
        }
        case A_FPS:
            p.fps = nextFps(p.fps);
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
            if (!confirm(tr(L"Сбросить виджеты, оформление и ярлыки дока? Задачи, город и автозапуск сохранятся.", L"Reset widgets, appearance and dock shortcuts? Tasks, city and startup settings will be kept.")))
                return;
            {
                if (musicEditor.open) cancelMusicEditor();
                Pref q;
                q.tasks = p.tasks;
                q.done = p.done; q.daily=p.daily; q.taskDay=p.taskDay;
                q.city = p.city;
                q.splash = p.splash;
                q.language=p.language;
                q.display=p.display;
                q.light=p.light;
                q.custom=p.custom;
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
