#pragma once
// Built-in GitHub Releases updater: async version check, sleek Teto HUD popup,
// 1-click "Download & Restart", and permanent "Do Not Disturb" mute.

#include <wincrypt.h>

namespace updater {

constexpr const wchar_t *REPO_API_HOST = L"api.github.com";
constexpr const wchar_t *REPO_API_PATH = L"/repos/Whitelord11111/TetoDesk/releases/latest";
constexpr const wchar_t *REPO_WEB_URL = L"https://github.com/Whitelord11111/TetoDesk/releases/latest";
constexpr const wchar_t *REPO_HTML_PREFIX = L"/Whitelord11111/TetoDesk/";

enum class Stage { Idle, Checking, Available, Downloading, Installing, UpToDate, Error };

struct ReleaseInfo {
    wstring version;      // normalized e.g. L"2.3.2" or L"2.4.1-rc9"
    wstring tag;          // e.g. L"v2.3.2" or L"v2.4.1-rc9"
    wstring htmlUrl;      // validated release web page
    wstring downloadUrl;  // validated direct TetoDesk.exe asset URL
    wstring checksumUrl;  // validated SHA256SUMS.txt asset URL (optional)
    bool hasChecksumAsset = false;
    wstring notes;        // brief first-line summary
    uint64_t expectedSize = 0;
};

inline bool isAllowedDownloadHost(const wstring &host) {
    static const wchar_t *kHosts[] = {
        L"github.com",
        L"objects.githubusercontent.com",
        L"release-assets.githubusercontent.com",
        L"github-releases.githubusercontent.com"
    };
    for (const wchar_t *allowed : kHosts) {
        if (_wcsicmp(host.c_str(), allowed) == 0) return true;
    }
    return false;
}

inline bool crackHttpsUrl(const wstring &url, wstring &hostOut, INTERNET_PORT &portOut,
                          wstring &pathOut, wstring &extraOut) {
    hostOut.clear();
    pathOut.clear();
    extraOut.clear();
    portOut = 0;
    if (url.empty() || url.size() > 4096) return false;
    for (wchar_t ch : url) {
        if (ch < 0x20 || ch == 0x7f) return false;
    }
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{}, user[64]{}, pass[64]{}, path[2048]{}, extra[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = DWORD(std::size(host));
    uc.lpszUserName = user;
    uc.dwUserNameLength = DWORD(std::size(user));
    uc.lpszPassword = pass;
    uc.dwPasswordLength = DWORD(std::size(pass));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = DWORD(std::size(path));
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = DWORD(std::size(extra));
    if (!WinHttpCrackUrl(url.c_str(), DWORD(url.size()), 0, &uc)) return false;
    if (uc.nScheme != INTERNET_SCHEME_HTTPS) return false;
    if (!host[0] || user[0] || pass[0]) return false;
    if (uc.nPort != INTERNET_DEFAULT_HTTPS_PORT) return false;
    if (path[0] != L'/') return false;
    hostOut = host;
    portOut = uc.nPort;
    pathOut = path;
    extraOut = extra;
    return true;
}

inline bool isValidDownloadUrl(const wstring &url) {
    wstring host, path, extra;
    INTERNET_PORT port = 0;
    return crackHttpsUrl(url, host, port, path, extra) && isAllowedDownloadHost(host);
}

inline bool isValidHtmlUrl(const wstring &url) {
    wstring host, path, extra;
    INTERNET_PORT port = 0;
    if (!crackHttpsUrl(url, host, port, path, extra)) return false;
    if (_wcsicmp(host.c_str(), L"github.com") != 0) return false;
    size_t prefLen = wcslen(REPO_HTML_PREFIX);
    if (path.size() < prefLen || _wcsnicmp(path.c_str(), REPO_HTML_PREFIX, prefLen) != 0) return false;
    if (path.find(L"..") != wstring::npos || path.find(L'\\') != wstring::npos) return false;
    return true;
}

inline wstring sanitizeHtmlUrl(const wstring &url) {
    return isValidHtmlUrl(url) ? url : wstring(REPO_WEB_URL);
}

inline wstring updaterExeDir() {
    size_t pos = exe.find_last_of(L"\\/");
    return pos == wstring::npos ? wstring{} : exe.substr(0, pos);
}

inline bool isExeDirWritable() {
    wstring dir = updaterExeDir();
    if (dir.empty()) return false;
    wstring probe = dir + L"\\.tetodesk_write_test_" + fmt(L"%lu", GetCurrentProcessId()) + L".tmp";
    HANDLE hf = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    CloseHandle(hf);
    return true;
}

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
    while (i < raw.size() && (raw[i] == L' ' || raw[i] == L'\t' || raw[i] == L'v' || raw[i] == L'V')) ++i;
    if (i >= raw.size() || raw[i] < L'0' || raw[i] > L'9') return {};
    size_t j = i;
    while (j < raw.size() &&
           ((raw[j] >= L'0' && raw[j] <= L'9') || (raw[j] >= L'a' && raw[j] <= L'z') ||
            (raw[j] >= L'A' && raw[j] <= L'Z') || raw[j] == L'.' || raw[j] == L'-')) {
        ++j;
    }
    while (j > i && (raw[j - 1] == L'.' || raw[j - 1] == L'-')) --j;
    return raw.substr(i, j - i);
}

inline wstring extractPrerelease(const wstring &raw) {
    size_t i = 0;
    while (i < raw.size() && (raw[i] == L' ' || raw[i] == L'\t' || raw[i] == L'v' || raw[i] == L'V')) ++i;
    size_t end = raw.find(L'+', i);
    if (end == wstring::npos) end = raw.size();
    while (end > i && (raw[end - 1] == L' ' || raw[end - 1] == L'\t')) --end;
    size_t dash = raw.find(L'-', i);
    if (dash == wstring::npos || dash + 1 >= end) return {};
    return raw.substr(dash + 1, end - dash - 1);
}

inline int comparePrereleaseIdent(const wstring &a, const wstring &b) {
    auto isAllDigits = [](const wstring &s) {
        if (s.empty()) return false;
        for (wchar_t ch : s)
            if (ch < L'0' || ch > L'9') return false;
        return true;
    };
    bool aNum = isAllDigits(a), bNum = isAllDigits(b);
    if (aNum && bNum) {
        uint64_t va = _wcstoui64(a.c_str(), nullptr, 10);
        uint64_t vb = _wcstoui64(b.c_str(), nullptr, 10);
        return va < vb ? -1 : (va > vb ? 1 : 0);
    }
    if (aNum != bNum) return aNum ? -1 : 1; // SemVer: numeric < alphanumeric
    size_t ia = 0, ib = 0;
    while (ia < a.size() && ib < b.size()) {
        bool da = a[ia] >= L'0' && a[ia] <= L'9';
        bool db = b[ib] >= L'0' && b[ib] <= L'9';
        if (da && db) {
            uint64_t va = 0, vb = 0;
            while (ia < a.size() && a[ia] >= L'0' && a[ia] <= L'9')
                va = min<uint64_t>(999999999ull, va * 10 + uint64_t(a[ia++] - L'0'));
            while (ib < b.size() && b[ib] >= L'0' && b[ib] <= L'9')
                vb = min<uint64_t>(999999999ull, vb * 10 + uint64_t(b[ib++] - L'0'));
            if (va != vb) return va < vb ? -1 : 1;
        } else {
            wchar_t ca = towlower(a[ia++]);
            wchar_t cb = towlower(b[ib++]);
            if (ca != cb) return ca < cb ? -1 : 1;
        }
    }
    if (ia < a.size()) return 1;
    if (ib < b.size()) return -1;
    return 0;
}

inline int comparePrerelease(const wstring &a, const wstring &b) {
    if (a.empty() && b.empty()) return 0;
    if (a.empty()) return 1;  // stable > prerelease
    if (b.empty()) return -1; // prerelease < stable
    size_t pa = 0, pb = 0;
    while (pa < a.size() && pb < b.size()) {
        size_t da = a.find(L'.', pa);
        size_t db = b.find(L'.', pb);
        wstring ia = a.substr(pa, da == wstring::npos ? wstring::npos : da - pa);
        wstring ib = b.substr(pb, db == wstring::npos ? wstring::npos : db - pb);
        int cmp = comparePrereleaseIdent(ia, ib);
        if (cmp != 0) return cmp;
        pa = (da == wstring::npos) ? a.size() : da + 1;
        pb = (db == wstring::npos) ? b.size() : db + 1;
    }
    if (pa < a.size()) return 1;
    if (pb < b.size()) return -1;
    return 0;
}

inline bool isNewerVersion(const wstring &candidate, const wstring &current) {
    auto a = parseSemver(candidate);
    auto b = parseSemver(current);
    if (a[0] != b[0]) return a[0] > b[0];
    if (a[1] != b[1]) return a[1] > b[1];
    if (a[2] != b[2]) return a[2] > b[2];
    return comparePrerelease(extractPrerelease(candidate), extractPrerelease(current)) > 0;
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
    out.htmlUrl = html.empty() ? wstring(REPO_WEB_URL) : sanitizeHtmlUrl(utf16(html));
    out.notes = summarizeNotes(body);

    // Find TetoDesk.exe and SHA256SUMS.txt inside "assets" array (order-independent)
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
                if (extractJsonString(json, "browser_download_url", dl, cur, segEnd)) {
                    wstring wdl = utf16(dl);
                    if (isValidDownloadUrl(wdl)) {
                        out.downloadUrl = std::move(wdl);
                        out.expectedSize = extractJsonUint(json, "size", cur, segEnd);
                    }
                }
            } else if (_stricmp(assetName.c_str(), "SHA256SUMS.txt") == 0) {
                out.hasChecksumAsset = true;
                string sumDl;
                if (extractJsonString(json, "browser_download_url", sumDl, cur, segEnd)) {
                    wstring wsum = utf16(sumDl);
                    if (isValidDownloadUrl(wsum)) out.checksumUrl = std::move(wsum);
                }
            }
            if (!out.downloadUrl.empty() && out.hasChecksumAsset) break;
            cur += 6;
        }
    }
    return true;
}

