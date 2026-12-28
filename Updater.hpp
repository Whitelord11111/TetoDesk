#pragma once
// Built-in GitHub Releases updater: async version check, sleek Teto HUD popup,
// 1-click "Download & Restart", and permanent "Do Not Disturb" mute.

namespace updater {

constexpr const wchar_t *REPO_API_HOST = L"api.github.com";
constexpr const wchar_t *REPO_API_PATH = L"/repos/Whitelord11111/TetoDesk/releases/latest";
constexpr const wchar_t *REPO_WEB_URL = L"https://github.com/Whitelord11111/TetoDesk/releases/latest";

enum class Stage { Idle, Checking, Available, Downloading, Installing, UpToDate, Error };

struct ReleaseInfo {
    wstring version;      // normalized e.g. L"2.3.2"
    wstring tag;          // e.g. L"v2.3.2"
    wstring htmlUrl;      // release web page
    wstring downloadUrl;  // direct TetoDesk.exe asset URL
    wstring notes;        // brief first-line summary
    uint64_t expectedSize = 0;
};

inline std::array<int, 3> parseSemver(const wstring &raw) {
    std::array<int, 3> v{0, 0, 0};
    size_t i = 0;
    while (i < raw.size() && (raw[i] == L' ' || raw[i] == L'v' || raw[i] == L'V')) ++i;
    for (int part = 0; part < 3 && i < raw.size(); ++part) {
        int val = 0;
        bool any = false;
        while (i < raw.size() && raw[i] >= L'0' && raw[i] <= L'9') {
            val = min(999999, val * 10 + int(raw[i] - L'0'));
            any = true;
            ++i;
        }
        if (!any) break;
        v[part] = val;
        if (i < raw.size() && raw[i] == L'.') ++i;
        else break;
    }
    return v;
}

inline wstring normalizeVersion(const wstring &raw) {
    size_t i = 0;
    while (i < raw.size() && (raw[i] == L' ' || raw[i] == L'v' || raw[i] == L'V')) ++i;
    size_t j = i;
    while (j < raw.size() && ((raw[j] >= L'0' && raw[j] <= L'9') || raw[j] == L'.')) ++j;
    return raw.substr(i, j - i);
}

inline bool isNewerVersion(const wstring &candidate, const wstring &current) {
    auto a = parseSemver(candidate);
    auto b = parseSemver(current);
    if (a[0] != b[0]) return a[0] > b[0];
    if (a[1] != b[1]) return a[1] > b[1];
    if (a[2] != b[2]) return a[2] > b[2];
    return current.find(L"-preview")!=wstring::npos && candidate.find(L'-')==wstring::npos;
}

inline bool extractJsonString(const string &json, const string &key, string &out, size_t start = 0,
                              size_t limit = string::npos) {
    string pat = "\"" + key + "\"";
    size_t lim = min(limit, json.size());
    size_t pos = json.find(pat, start);
    if (pos == string::npos || pos >= lim) return false;
    pos = json.find(':', pos + pat.size());
    if (pos == string::npos || pos >= lim) return false;
    ++pos;
    while (pos < lim && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= lim || json[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < lim) {
        char ch = json[pos++];
        if (ch == '"') return true;
        if (ch == '\\' && pos < lim) {
            char esc = json[pos++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u':
                if (pos + 4 <= lim) {
                    unsigned cp = 0;
                    for (int k = 0; k < 4; ++k) {
                        char h = json[pos + k];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= unsigned(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= unsigned(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= unsigned(h - 'A' + 10);
                    }
                    pos += 4;
                    if (cp < 0x80) out.push_back(char(cp));
                    else if (cp < 0x800) {
                        out.push_back(char(0xC0 | (cp >> 6)));
                        out.push_back(char(0x80 | (cp & 0x3F)));
                    } else {
                        out.push_back(char(0xE0 | (cp >> 12)));
                        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
                        out.push_back(char(0x80 | (cp & 0x3F)));
                    }
                }
                break;
            default: out.push_back(esc); break;
            }
        } else {
            out.push_back(ch);
        }
    }
    return false;
}

inline uint64_t extractJsonUint(const string &json, const string &key, size_t start, size_t limit) {
    string pat = "\"" + key + "\"";
    size_t lim = min(limit, json.size());
    size_t pos = json.find(pat, start);
    if (pos == string::npos || pos >= lim) return 0;
    pos = json.find(':', pos + pat.size());
    if (pos == string::npos || pos >= lim) return 0;
    ++pos;
    while (pos < lim && (json[pos] == ' ' || json[pos] == '\t')) ++pos;
    uint64_t v = 0;
    while (pos < lim && json[pos] >= '0' && json[pos] <= '9') {
        v = v * 10 + uint64_t(json[pos++] - '0');
    }
    return v;
}

inline wstring summarizeNotes(const string &bodyUtf8) {
    wstring w = utf16(bodyUtf8);
    wstring line;
    for (size_t i = 0; i < w.size();) {
        size_t e = w.find(L'\n', i);
        wstring raw = w.substr(i, e == wstring::npos ? wstring::npos : e - i);
        i = (e == wstring::npos) ? w.size() : e + 1;
        size_t a = 0, b = raw.size();
        while (a < b && (raw[a] <= L' ' || raw[a] == L'#' || raw[a] == L'-' || raw[a] == L'*' || raw[a] == L'>'))
            ++a;
        while (b > a && raw[b - 1] <= L' ') --b;
        if (b > a) {
            line = raw.substr(a, b - a);
            // Strip markdown bold markers
            wstring clean;
            for (wchar_t ch : line)
                if (ch != L'*' && ch != L'`') clean.push_back(ch);
            if (clean.size() >= 6) {
                if (clean.size() > 68) {
                    clean.resize(67);
                    clean.push_back(L'…');
                }
                return clean;
            }
        }
    }
    return tr(L"Доступны исправления и новые возможности", L"Fixes and new features available");
}

inline bool parseReleaseJson(const string &json, ReleaseInfo &out) {
    out = ReleaseInfo{};
    string tag, html, body;
    if (!extractJsonString(json, "tag_name", tag) || tag.empty()) return false;
    extractJsonString(json, "html_url", html);
    extractJsonString(json, "body", body);
    out.tag = utf16(tag);
    out.version = normalizeVersion(out.tag);
    if (out.version.empty()) return false;
    out.htmlUrl = html.empty() ? REPO_WEB_URL : utf16(html);
    out.notes = summarizeNotes(body);

    // Find TetoDesk.exe inside "assets" array
    size_t assetsPos = json.find("\"assets\"");
    if (assetsPos != string::npos) {
        size_t cur = assetsPos;
        while ((cur = json.find("\"name\"", cur)) != string::npos) {
            string assetName;
            if (!extractJsonString(json, "name", assetName, cur)) break;
            size_t nextName = json.find("\"name\"", cur + 6);
            size_t segEnd = (nextName == string::npos) ? json.size() : nextName;
            if (_stricmp(assetName.c_str(), "TetoDesk.exe") == 0) {
                string dl;
                if (extractJsonString(json, "browser_download_url", dl, cur, segEnd) &&
                    dl.rfind("https://", 0) == 0) {
                    out.downloadUrl = utf16(dl);
                    out.expectedSize = extractJsonUint(json, "size", cur, segEnd);
                    break;
                }
            }
            cur += 6;
        }
    }
    return true;
}

inline bool validatePeExecutable(const wstring &path, uint64_t expectedSize) {
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(hf, &sz) && sz.QuadPart >= 4 * 1024 * 1024;
    if (ok && expectedSize > 0 && uint64_t(sz.QuadPart) != expectedSize) ok = false;
    if (ok) {
        BYTE dos[64]{};
        DWORD rd = 0;
        if (!ReadFile(hf, dos, sizeof(dos), &rd, nullptr) || rd != sizeof(dos) ||
            dos[0] != 'M' || dos[1] != 'Z') {
            ok = false;
        } else {
            DWORD peOff = 0;
            memcpy(&peOff, dos + 60, 4);
            if (peOff < 64 || peOff > 4096 || LL(peOff) + 4 > sz.QuadPart) {
                ok = false;
            } else {
                LARGE_INTEGER pos{};
                pos.QuadPart = peOff;
                BYTE sig[4]{};
                if (!SetFilePointerEx(hf, pos, nullptr, FILE_BEGIN) ||
                    !ReadFile(hf, sig, 4, &rd, nullptr) || rd != 4 ||
                    sig[0] != 'P' || sig[1] != 'E' || sig[2] != 0 || sig[3] != 0)
                    ok = false;
            }
        }
    }
    CloseHandle(hf);
    return ok;
}

inline bool launchSelfUpdater(const wstring &stagedExe) {
    if (stagedExe.empty() || exe.empty() || folder.empty()) return false;
    wstring scriptPath = folder + L"\\apply_update.ps1";
    const string psBody =
        "\xEF\xBB\xBF"
        "param([int]$TargetPid, [string]$TargetExe, [string]$NewExe)\r\n"
        "$deadline = (Get-Date).AddSeconds(20)\r\n"
        "while ((Get-Date) -lt $deadline) {\r\n"
        "    if (-not (Get-Process -Id $TargetPid -ErrorAction SilentlyContinue)) { break }\r\n"
        "    Start-Sleep -Milliseconds 150\r\n"
        "}\r\n"
        "$replaced = $false\r\n"
        "for ($i = 0; $i -lt 24; $i++) {\r\n"
        "    try {\r\n"
        "        Move-Item -LiteralPath $NewExe -Destination $TargetExe -Force -ErrorAction Stop\r\n"
        "        $replaced = $true\r\n"
        "        break\r\n"
        "    } catch {\r\n"
        "        Start-Sleep -Milliseconds 250\r\n"
        "    }\r\n"
        "}\r\n"
        "if ($replaced) {\r\n"
        "    Start-Process -FilePath $TargetExe\r\n"
        "} elseif (Test-Path -LiteralPath $NewExe) {\r\n"
        "    Start-Process -FilePath $NewExe\r\n"
        "}\r\n"
        "Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue\r\n";

    if (!writeData(scriptPath, {(BYTE *)psBody.data(), DWORD(psBody.size())})) return false;

    wchar_t sysDir[MAX_PATH]{};
    if (!GetSystemDirectoryW(sysDir, MAX_PATH)) return false;
    wstring psExe = wstring(sysDir) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    wstring cmdLine = L"\"" + psExe + L"\" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" +
                      scriptPath + L"\" -TargetPid " + fmt(L"%lu", GetCurrentProcessId()) +
                      L" -TargetExe \"" + exe + L"\" -NewExe \"" + stagedExe + L"\"";

    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back(0);
    if (!CreateProcessW(psExe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, folder.c_str(), &si, &pi)) {
        DeleteFileW(scriptPath.c_str());
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

inline string fetchGithubLatestJson() {
    string text;
    wstring ua = wstring(L"TetoDesk/") + APP_VERSION;
    auto h = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                         WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h) return {};
    WinHttpSetTimeouts(h, 5000, 5000, 6000, 8000);
    auto co = WinHttpConnect(h, REPO_API_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (co) {
        auto req = WinHttpOpenRequest(co, L"GET", REPO_API_PATH, nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (req) {
            const wchar_t *hdr = L"Accept: application/vnd.github+json\r\n";
            if (WinHttpSendRequest(req, hdr, DWORD(-1), nullptr, 0, 0, 0) &&
                WinHttpReceiveResponse(req, nullptr)) {
                DWORD status = 0, n = sizeof(status);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                    &status, &n, nullptr);
                if (status == 200) {
                    char buf[4096];
                    while (text.size() < 262144 && WinHttpReadData(req, buf, sizeof(buf), &n) && n)
                        text.append(buf, n);
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(co);
    }
    WinHttpCloseHandle(h);
    return text;
}

struct Engine {
    std::mutex lock;
    Stage stage = Stage::Idle;
    ReleaseInfo latest;
    wstring errorText;
    wstring stagedPath;
    bool manualTrigger = false;
    std::atomic<bool> busy{false};
    std::atomic<bool> cancel{false};
    std::atomic<uint64_t> dlDone{0};
    std::atomic<uint64_t> dlTotal{0};

    // Custom Teto HUD Popup (TetoDesk.Update.1) — never uses WDA_EXCLUDEFROMCAPTURE.
    HWND hwnd = nullptr;
    bool visible = false;
    int px = 0, py = 0, pw = 376, ph = 148;
    float z = 1.f;
    Surface surf;
    Buttons btns;

    void checkAsync(bool manual) {
        if (testing || busy.exchange(true)) return;
        {
            std::lock_guard<std::mutex> g(lock);
            stage = Stage::Checking;
            manualTrigger = manual;
            errorText.clear();
        }
        if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
        HANDLE th = CreateThread(
            nullptr, 0,
            [](void *ctx) -> DWORD {
                auto &self = *static_cast<Engine *>(ctx);
                string raw = fetchGithubLatestJson();
                ReleaseInfo info;
                bool ok = !raw.empty() && parseReleaseJson(raw, info);
                {
                    std::lock_guard<std::mutex> g(self.lock);
                    if (!ok) {
                        self.stage = Stage::Error;
                        self.errorText = tr(L"Нет связи с GitHub", L"Cannot reach GitHub");
                    } else if (isNewerVersion(info.version, APP_VERSION)) {
                        self.latest = std::move(info);
                        self.stage = Stage::Available;
                    } else {
                        self.stage = Stage::UpToDate;
                    }
                }
                self.busy = false;
                if (!self.cancel && mainWnd) PostMessageW(mainWnd, wmUpdate, 0, 0);
                return 0;
            },
            this, 0, nullptr);
        if (th) CloseHandle(th);
        else busy = false;
    }

    void downloadAndInstallAsync() {
        if (testing || busy.exchange(true)) return;
        ReleaseInfo info;
        {
            std::lock_guard<std::mutex> g(lock);
            info = latest;
            if (info.downloadUrl.empty()) {
                busy = false;
                run(info.htmlUrl.empty() ? REPO_WEB_URL : info.htmlUrl);
                return;
            }
            stage = Stage::Downloading;
            errorText.clear();
        }
        dlDone = 0;
        dlTotal = info.expectedSize;
        if (visible) paint();
        if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);

        HANDLE th = CreateThread(
            nullptr, 0,
            [](void *ctx) -> DWORD {
                auto &self = *static_cast<Engine *>(ctx);
                ReleaseInfo info;
                {
                    std::lock_guard<std::mutex> g(self.lock);
                    info = self.latest;
                }
                // Try staging right next to TetoDesk.exe (atomic Move-Item on same volume!);
                // fall back to %LOCALAPPDATA%\TetoDesk if target directory is read-only.
                wstring dest = exe + L".update";
                HANDLE hf = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
                if (hf == INVALID_HANDLE_VALUE) {
                    dest = folder + L"\\TetoDesk.update.exe";
                    hf = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL, nullptr);
                }
                bool ok = false;
                wstring err = tr(L"Не удалось скачать обновление", L"Could not download update");
                if (hf != INVALID_HANDLE_VALUE) {
                    URL_COMPONENTS uc{};
                    uc.dwStructSize = sizeof(uc);
                    wchar_t host[256]{}, urlPath[2048]{};
                    uc.lpszHostName = host;
                    uc.dwHostNameLength = 256;
                    uc.lpszUrlPath = urlPath;
                    uc.dwUrlPathLength = 2048;
                    if (WinHttpCrackUrl(info.downloadUrl.c_str(), 0, 0, &uc) && host[0]) {
                        wstring ua = wstring(L"TetoDesk/") + APP_VERSION;
                        auto h = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
                        if (h) {
                            WinHttpSetTimeouts(h, 8000, 10000, 15000, 30000);
                            DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
                            WinHttpSetOption(h, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
                            auto co = WinHttpConnect(h, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
                            if (co) {
                                auto req = WinHttpOpenRequest(
                                    co, L"GET", urlPath, nullptr, WINHTTP_NO_REFERER,
                                    WINHTTP_DEFAULT_ACCEPT_TYPES,
                                    uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
                                if (req) {
                                    if (WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) &&
                                        WinHttpReceiveResponse(req, nullptr)) {
                                        DWORD status = 0, stSz = sizeof(status);
                                        WinHttpQueryHeaders(
                                            req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                            nullptr, &status, &stSz, nullptr);
                                        if (status == 200) {
                                            wchar_t clBuf[64]{};
                                            DWORD clSz = sizeof(clBuf);
                                            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, nullptr,
                                                                    clBuf, &clSz, nullptr) && clBuf[0]) {
                                                uint64_t cl = _wcstoui64(clBuf, nullptr, 10);
                                                if (cl > 0) self.dlTotal = cl;
                                            }
                                            vector<BYTE> chunk(65536);
                                            DWORD rd = 0;
                                            uint64_t writtenTotal = 0;
                                            Ticks lastPost = 0;
                                            bool ioOk = true;
                                            while (!self.cancel &&
                                                   WinHttpReadData(req, chunk.data(), DWORD(chunk.size()), &rd) &&
                                                   rd > 0) {
                                                DWORD wrBytes = 0;
                                                if (!WriteFile(hf, chunk.data(), rd, &wrBytes, nullptr) ||
                                                    wrBytes != rd) {
                                                    ioOk = false;
                                                    break;
                                                }
                                                writtenTotal += wrBytes;
                                                self.dlDone = writtenTotal;
                                                Ticks n = now();
                                                if (n >= lastPost + 110 && mainWnd) {
                                                    lastPost = n;
                                                    PostMessageW(mainWnd, wmUpdate, 1, 0);
                                                }
                                            }
                                            ok = ioOk && !self.cancel && writtenTotal >= 4 * 1024 * 1024;
                                        }
                                    }
                                    WinHttpCloseHandle(req);
                                }
                                WinHttpCloseHandle(co);
                            }
                            WinHttpCloseHandle(h);
                        }
                    }
                    CloseHandle(hf);
                    if (ok && !validatePeExecutable(dest, info.expectedSize)) {
                        ok = false;
                        err = tr(L"Файл обновления повреждён", L"Corrupt update file");
                    }
                    if (!ok) DeleteFileW(dest.c_str());
                } else {
                    err = tr(L"Нет прав на запись обновления", L"No permission to save update");
                }

                {
                    std::lock_guard<std::mutex> g(self.lock);
                    if (self.cancel) {
                        self.stage = Stage::Available;
                    } else if (ok) {
                        self.stagedPath = dest;
                        self.stage = Stage::Installing;
                    } else {
                        self.stage = Stage::Error;
                        self.errorText = err;
                    }
                }
                self.busy = false;
                if (!self.cancel && mainWnd) PostMessageW(mainWnd, wmUpdate, 2, ok ? 1 : 0);
                return 0;
            },
            this, 0, nullptr);
        if (th) CloseHandle(th);
        else busy = false;
    }

    void ensureWindow() {
        if (hwnd && IsWindow(hwnd)) return;
        hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                               L"TetoDesk.Update.1", L"Teto Desk Update", WS_POPUP,
                               0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
    }

    void showPopup() {
        if (testing || closing) return;
        ensureWindow();
        if (!hwnd) return;
        z = max(0.75f, dpi);
        int W = int(roundf(pw * z)), H = int(roundf(ph * z));
        px = int(area.right) - W - int(roundf(16.f * z));
        py = int(area.bottom) - H - int(roundf(68.f * z));
        px = clamp(px, int(area.left) + 8, max(int(area.left) + 8, int(area.right) - W - 8));
        py = clamp(py, int(area.top) + 44, max(int(area.top) + 44, int(area.bottom) - H - 8));
        visible = true;
        btns = Buttons{};
        SetWindowPos(hwnd, HWND_TOPMOST, px, py, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        paint();
    }

    void hidePopup() {
        if (!visible) return;
        visible = false;
        btns = Buttons{};
        if (hwnd && IsWindow(hwnd)) ShowWindow(hwnd, SW_HIDE);
        surf.reset();
    }

    void paint() {
        if (!visible || !hwnd || !IsWindow(hwnd)) return;
        Stage st;
        ReleaseInfo info;
        wstring err;
        {
            std::lock_guard<std::mutex> g(lock);
            st = stage;
            info = latest;
            err = errorText;
        }
        int W = int(roundf(pw * z)), H = int(roundf(ph * z));
        surf.reset(W, H);
        if (!surf.bitmap) return;
        {
            C c(surf.bitmap.get(), z, &btns, 0, STUDIO);
            float w = float(pw), h = float(ph);
            c.fade(1, 1, w - 2, h - 2, 16, 0xf416171d, 0xf80c0d11, true);
            c.box(1, 1, w - 2, h - 2, 16, 0, 0x32ffffff, 1.f);
            c.hairlineTop(1, 1, w - 2, 16, 0x2cffffff);

            // Header: Teto mark + title + close button
            c.tetoMark(16, 16, 18, ac);
            wstring title = (st == Stage::Downloading)
                                ? tr(L"Скачивание обновления…", L"Downloading update…")
                                : (st == Stage::Installing)
                                      ? tr(L"Перезапуск Teto Desk…", L"Restarting TetoDesk…")
                                      : (st == Stage::Error)
                                            ? tr(L"Ошибка обновления", L"Update error")
                                            : (tr(L"Доступен Teto Desk ", L"TetoDesk available ") + (info.tag.empty() ? info.version : info.tag));
            c.tx(title, 42, 13, w - 82, 24, 14, fg, 1);
            if (st != Stage::Installing) miniBtn(c, A_UPDATE_LATER, w - 24, 25, 0xe8bb, false, 11);

            if (st == Stage::Downloading) {
                uint64_t done = dlDone.load(), tot = dlTotal.load();
                float frac = tot > 0 ? clamp(float(double(done) / double(tot)), 0.f, 1.f) : 0.15f;
                wstring sub = tot > 0 ? fmt(tr(L"%.1f / %.1f МБ  (%d%%)", L"%.1f / %.1f MB  (%d%%)"), done / 1048576.0, tot / 1048576.0,
                                            int(roundf(frac * 100.f)))
                                      : fmt(tr(L"Загружено %.1f МБ…", L"Downloaded %.1f MB…"), done / 1048576.0);
                c.mono(sub, 16, 48, w - 32, 20, 12, muted);
                c.box(16, 76, w - 32, 7, 3.5f, 0x24ffffff);
                c.box(16, 76, max(10.f, (w - 32) * frac), 7, 3.5f, ac);
                c.tx(tr(L"После загрузки приложение автоматически обновится и перезапустится", L"TetoDesk will update and restart after the download"),
                     16, 94, w - 32, 34, 11.5f, dim);
            } else if (st == Stage::Error) {
                c.tx(err.empty() ? tr(L"Не удалось загрузить файл с GitHub", L"Could not download from GitHub") : err, 16, 46, w - 32, 22, 12.5f, muted);
                c.tx(tr(L"Вы можете скачать вручную со страницы релиза", L"Download manually from the release page"), 16, 68, w - 32, 20, 11.5f, dim);
                c.btn(A_UPDATE_WEB, 16, 100, 164, 34, tr(L"Открыть GitHub", L"Open GitHub"), 0xe8a7, 1);
                c.btn(A_UPDATE_LATER, 188, 100, 80, 34, tr(L"Закрыть", L"Close"), 0, 0);
                c.btn(A_UPDATE_MUTE, 276, 100, 84, 34, tr(L"Скрыть", L"Hide"), 0, 0);
            } else {
                c.mono(wstring(L"v") + APP_VERSION + L"  →  v" + info.version, 42, 36, w - 58, 18, 11.5f, ac);
                c.tx(info.notes.empty() ? tr(L"Новая версия готова к установке", L"An update is ready") : info.notes,
                     16, 62, w - 32, 24, 12, muted);
                // 3 crisp actions: Update & Restart | Later | Never bother again
                c.btn(A_UPDATE_NOW, 16, 100, 134, 34, tr(L"Обновить", L"Update"), 0xe896, 1);
                c.btn(A_UPDATE_LATER, 158, 100, 76, 34, tr(L"Позже", L"Later"), 0, 0);
                c.btn(A_UPDATE_MUTE, 242, 100, 118, 34, tr(L"Не беспокоить", L"Do not disturb"), 0, 0);
            }
        }
        surf.present(hwnd, px, py);
    }

    void onMessage(WPARAM wp, LPARAM lp) {
        if (wp == 0) {
            Stage st;
            bool manual = false;
            wstring ver;
            {
                std::lock_guard<std::mutex> g(lock);
                st = stage;
                manual = manualTrigger;
                ver = latest.version;
            }
            if (st == Stage::Available) {
                if (manual || (p.updateCheck && ver != p.skipVersion)) {
                    showPopup();
                }
            } else if (st == Stage::UpToDate && manual) {
                notify(wstring(tr(L"Установлена актуальная версия Teto Desk ", L"TetoDesk is up to date ")) + APP_VERSION);
            } else if (st == Stage::Error && manual) {
                notify(tr(L"Не удалось проверить обновления (нет связи с GitHub)", L"Update check failed. Cannot reach GitHub."));
            }
            if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
        } else if (wp == 1) {
            if (visible) paint();
            if (IsWindowVisible(mainWnd) && page == 6) InvalidateRect(mainWnd, nullptr, FALSE);
        } else if (wp == 2) {
            if (lp == 1) {
                wstring staged;
                {
                    std::lock_guard<std::mutex> g(lock);
                    staged = stagedPath;
                }
                if (visible) paint();
                if (launchSelfUpdater(staged)) {
                    PostMessageW(mainWnd, WM_APP + 88, 0, 0);
                } else {
                    {
                        std::lock_guard<std::mutex> g(lock);
                        stage = Stage::Error;
                        errorText = tr(L"Не удалось запустить установщик обновления", L"Could not start the updater");
                    }
                    if (visible) paint();
                    notify(tr(L"Не удалось запустить перезапуск обновления", L"Could not restart after update"));
                }
            } else {
                if (visible) paint();
                if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
            }
        }
    }

    void destroy() {
        cancel = true;
        hidePopup();
        if (hwnd && IsWindow(hwnd)) DestroyWindow(hwnd);
        hwnd = nullptr;
    }
};

inline Engine engine;

} // namespace updater
