#pragma once
// Optional Spotify adapter. All credentials, JSON objects and WinHTTP requests
// belong to the network worker. The UI only gets status text and verified IDs.
#include <wincrypt.h>
#include <dpapi.h>

namespace spotify {
bool source(const wstring &id) {
    auto s = normalized(id);
    return s == L"spotify.exe" || s == L"spotify" ||
           s == L"spotifyab.spotifymusic_zpdnekdrzrea0!spotify";
}
void wipe(wstring &s) {
    if (!s.empty()) SecureZeroMemory(s.data(), s.size() * sizeof(wchar_t));
    s.clear();
}
bool validClient(const wstring &s) {
    return s.size() == 32 && s.find_first_not_of(L"0123456789abcdefABCDEF") == wstring::npos;
}
bool tokenText(const wstring &s) {
    return !s.empty() && s.size() <= 8192 &&
           std::all_of(s.begin(), s.end(), [](wchar_t c) { return c > 32 && c < 127; });
}

wstring protect(const wstring &plain) {
    if (!tokenText(plain)) return {};
    DATA_BLOB input{DWORD(plain.size() * sizeof(wchar_t)), (BYTE *)plain.data()}, output{};
    if (!CryptProtectData(&input, L"Teto Desk Spotify", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &output)) return {};
    wstring result;
    const wchar_t *hex = L"0123456789abcdef";
    result.reserve(output.cbData * 2);
    for (DWORD i = 0; i < output.cbData; ++i) {
        result += hex[output.pbData[i] >> 4];
        result += hex[output.pbData[i] & 15];
    }
    LocalFree(output.pbData);
    return result;
}
wstring unprotect(const wstring &hex) {
    if (hex.empty() || hex.size() > 65536 || hex.size() % 2) return {};
    vector<BYTE> blob(hex.size() / 2);
    DWORD n = DWORD(blob.size());
    if (!CryptStringToBinaryW(hex.data(), DWORD(hex.size()), CRYPT_STRING_HEXRAW,
                              blob.data(), &n, nullptr, nullptr)) return {};
    DATA_BLOB input{n, blob.data()}, output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &output)) return {};
    wstring result;
    if (output.cbData % 2 == 0)
        result.assign((const wchar_t *)output.pbData, output.cbData / sizeof(wchar_t));
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    if (!tokenText(result)) wipe(result);
    return result;
}

struct Config {
    wstring path, client, refresh, access;
    Ticks expires = 0;
    bool legacy = false;
    void reset() {
        wipe(refresh);
        wipe(access);
        client.clear();
        expires = 0;
        legacy = false;
    }
    ~Config() { reset(); }
    bool enabled() const { return validClient(client) && tokenText(refresh); }
    bool load(const wstring &file) {
        reset();
        path = file;
        string raw;
        if (!music::readFile(file, raw)) return false;
        if (raw.empty()) return true;
        auto s = utf16(raw);
        if (s.find(L"[Spotify]") != 0) return false;
        auto get = [&](const wstring &key) -> wstring {
            auto pos = s.find(L"\n" + key + L"=");
            if (pos == wstring::npos) return {};
            pos += key.size() + 2;
            return s.substr(pos, s.find_first_of(L"\r\n", pos) - pos);
        };
        client = get(L"client_id");
        refresh = unprotect(get(L"refresh_token_dpapi"));
        legacy = get(L"legacy_tracks") == L"1";
        return enabled();
    }
    bool save(const wstring &id, const wstring &token) {
        auto protectedToken = protect(token);
        if (!validClient(id) || protectedToken.empty()) return false;
        auto ini = L"[Spotify]\r\nclient_id=" + id + L"\r\nrefresh_token_dpapi=" +
                   protectedToken + L"\r\nlegacy_tracks=" + (legacy ? L"1" : L"0") + L"\r\n";
        if (!music::atomicWrite(path, utf8(ini))) return false;
        client = id;
        wipe(refresh);
        refresh = token;
        wipe(access);
        expires = 0;
        return true;
    }
} config;

struct Internet {
    HINTERNET value = nullptr;
    ~Internet() { if (value) WinHttpCloseHandle(value); }
};
struct Reply {
    DWORD code = 0;
    string body;
    bool ok() const { return code >= 200 && code < 300; }
};

