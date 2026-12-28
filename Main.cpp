#include "Events.hpp"
#ifdef TETO_TEST
#include "Tests.hpp"
#endif

static LONG WINAPI crashReport(EXCEPTION_POINTERS *ep) {
    if (!testing && ep && ep->ExceptionRecord) {
        wchar_t msg[384]{};
        swprintf(msg, 384,
                 tr(L"Не удалось запустить Teto Desk (код исключения 0x%08lX по адресу 0x%p).\n\n"
                 L"Убедитесь, что используется 64-битная Windows 10/11 и актуальные драйверы видеокарты.", L"Could not start TetoDesk (exception 0x%08lX at 0x%p).\n\nUse 64-bit Windows 10 or 11 and an up-to-date graphics driver."),
                 ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
        MessageBoxW(nullptr, msg, L"Teto Desk", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR args, int) {
    inst = hi;
    epoch = now();
    bool login = wstring(args) == L"--login";
#ifdef TETO_TEST
    testing = true;
    if (wstring(args) == L"--dock-fixture") return fixtureMain();
#else
    SetUnhandledExceptionFilter(crashReport);
#endif
    HANDLE one =
        CreateMutexW(nullptr, FALSE, testing ? L"Local\\TetoDesk.Test.1" : L"Local\\TetoDesk.Studio.1");
    if (one && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!testing && !login) PostMessageW(FindWindowW(mainClass, nullptr), wmOpen, wstring(args)==L"--safe", 0);
        CloseHandle(one);
        return testing ? 6 : 0;
    }
    auto hr = OleInitialize(nullptr);
    ULONG_PTR token;
    GdiplusStartupInput cfg;
    if (GdiplusStartup(&token, &cfg, nullptr) != Ok) {
        if (!testing)
            MessageBoxW(nullptr, tr(L"Не удалось инициализировать GDI+ (компонент Windows).", L"GDI+ initialization failed."), L"Teto Desk",
                        MB_OK | MB_ICONERROR);
        return 2;
    }
    wchar_t path[2048]{};
    GetModuleFileNameW(nullptr, path, 2048);
    exe = path;
    if (!testing) {
        SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path);
        folder = wstring(path) + L"\\TetoDesk";
        CreateDirectoryW(folder.c_str(), nullptr);
        ini = folder + L"\\studio.ini";
        if (!PathFileExistsW(ini.c_str())) {
            BYTE bom[] = {0xff, 0xfe};
            writeData(ini, {bom, 2});
            defaults();
            settings(true);
        }
        recovery::begin(wstring(args)==L"--safe");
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
    if (wstring(args) == L"--offline" || wstring(args)==L"--probe-panels") {
        int result = wstring(args)==L"--probe-panels"?panelProbe():offlineTests();
        videoMgr.shutdown();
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
    code = tests(args);
#else
    if (login && p.splash && !recovery::safe) beginShow(2);
    if (!login || recovery::safe) showStudio();
    updateDesk();
    loginStart::initMs = now()-epoch;
    nextCheck = 0;
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
#endif
    cleanup();
    GdiplusShutdown(token);
    if (SUCCEEDED(hr)) OleUninitialize();
    if (one) CloseHandle(one);
    return code;
}