inline bool extractSha256ForAsset(const string &sumsText, const string &targetName, string &hexOut) {
    hexOut.clear();
    size_t i = 0;
    if (sumsText.size() >= 3 && (unsigned char)sumsText[0] == 0xEF &&
        (unsigned char)sumsText[1] == 0xBB && (unsigned char)sumsText[2] == 0xBF) {
        i = 3;
    }
    auto isHex = [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    };
    while (i < sumsText.size()) {
        size_t nl = sumsText.find('\n', i);
        string line = sumsText.substr(i, nl == string::npos ? string::npos : nl - i);
        i = (nl == string::npos) ? sumsText.size() : nl + 1;
        size_t a = 0, b = line.size();
        while (a < b && (unsigned char)line[a] <= ' ') ++a;
        while (b > a && (unsigned char)line[b - 1] <= ' ') --b;
        if (b - a < 66 || line[a] == '#') continue;
        bool validHex = true;
        for (size_t k = 0; k < 64; ++k) {
            if (!isHex(line[a + k])) { validHex = false; break; }
        }
        if (!validHex || (line[a + 64] != ' ' && line[a + 64] != '\t')) continue;
        size_t p = a + 64;
        while (p < b && (line[p] == ' ' || line[p] == '\t')) ++p;
        if (p < b && line[p] == '*') ++p;
        if (p >= b) continue;
        string fname = line.substr(p, b - p);
        size_t slash = fname.find_last_of("/\\");
        if (slash != string::npos) fname.erase(0, slash + 1);
        if (_stricmp(fname.c_str(), targetName.c_str()) == 0) {
            hexOut.resize(64);
            for (size_t k = 0; k < 64; ++k) {
                char c = line[a + k];
                hexOut[k] = (c >= 'A' && c <= 'F') ? char(c - 'A' + 'a') : c;
            }
            return true;
        }
    }
    return false;
}