Reply http(const wstring &method, const wstring &path, const wstring &bearer, const string &body) {
#ifdef TETO_TEST
    return {}; // No account traffic from QA, even with a real desktop session.
#else
    if (music::shuttingDown) return {};
    bool refresh = path == L"/api/token";
    wstring ua = wstring(L"TetoDesk/") + APP_VERSION;
    Internet session{WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 2500, 3000, 3000, 3500)) return {};
    Internet host{WinHttpConnect(session.value, refresh ? L"accounts.spotify.com" : L"api.spotify.com",
                                 INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!host.value) return {};
    Internet request{WinHttpOpenRequest(host.value, method.c_str(), path.c_str(), nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    if (!request.value || !WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE,
                                            &disable, sizeof(disable))) return {};
    wstring headers = refresh ? L"Content-Type: application/x-www-form-urlencoded\r\n"
                              : L"Authorization: Bearer " + bearer + L"\r\n";
    bool sent = WinHttpSendRequest(request.value, headers.c_str(), DWORD(headers.size()),
                                   body.empty() ? nullptr : (void *)body.data(),
                                   DWORD(body.size()), DWORD(body.size()), 0);
    wipe(headers);
    if (!sent || music::shuttingDown || !WinHttpReceiveResponse(request.value, nullptr)) return {};
    Reply r;
    DWORD bytes = sizeof(r.code);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &r.code, &bytes, nullptr)) return {};
    if (!r.ok()) return r;
    char buffer[8192];
    Ticks deadline = now() + 5500;
    while (!music::shuttingDown && now() < deadline) {
        DWORD got = 0;
        if (!WinHttpReadData(request.value, buffer, sizeof(buffer), &got)) return {};
        if (!got) return r;
        if (r.body.size() + got > 1024 * 1024) return {};
        r.body.append(buffer, got);
    }
    return {};
#endif
}

rt::Obj json(const string &bytes) {
    if (bytes.empty() || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
                                                int(bytes.size()), nullptr, 0)) return {};
    auto f = rt::factory(L"Windows.Data.Json.JsonObject", L"{2289f159-54de-45d8-abcc-22603fa066a0}");
    rt::Hstr s(utf16(bytes));
    return rt::get(f, 6, s.h);
}
rt::Obj field(const rt::Obj &parent, const wchar_t *key) {
    rt::Hstr name(key);
    return rt::get(parent, 6, name.h); // IJsonObject.GetNamedValue
}
wstring text(const rt::Obj &parent, const wchar_t *key) {
    return rt::str(field(parent, key), 8, 8193);
}
double number(const rt::Obj &parent, const wchar_t *key) {
    return rt::val<double>(field(parent, key), 9, -1.);
}
string formEncode(const wstring &s) {
    string out;
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : utf8(s)) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            c == '.' || c == '-' || c == '_' || c == '~') out += c;
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

using Transport = Reply (*)(const wstring &, const wstring &, const wstring &, const string &);
bool authorize(Config &cfg, Transport request) {
    if (!cfg.enabled()) return false;
    if (cfg.expires > now() && !cfg.access.empty()) return true;
    string body = "grant_type=refresh_token&client_id=" + utf8(cfg.client) +
                  "&refresh_token=" + formEncode(cfg.refresh);
    auto r = request(L"POST", L"/api/token", {}, body);
    SecureZeroMemory(body.data(), body.size());
    if (!r.ok()) return false;
    auto root = json(r.body);
    SecureZeroMemory(r.body.data(), r.body.size());
    auto access = text(root, L"access_token");
    auto rotated = text(root, L"refresh_token");
    if (!tokenText(access)) return false;
    if (!rotated.empty() && rotated != cfg.refresh && !cfg.save(cfg.client, rotated)) {
        wipe(rotated);
        wipe(access);
        return false;
    }
    wipe(rotated);
    wipe(cfg.access);
    cfg.access = std::move(access);
    cfg.expires = now() + Ticks(clamp(number(root, L"expires_in") - 60., 0., 3600.) * 1000.);
    return true;
}

