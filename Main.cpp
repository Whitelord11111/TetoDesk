#include "Events.hpp"
#ifdef TETO_TEST
#include "Tests.hpp"
#endif
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR args, int) {
    inst = hi;
    epoch = now();
    bool login = wstring(args) == L"--login";
#ifdef TETO_TEST
    testing = true;
    if (wstring(args) == L"--dock-fixture") return fixtureMain();
#endif
    HANDLE one =
        CreateMutexW(nullptr, FALSE, testing ? L"Local\\TetoDesk.Test.1" : L"Local\\TetoDesk.Studio.1");
    if (one && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!testing && !login) PostMessageW(FindWindowW(mainClass, nullptr), wmOpen, 0, 0);
        CloseHandle(one);
        return testing ? 6 : 0;
    }
    auto hr = OleInitialize(nullptr);
    ULONG_PTR token;
    GdiplusStartupInput cfg;
    if (GdiplusStartup(&token, &cfg, nullptr) != Ok) return 2;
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
        settings(false);
        choice = p.bg;
        autoStart = startup();
    } else
        defaults();
    getPins();
    load.read();
    startMain();
    int code = 0;
#ifdef TETO_TEST
    code = tests(args);
#else
    if (login && p.splash) beginShow(2);
    if (!login) showStudio();
    updateDesk();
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