inline bool computeFileSha256(HANDLE hf, string &hexOut) {
    hexOut.clear();
    LARGE_INTEGER zero{};
    if (!SetFilePointerEx(hf, zero, nullptr, FILE_BEGIN)) return false;
    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;
    if (!CryptAcquireContextW(&hProv, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        return false;
    bool ok = false;
    if (CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash)) {
        vector<BYTE> buf(65536);
        ok = true;
        for (;;) {
            DWORD rd = 0;
            if (!ReadFile(hf, buf.data(), DWORD(buf.size()), &rd, nullptr)) {
                ok = false;
                break;
            }
            if (rd == 0) break;
            if (!CryptHashData(hHash, buf.data(), rd, 0)) {
                ok = false;
                break;
            }
        }
        if (ok) {
            BYTE digest[32]{};
            DWORD dLen = sizeof(digest);
            if (CryptGetHashParam(hHash, HP_HASHVAL, digest, &dLen, 0) && dLen == 32) {
                static const char kHex[] = "0123456789abcdef";
                hexOut.resize(64);
                for (int i = 0; i < 32; ++i) {
                    hexOut[size_t(i) * 2] = kHex[digest[i] >> 4];
                    hexOut[size_t(i) * 2 + 1] = kHex[digest[i] & 0x0f];
                }
            } else {
                ok = false;
            }
        }
        CryptDestroyHash(hHash);
    }
    CryptReleaseContext(hProv, 0);
    return ok;
}

inline bool validatePeExecutable(const wstring &path, uint64_t expectedSize,
                                 const string &expectedSha256 = {}) {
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
            if (peOff < 64 || peOff > 4096 || LL(peOff) + 24 > sz.QuadPart) {
                ok = false;
            } else {
                LARGE_INTEGER pos{};
                pos.QuadPart = peOff;
                BYTE hdr[24]{};
                if (!SetFilePointerEx(hf, pos, nullptr, FILE_BEGIN) ||
                    !ReadFile(hf, hdr, sizeof(hdr), &rd, nullptr) || rd != sizeof(hdr) ||
                    hdr[0] != 'P' || hdr[1] != 'E' || hdr[2] != 0 || hdr[3] != 0) {
                    ok = false;
                } else {
                    WORD machine = 0;
                    memcpy(&machine, hdr + 4, 2);
                    if (machine != IMAGE_FILE_MACHINE_AMD64) ok = false;
                }
            }
        }
    }
    if (ok && !expectedSha256.empty()) {
        string actualSha;
        if (expectedSha256.size() != 64 || !computeFileSha256(hf, actualSha) ||
            _stricmp(actualSha.c_str(), expectedSha256.c_str()) != 0) {
            ok = false;
        }
    }
    CloseHandle(hf);
    return ok;
}