// Read only the track object. Album/artist IDs in the same payload must never
// become library targets. Missing metadata cannot prove a match without an ID.
wstring match(const TrackSnapshot &s, const string &body) {
    if (!source(s.sourceAumid) || !s || s.artist.empty()) return {};
    auto root = json(body);
    if (text(root, L"currently_playing_type") != L"track") return {};
    auto item = rt::get(field(root, L"item"), 12);
    auto id = text(item, L"id");
    if (text(item, L"type") != L"track" || !spotifyId(id) || text(item, L"uri") != L"spotify:track:" + id ||
        rt::val<BYTE>(field(item, L"is_local"), 10, 1) ||
        (!s.trackId.empty() && s.trackId != id)) return {};
    auto artists = rt::get(field(item, L"artists"), 11);
    wstring artist;
    for (unsigned i = 0; i < 32; ++i) {
        auto obj = rt::get(artists, 6, i);
        if (!obj) break;
        auto name = text(obj, L"name");
        if (name.empty()) return {};
        if (i) artist += L", ";
        artist += name;
    }
    if (trackKey(artist, text(item, L"name")) != s.key) return {};
    double duration = number(item, L"duration_ms") / 1000.;
    if (s.duration <= 0 || duration <= 0 || fabs(duration - s.duration) > 1.5) return {};
    return id;
}

bool stillPlaying(const TrackSnapshot &s) {
    auto manager = rt::manager(), current = rt::get(manager, 6);
    if (!current || rt::str(current, 6) != s.sourceAumid) return false;
    auto prop = rt::result(rt::get(current, 7));
    auto timeline = rt::get(current, 8);
    Playing live;
    live.connected = true;
    live.duration = (rt::val<LL>(timeline, 7) - double(rt::val<LL>(timeline, 6))) / 1.e7;
    readTrack(current, prop, live);
    return live.duration > 0 && sameTrack(s, live) && rt::str(rt::get(manager, 6), 6) == s.sourceAumid;
}
struct SyncResult {
    wstring message, id;
};
SyncResult sync(const TrackSnapshot &s, bool liked, Config &cfg, Transport request,
                const std::function<bool()> &valid, const std::function<bool()> &live) {
    const SyncResult stale{tr(L"Трек сменился · только локально", L"Track changed · local only")};
    if (!source(s.sourceAumid) || !s) return {tr(L"Другой плеер · только локально", L"Another player · local only")};
    if (!valid()) return stale;
    if (!authorize(cfg, request)) return {tr(L"Нет доступа к Spotify · только локально", L"Spotify unavailable · local only")};
    auto failure = [&](DWORD code) -> SyncResult {
        if (code == 401) cfg.expires = 0;
        if (code == 429) return {tr(L"Лимит Spotify · только локально", L"Spotify rate limit · local only")};
        return {code ? fmt(tr(L"Spotify HTTP %lu · только локально", L"Spotify HTTP %lu · local only"), code)
                     : tr(L"Spotify недоступен · только локально", L"Spotify unavailable · local only")};
    };
    bool refreshed = false;
    auto authorizedRequest = [&](const wstring &method, const wstring &path, bool write = false) {
        Reply reply = request(method, path, cfg.access, {});
        if (reply.code != 401 || refreshed || !valid()) return reply;
        refreshed = true;
        cfg.expires = 0;
        if (!authorize(cfg, request) || !valid() || (write && !live()) || !valid()) return reply;
        return request(method, path, cfg.access, {});
    };
    wstring confirmed = s.trackId;
    // GSMTC usually supplies no Spotify ID. Resolve by full metadata, then
    // independently re-read the ID immediately before the explicit URI write.
    int checks = confirmed.empty() ? 2 : 1;
    for (int i = 0; i < checks; ++i) {
        if (!valid()) return stale;
        auto r = authorizedRequest(L"GET", L"/v1/me/player/currently-playing");
        if (!r.ok()) return failure(r.code);
        auto id = match(s, r.body);
        if (id.empty() || (!confirmed.empty() && confirmed != id))
            return {tr(L"Spotify не подтвердил трек · только локально", L"Track unconfirmed · local only")};
        confirmed = id;
    }
    if (!valid() || !live() || !valid()) return stale;
    auto path = cfg.legacy ? L"/v1/me/tracks?ids=" + confirmed
                           : L"/v1/me/library?uris=spotify%3Atrack%3A" + confirmed;
    auto r = authorizedRequest(liked ? L"PUT" : L"DELETE", path, true);
    if (!r.ok()) return failure(r.code);
    return {liked ? tr(L"Сохранено в Spotify", L"Saved to Spotify") : tr(L"Удалено из Spotify", L"Removed from Spotify"), confirmed};
}
} // namespace spotify
