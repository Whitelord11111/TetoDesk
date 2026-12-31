#include "Events.hpp"
#include "DiagnosticUpload.hpp"
#ifdef TETO_TEST
#include "Tests.hpp"
#endif

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

static LONG WINAPI crashReport(EXCEPTION_POINTERS *ep) {
    if (!testing && ep && ep->ExceptionRecord) {
#ifdef TETO_DIAGNOSTIC
        diagnostics::exception(ep->ExceptionRecord->ExceptionCode);
#endif
        wchar_t msg[384]{};
        swprintf(msg, 384,
                 tr(L"Не удалось запустить Teto Desk (код исключения 0x%08lX по адресу 0x%p).\n\n"
                 L"Убедитесь, что используется 64-битная Windows 10/11 и актуальные драйверы видеокарты.", L"Could not start TetoDesk (exception 0x%08lX at 0x%p).\n\nUse 64-bit Windows 10 or 11 and an up-to-date graphics driver."),
                 ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
        MessageBoxW(nullptr, msg, L"Teto Desk", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static vector<wstring> parseCliArgs(LPCWSTR raw) {
    vector<wstring> out;
    if (!raw || !*raw) return out;
    int argc = 0;
    wstring full = wstring(L"TetoDesk ") + raw;
    if (LPWSTR *argv = CommandLineToArgvW(full.c_str(), &argc)) {
        for (int i = 1; i < argc; ++i)
            if (argv[i] && argv[i][0]) out.emplace_back(argv[i]);
        LocalFree(argv);
    }
    return out;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR args, int) {
    if (HMODULE k32 = GetModuleHandleW(L"kernel32.dll")) {
        using SetDefaultDllDirsFn = BOOL(WINAPI *)(DWORD);
        if (auto fn = reinterpret_cast<SetDefaultDllDirsFn>(
                GetProcAddress(k32, "SetDefaultDllDirectories")))
            fn(LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    inst = hi;
    epoch = now();
    const vector<wstring> cliArgs = parseCliArgs(args);
    auto hasArg = [&](const wchar_t *flag) {
        for (const auto &a : cliArgs)
            if (_wcsicmp(a.c_str(), flag) == 0) return true;
        return false;
    };
    bool login = hasArg(L"--login");
    bool safeFlag = hasArg(L"--safe");
#ifdef TETO_TEST
    testing = true;
    if (hasArg(L"--dock-fixture")) return fixtureMain();
#else
    SetUnhandledExceptionFilter(crashReport);
#endif
    HANDLE one =
        CreateMutexW(nullptr, FALSE, testing ? L"Local\\TetoDesk.Test.1" : L"Local\\TetoDesk.Studio.1");
    if (one && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!testing && !login) {
            HWND existing = nullptr;
            for (int attempt = 0; attempt < 20; ++attempt) {
                existing = FindWindowW(mainClass, nullptr);
                if (existing) break;
                Sleep(50);
            }
            if (existing) PostMessageW(existing, wmOpen, safeFlag ? 1 : 0, 0);
        }
        CloseHandle(one);
        return testing ? 6 : 0;
    }
    wchar_t exeBuf[2048]{};
    DWORD exeLen = GetModuleFileNameW(nullptr, exeBuf, 2048);
    if (exeLen > 0 && exeLen < 2048) exe.assign(exeBuf, exeLen);
#ifdef TETO_DIAGNOSTIC
    bool diagnose = !testing || hasArg(L"--diagnostics-smoke");
    if (diagnose && !diagnostics::start(exe) && !testing)
        MessageBoxW(nullptr, L"Не удалось запустить диагностический журнал.", L"TetoDesk Diagnostics", MB_ICONWARNING | MB_OK);
#endif
    auto hr = OleInitialize(nullptr);
    ULONG_PTR token;
    GdiplusStartupInput cfg;
    if (GdiplusStartup(&token, &cfg, nullptr) != Ok) {
        if (!testing)
            MessageBoxW(nullptr, tr(L"Не удалось инициализировать GDI+ (компонент Windows).", L"GDI+ initialization failed."), L"Teto Desk",
                        MB_OK | MB_ICONERROR);
        if (SUCCEEDED(hr)) OleUninitialize();
#ifdef TETO_DIAGNOSTIC
        diagnostics::finish(2);
#endif
        if (one) CloseHandle(one);
        return 2;
    }
    if (!testing) {
        diagnostics::Scope trace(diagnostics::Phase::Preferences);
        wchar_t appData[MAX_PATH]{};
        wstring baseDir;
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData)) && appData[0]) {
            baseDir = appData;
        } else {
            wchar_t tmpBuf[MAX_PATH]{};
            DWORD tmpLen = GetTempPathW(MAX_PATH, tmpBuf);
            if (tmpLen > 0 && tmpLen < MAX_PATH) {
                baseDir.assign(tmpBuf, tmpLen);
                while (!baseDir.empty() && (baseDir.back() == L'\\' || baseDir.back() == L'/'))
                    baseDir.pop_back();
            } else {
                size_t sl = exe.find_last_of(L"\\/");
                if (sl != wstring::npos) baseDir = exe.substr(0, sl);
            }
        }
        folder = baseDir.empty() ? L"TetoDesk" : (baseDir + L"\\TetoDesk");
        CreateDirectoryW(folder.c_str(), nullptr);
        ini = folder + L"\\studio.ini";
        if (!PathFileExistsW(ini.c_str())) {
            BYTE bom[] = {0xff, 0xfe};
            writeData(ini, {bom, 2});
            defaults();
            settings(true);
        }
        recovery::begin(safeFlag);
        settings(false);
        if(!wallLib::open(folder+L"\\wallpapers.v1.txt"))
            notify(tr(L"Не удалось прочитать библиотеку обоев", L"Could not read the wallpaper library"));
        agenda::loadMonth(today());
        if(agenda::newDay(p,agenda::dateKey(today())))settings(true);
        choice = p.bg;
        weather=Weather{};
        foreName=tr(L"Рабочий стол",L"Desktop");
        loginStart::fromLogin = login;
    } else
        defaults();
#ifdef TETO_TEST
    if (hasArg(L"--offline") || hasArg(L"--probe-panels")) {
        int result = hasArg(L"--probe-panels") ? panelProbe() : offlineTests();
        videoMgr.shutdown();
        mainBuf.reset();
        stageBuf.reset();
        fxBuf.reset();
        stageArt.reset();
        musicEditor.scratch.reset();
        for (int k = 0; k < NWIN; ++k) tiles[k].s.reset();
        wallLib::thumbs.clear();
        pins.clear();
        openApps.clear();
        dockOverflow.clear();
        leavingIcons.clear();
        systray::items.clear();
        cover.reset();
        purge();
        GdiplusShutdown(token);
        if (SUCCEEDED(hr)) OleUninitialize();
        if (one) CloseHandle(one);
        return result;
    }
#endif
    getPins();
    load.read();
    startMain();
    int code = 0;
#ifdef TETO_TEST
    wstring testMode = cliArgs.empty() ? wstring{} : cliArgs[0];
#ifdef TETO_DIAGNOSTIC
    if (testMode == L"--diagnostics-smoke") {
        // Exercise the real Studio window probe while deliberately blocking this
        // UI thread. The production diagnostic binary does not accept this argument.
        MSG msg{};
        auto pump = [&](DWORD ms) {
            Ticks end = GetTickCount64() + ms;
            while (GetTickCount64() < end) {
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                Sleep(10);
            }
        };
        pump(1000);
        {
            diagnostics::Scope trace(diagnostics::Phase::SmokeTest);
            Sleep(6500);
        }
        pump(1500);
    } else
#endif
    code = tests(testMode);
#else
#ifdef TETO_DIAGNOSTIC
    diagnostics::config(recovery::safe, p.bg, p.effect, p.eco != 0, sw, sh, displays::fps(), winBuild());
#ifdef TETO_DIAGNOSTIC_REPORT_URL
    if (!hasArg(L"--no-report-upload")) diagnosticUpload::start();
#endif
#endif
    if (login && p.splash && !recovery::safe) beginShow(2);
    if (!login || recovery::safe) showStudio();
    updateDesk();
    loginStart::initMs = now()-epoch;
    nextCheck = 0;
    MSG msg{};
    bool quit = false;
    while (!quit) {
        diagnostics::setPhase(diagnostics::Phase::MessageLoop);
        DWORD count = frameClock.period ? 1 : 0;
        DWORD result = MsgWaitForMultipleObjectsEx(count, count ? &frameClock.handle : nullptr,
                                                   INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_FAILED) {
            if (!count) { code = 1; break; }
            frameClock.failed = true;
            setTimerRate(16);
        } else if (count && result == WAIT_OBJECT_0) {
            if (!frameClock.arm()) setTimerRate(16);
            if (!closing && mainWnd) SendMessageW(mainWnd, WM_TIMER, 1, 0);
        }
        for (int drained = 0; drained < 64 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++drained) {
            if (msg.message == WM_QUIT) {
                quit = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
#endif
    diagnostics::setPhase(diagnostics::Phase::Shutdown);
    cleanup();
    GdiplusShutdown(token);
    if (SUCCEEDED(hr)) OleUninitialize();
#ifdef TETO_DIAGNOSTIC
    diagnostics::finish(code);
#ifdef TETO_DIAGNOSTIC_REPORT_URL
    diagnosticUpload::finish();
#endif
#endif
    if (one) CloseHandle(one);
    return code;
}