inline bool launchSelfUpdater(const wstring &stagedExe) {
    if (stagedExe.empty() || exe.empty() || folder.empty() || !isExeDirWritable()) return false;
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
        "} else {\r\n"
        "    Remove-Item -LiteralPath $NewExe -Force -ErrorAction SilentlyContinue\r\n"
        "    if (Test-Path -LiteralPath $TargetExe) { Start-Process -FilePath $TargetExe }\r\n"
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

    // Only the worker accesses its synchronous WinHTTP handles. Destroy signals
    // cancellation and joins after any in-flight call finishes.
    HANDLE worker = nullptr;
    HINTERNET activeSes = nullptr;
    HINTERNET activeCon = nullptr;
    HINTERNET activeReq = nullptr;

    // Custom Teto HUD Popup (TetoDesk.Update.1) — never uses WDA_EXCLUDEFROMCAPTURE.
    HWND hwnd = nullptr;
    bool visible = false;
    int px = 0, py = 0, pw = 376, ph = 148;
    float z = 1.f;
    Surface surf;
    Buttons btns;

    void closeActiveHttp() {
        if (activeReq) WinHttpCloseHandle(std::exchange(activeReq, nullptr));
        if (activeCon) WinHttpCloseHandle(std::exchange(activeCon, nullptr));
        if (activeSes) WinHttpCloseHandle(std::exchange(activeSes, nullptr));
    }

    bool openHttpRequest(const wchar_t *host, INTERNET_PORT port, const wchar_t *target,
                         int resolveMs, int connectMs, int sendMs, int recvMs, HINTERNET &reqOut) {
        reqOut = nullptr;
        if (cancel.load()) return false;
        wstring agent = wstring(L"TetoDesk/") + APP_VERSION;
        activeSes = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!activeSes) return false;
        DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        if (!WinHttpSetTimeouts(activeSes, resolveMs, connectMs, sendMs, recvMs) ||
            !WinHttpSetOption(activeSes, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect))) {
            closeActiveHttp();
            return false;
        }
        activeCon = WinHttpConnect(activeSes, host, port ? port : INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!activeCon || cancel.load()) {
            closeActiveHttp();
            return false;
        }
        activeReq = WinHttpOpenRequest(activeCon, L"GET", target, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (!activeReq || cancel.load()) {
            closeActiveHttp();
            return false;
        }
        reqOut = activeReq;
        return true;
    }

    static bool verifyFinalDownloadUrl(HINTERNET req) {
        DWORD sz = 0;
        WinHttpQueryOption(req, WINHTTP_OPTION_URL, nullptr, &sz);
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || sz < sizeof(wchar_t) || sz > 8192)
            return false;
        wstring finalUrl(sz / sizeof(wchar_t), L'\0');
        if (!WinHttpQueryOption(req, WINHTTP_OPTION_URL, finalUrl.data(), &sz)) return false;
        while (!finalUrl.empty() && finalUrl.back() == L'\0') finalUrl.pop_back();
        return isValidDownloadUrl(finalUrl);
    }

    string fetchGithubLatestJson() {
        string text;
        HINTERNET req = nullptr;
        if (!openHttpRequest(REPO_API_HOST, INTERNET_DEFAULT_HTTPS_PORT, REPO_API_PATH,
                                   5000, 5000, 6000, 8000, req))
            return {};
        const wchar_t *hdr = L"Accept: application/vnd.github+json\r\n";
        if (WinHttpSendRequest(req, hdr, DWORD(-1), nullptr, 0, 0, 0) && !cancel.load() &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD status = 0, n = sizeof(status);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                &status, &n, nullptr);
            if (status == 200) {
                char buf[4096];
                bool readOk = true;
                while (!cancel.load()) {
                    DWORD got = 0;
                    if (!WinHttpReadData(req, buf, sizeof(buf), &got)) {
                        readOk = false;
                        break;
                    }
                    if (got == 0) break;
                    if (text.size() + got > 262144) {
                        readOk = false;
                        break;
                    }
                    text.append(buf, got);
                }
                if (!readOk) text.clear();
            }
        }
        closeActiveHttp();
        return cancel.load() ? string{} : text;
    }

    bool fetchAllowedHttpsText(const wstring &url, string &out, size_t maxBytes) {
        out.clear();
        wstring host, path, extra;
        INTERNET_PORT port = 0;
        if (!crackHttpsUrl(url, host, port, path, extra) || !isAllowedDownloadHost(host)) return false;
        wstring target = path + extra;
        HINTERNET req = nullptr;
        if (!openHttpRequest(host.c_str(), port, target.c_str(), 6000, 8000, 10000, 15000, req))
            return false;
        bool ok = false;
        if (WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) && !cancel.load() &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD status = 0, stSz = sizeof(status);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                &status, &stSz, nullptr);
            if (status == 200 && verifyFinalDownloadUrl(req)) {
                char buf[4096];
                ok = true;
                while (!cancel.load()) {
                    DWORD n = 0;
                    if (!WinHttpReadData(req, buf, sizeof(buf), &n)) {
                        ok = false;
                        break;
                    }
                    if (n == 0) break;
                    if (out.size() + n > maxBytes) {
                        ok = false;
                        break;
                    }
                    out.append(buf, n);
                }
                if (cancel.load()) ok = false;
            }
        }
        closeActiveHttp();
        if (!ok) out.clear();
        return ok;
    }

    void reapFinishedWorker() {
        HANDLE old = nullptr;
        {
            std::lock_guard<std::mutex> g(lock);
            old = std::exchange(worker, nullptr);
        }
        if (old) {
            WaitForSingleObject(old, INFINITE);
            CloseHandle(old);
        }
    }

    void checkAsync(bool manual) {
        if (testing || cancel.load() || busy.exchange(true)) return;
        reapFinishedWorker();
        {
            std::lock_guard<std::mutex> g(lock);
            if (cancel.load()) {
                busy = false;
                return;
            }
            stage = Stage::Checking;
            manualTrigger = manual;
            errorText.clear();
            worker = CreateThread(
                nullptr, 0,
                [](void *ctx) -> DWORD {
                    auto &self = *static_cast<Engine *>(ctx);
                    string raw = self.fetchGithubLatestJson();
                    ReleaseInfo info;
                    bool ok = !self.cancel.load() && !raw.empty() && parseReleaseJson(raw, info);
                    {
                        std::lock_guard<std::mutex> g(self.lock);
                        if (!self.cancel.load()) {
                            if (!ok) {
                                self.stage = Stage::Error;
                                self.errorText = tr(L"Нет связи с GitHub", L"Cannot reach GitHub");
                            } else if (isNewerVersion(info.tag, APP_VERSION)) {
                                self.latest = std::move(info);
                                self.stage = Stage::Available;
                            } else {
                                self.stage = Stage::UpToDate;
                            }
                        }
                    }
                    self.busy = false;
                    if (!self.cancel.load() && !closing && mainWnd) PostMessageW(mainWnd, wmUpdate, 0, 0);
                    return 0;
                },
                this, 0, nullptr);
            if (!worker) {
                stage = Stage::Error;
                errorText = tr(L"Не удалось запустить проверку обновлений", L"Could not start update check");
                busy = false;
                return;
            }
        }
        if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
    }

    void downloadAndInstallAsync() {
        if (testing || cancel.load() || busy.exchange(true)) return;
        ReleaseInfo info;
        {
            std::lock_guard<std::mutex> g(lock);
            info = latest;
            if (info.downloadUrl.empty() || !isValidDownloadUrl(info.downloadUrl)) {
                busy = false;
                run(sanitizeHtmlUrl(info.htmlUrl));
                return;
            }
        }
        if (!isExeDirWritable()) {
            wstring roMsg = tr(L"Папка программы защищена от записи — скачайте обновление вручную с GitHub",
                               L"Install folder is read-only — download the update manually from GitHub");
            {
                std::lock_guard<std::mutex> g(lock);
                stage = Stage::Error;
                errorText = roMsg;
            }
            busy = false;
            notify(roMsg, 6000);
            run(sanitizeHtmlUrl(info.htmlUrl));
            if (visible) paint();
            if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
            return;
        }
        reapFinishedWorker();
        dlDone = 0;
        dlTotal = info.expectedSize;
        {
            std::lock_guard<std::mutex> g(lock);
            if (cancel.load()) {
                busy = false;
                return;
            }
            stage = Stage::Downloading;
            errorText.clear();
            worker = CreateThread(
                nullptr, 0,
                [](void *ctx) -> DWORD {
                    auto &self = *static_cast<Engine *>(ctx);
                    ReleaseInfo info;
                    {
                        std::lock_guard<std::mutex> g(self.lock);
                        info = self.latest;
                    }
                    bool ok = false;
                    wstring err = tr(L"Не удалось скачать обновление", L"Could not download update");
                    wstring dest = exe + L".update";

                    // If release publishes SHA256SUMS.txt, fetch and parse the checksum first.
                    string expectedSha256;
                    bool checksumReady = true;
                    if (info.hasChecksumAsset) {
                        string sumsText;
                        if (info.checksumUrl.empty() ||
                            !self.fetchAllowedHttpsText(info.checksumUrl, sumsText, 65536) ||
                            !extractSha256ForAsset(sumsText, "TetoDesk.exe", expectedSha256)) {
                            checksumReady = false;
                            err = tr(L"Не удалось проверить контрольную сумму обновления",
                                     L"Could not verify update checksum");
                        }
                    }

                    wstring host, path, extra;
                    INTERNET_PORT port = 0;
                    if (checksumReady && !self.cancel.load() &&
                        crackHttpsUrl(info.downloadUrl, host, port, path, extra) &&
                        isAllowedDownloadHost(host)) {
                        HANDLE hf = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                                FILE_ATTRIBUTE_NORMAL, nullptr);
                        if (hf != INVALID_HANDLE_VALUE) {
                            wstring target = path + extra;
                            HINTERNET req = nullptr;
                            if (self.openHttpRequest(host.c_str(), port, target.c_str(),
                                                           8000, 10000, 15000, 30000, req)) {
                                if (WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) &&
                                    WinHttpReceiveResponse(req, nullptr)) {
                                    DWORD status = 0, stSz = sizeof(status);
                                    WinHttpQueryHeaders(
                                        req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                        nullptr, &status, &stSz, nullptr);
                                    if (status == 200 && verifyFinalDownloadUrl(req)) {
                                        wchar_t clBuf[64]{};
                                        DWORD clSz = sizeof(clBuf);
                                        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, nullptr,
                                                                clBuf, &clSz, nullptr) && clBuf[0]) {
                                            uint64_t cl = _wcstoui64(clBuf, nullptr, 10);
                                            if (cl > 0) self.dlTotal = cl;
                                        }
                                        vector<BYTE> chunk(65536);
                                        uint64_t writtenTotal = 0;
                                        Ticks lastPost = 0;
                                        bool ioOk = true;
                                        while (!self.cancel.load()) {
                                            DWORD rd = 0;
                                            if (!WinHttpReadData(req, chunk.data(), DWORD(chunk.size()), &rd)) {
                                                ioOk = false;
                                                break;
                                            }
                                            if (rd == 0) break;
                                            DWORD wrBytes = 0;
                                            if (!WriteFile(hf, chunk.data(), rd, &wrBytes, nullptr) ||
                                                wrBytes != rd) {
                                                ioOk = false;
                                                break;
                                            }
                                            writtenTotal += wrBytes;
                                            self.dlDone = writtenTotal;
                                            Ticks n = now();
                                            if (n >= lastPost + 110 && !closing && mainWnd) {
                                                lastPost = n;
                                                PostMessageW(mainWnd, wmUpdate, 1, 0);
                                            }
                                        }
                                        ok = ioOk && !self.cancel.load() && writtenTotal >= 4 * 1024 * 1024;
                                    }
                                }
                                self.closeActiveHttp();
                            }
                            CloseHandle(hf);
                            if (ok && !validatePeExecutable(dest, info.expectedSize, expectedSha256)) {
                                ok = false;
                                err = expectedSha256.empty()
                                          ? tr(L"Файл обновления повреждён", L"Corrupt update file")
                                          : tr(L"Ошибка проверки SHA-256 обновления",
                                               L"Update SHA-256 verification failed");
                            }
                            if (!ok) DeleteFileW(dest.c_str());
                        } else {
                            err = tr(L"Нет прав на запись в папку программы",
                                     L"No permission to write to the install folder");
                        }
                    }

                    {
                        std::lock_guard<std::mutex> g(self.lock);
                        if (self.cancel.load()) {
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
                    if (!self.cancel.load() && !closing && mainWnd) PostMessageW(mainWnd, wmUpdate, 2, ok ? 1 : 0);
                    return 0;
                },
                this, 0, nullptr);
            if (!worker) {
                stage = Stage::Error;
                errorText = tr(L"Не удалось запустить загрузку обновления", L"Could not start update download");
                busy = false;
                return;
            }
        }
        if (visible) paint();
        if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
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
                wstring staged, htmlUrl;
                {
                    std::lock_guard<std::mutex> g(lock);
                    staged = stagedPath;
                    htmlUrl = latest.htmlUrl;
                }
                if (visible) paint();
                if (launchSelfUpdater(staged)) {
                    PostMessageW(mainWnd, WM_APP + 88, 0, 0);
                } else {
                    if (!staged.empty()) DeleteFileW(staged.c_str());
                    bool ro = !isExeDirWritable();
                    wstring msg = ro ? tr(L"Папка программы защищена от записи — скачайте обновление вручную с GitHub",
                                          L"Install folder is read-only — download the update manually from GitHub")
                                     : tr(L"Не удалось запустить установщик обновления", L"Could not start the updater");
                    {
                        std::lock_guard<std::mutex> g(lock);
                        stage = Stage::Error;
                        errorText = msg;
                    }
                    if (visible) paint();
                    notify(msg, 6000);
                    if (ro) run(sanitizeHtmlUrl(htmlUrl));
                }
            } else {
                if (visible) paint();
                if (IsWindowVisible(mainWnd)) InvalidateRect(mainWnd, nullptr, FALSE);
            }
        }
    }

    void destroy() {
        HANDLE th = nullptr;
        {
            std::lock_guard<std::mutex> g(lock);
            cancel = true;
            th = std::exchange(worker, nullptr);
        }
        if (th) {
            WaitForSingleObject(th, INFINITE);
            CloseHandle(th);
        }
        hidePopup();
        if (hwnd && IsWindow(hwnd)) DestroyWindow(hwnd);
        hwnd = nullptr;
    }
};

inline Engine engine;

} // namespace updater
