#pragma once

#if defined(TETO_DIAGNOSTIC_REPORT_URL) && !defined(TETO_DIAGNOSTIC)
#error Diagnostic report upload requires a diagnostic build
#endif

// Included after the desktop code, only for diagnostic packages with a receiver.
#if defined(TETO_DIAGNOSTIC) && defined(TETO_DIAGNOSTIC_REPORT_URL)
namespace diagnosticUpload {
constexpr DWORD maxReportBytes = 64 * 1024;
inline HANDLE wake = nullptr, thread = nullptr;
inline std::atomic<bool> stopping{false};
inline wstring url, host, target, pendingPath;
inline INTERNET_PORT port = 0;
inline std::mutex pendingLock;
inline unsigned generation = 0;

inline bool parseTarget(const wstring &address) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUserNameLength = parts.dwPasswordLength = DWORD(-1);
    parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
    if (address.empty() || address.size() > 2000 ||
        !WinHttpCrackUrl(address.c_str(), DWORD(address.size()), ICU_REJECT_USERPWD, &parts) ||
        parts.nScheme != INTERNET_SCHEME_HTTPS || !parts.dwHostNameLength ||
        parts.dwUserNameLength || parts.dwPasswordLength || !parts.dwUrlPathLength || parts.dwExtraInfoLength)
        return false;
    url = address;
    host.assign(parts.lpszHostName, parts.dwHostNameLength);
    target.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
    port = parts.nPort;
    return target.front() == L'/';
}

inline bool readBounded(const wstring &path, string &bytes, DWORD limit) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    DWORD size = GetFileSize(file, nullptr), count = 0;
    bool ok = size > 0 && size <= limit && GetFileInformationByHandle(file, &info) &&
              !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && info.nFileSizeHigh == 0;
    if (ok) {
        bytes.resize(size);
        ok = ReadFile(file, bytes.data(), size, &count, nullptr) && count == size;
    }
    CloseHandle(file);
    return ok;
}

inline void queue(const wstring &reportPath) {
    std::lock_guard<std::mutex> guard(pendingLock);
    string bytes;
    if (readBounded(reportPath, bytes, maxReportBytes) &&
        music::atomicWrite(pendingPath, utf8(url) + "\n" + bytes)) {
        ++generation;
        SetEvent(wake);
    }
}

inline bool upload(const string &bytes) {
    struct HttpHandle {
        HINTERNET value;
        ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
    };
    HttpHandle session{WinHttpOpen(L"TetoDesk-Diagnostics/2.4.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 2500, 2500, 2500, 3000) || stopping) return false;
    HttpHandle connection{WinHttpConnect(session.value, host.c_str(), port, 0)};
    if (!connection.value || stopping) return false;
    HttpHandle request{WinHttpOpenRequest(connection.value, L"POST", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    DWORD features = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!request.value || !WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE,
                                             &features, sizeof(features)) || stopping) return false;
    wstring headers = L"Content-Type: text/plain; charset=utf-8\r\n"
                      L"Authorization: Bearer " TETO_DIAGNOSTIC_REPORT_TOKEN L"\r\n";
    DWORD size = DWORD(bytes.size());
    if (!WinHttpSendRequest(request.value, headers.c_str(), DWORD(headers.size()),
                            const_cast<char *>(bytes.data()), size, size, 0) || stopping ||
        !WinHttpReceiveResponse(request.value, nullptr)) return false;
    DWORD status = 0, length = sizeof(status);
    return WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                               WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX) &&
           status >= 200 && status < 300;
}

inline DWORD WINAPI work(void *) {
    DWORD interval = INFINITE;
    const string prefix = utf8(url) + "\n";
    while (!stopping) {
        DWORD result = WaitForSingleObject(wake, interval);
        if (stopping || (result != WAIT_OBJECT_0 && result != WAIT_TIMEOUT)) break;
        string pending;
        unsigned revision;
        {
            std::lock_guard<std::mutex> guard(pendingLock);
            revision = generation;
            if (!readBounded(pendingPath, pending, maxReportBytes + 4096) ||
                pending.compare(0, prefix.size(), prefix) != 0 || pending.size() <= prefix.size()) {
                interval = INFINITE;
                continue;
            }
        }
        pending.erase(0, prefix.size());
        if (!upload(pending)) {
            interval = 60000;
            continue;
        }
        {
            std::lock_guard<std::mutex> guard(pendingLock);
            if (revision == generation) DeleteFileW(pendingPath.c_str());
        }
        interval = INFINITE;
    }
    return 0;
}

inline void start() {
    if (diagnostics::reportPath.empty() || folder.empty() || !parseTarget(TETO_DIAGNOSTIC_REPORT_URL)) return;
    wstring prefs = folder + L"\\diagnostics-upload.ini";
    wchar_t saved[2048]{};
    GetPrivateProfileStringW(L"Upload", L"Endpoint", L"", saved, 2048, prefs.c_str());
    int choice = url == saved ? GetPrivateProfileIntW(L"Upload", L"Allowed", 0, prefs.c_str()) : 0;
    if (choice == 0) {
        auto prompt = wstring(tr(L"Отправлять технические отчёты о зависаниях TetoDesk на сервер поддержки?\n\n",
                                 L"Send TetoDesk hang reports to the support server?\n\n")) + url +
            tr(L"\n\nОтправляется только отчёт с временем, этапом работы, версией и показателями памяти. "
               L"При отказе отчёт останется у вас.",
               L"\n\nThe upload contains only the report with timing, the current operation, version and memory statistics. "
               L"If you decline, reports stay on this PC.");
        choice = MessageBoxW(mainWnd, prompt.c_str(), L"TetoDesk Diagnostics",
                             MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES ? 1 : 2;
        if (WritePrivateProfileStringW(L"Upload", L"Allowed", L"0", prefs.c_str()) &&
            WritePrivateProfileStringW(L"Upload", L"Endpoint", url.c_str(), prefs.c_str()))
            WritePrivateProfileStringW(L"Upload", L"Allowed", choice == 1 ? L"1" : L"2", prefs.c_str());
    }
    if (choice != 1) return;
    pendingPath = folder + L"\\diagnostics-pending.txt";
    wake = CreateEventW(nullptr, FALSE, TRUE, nullptr);
    if (!wake) return;
    thread = CreateThread(nullptr, 0, work, nullptr, 0, nullptr);
    if (thread) diagnostics::onHang.store(queue);
    else {
        CloseHandle(wake);
        wake = nullptr;
    }
}

// Call after stopping the watchdog. The sync request owns its own handles.
inline void finish() {
    if (!thread) return;
    stopping = true;
    SetEvent(wake);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    CloseHandle(wake);
}
}
#endif
