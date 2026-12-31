#pragma once
// Asynchronous Live Synchronized Lyrics Engine (lrclib.net public API, zero API keys).
// Fetches [mm:ss.xx] LRC lyrics on a single background worker thread, caches per track,
// and syncs smoothly to live GSMTC playback position.

#include <mutex>
#include <unordered_map>

namespace lyrics {

struct Line {
    double sec = 0.0;
    wstring text;
};

struct TrackLyrics {
    wstring key;
    bool found = false;
    bool synced = false;
    vector<Line> lines;
};

// ---------------- UTF-8 URL encoding & minimal JSON string extractor ----------------

inline string urlEncode(const wstring &w) {
    string u8 = utf8(w);
    string out;
    out.reserve(u8.size() * 2);
    static const char kHex[] = "0123456789ABCDEF";
    for (unsigned char c : u8) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out.push_back(char(c));
        } else if (c == ' ') {
            out += "%20";
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 15]);
        }
    }
    return out;
}

inline string jsonUnescapeAt(const string &s, size_t &pos) {
    string out;
    if (pos >= s.size() || s[pos] != '"') return out;
    ++pos;
    while (pos < s.size()) {
        char c = s[pos++];
        if (c == '"') break;
        if (c == '\\' && pos < s.size()) {
            char e = s[pos++];
            if (e == '"' || e == '\\' || e == '/') out.push_back(e);
            else if (e == 'b') out.push_back('\b');
            else if (e == 'f') out.push_back('\f');
            else if (e == 'n') out.push_back('\n');
            else if (e == 'r') out.push_back('\r');
            else if (e == 't') out.push_back('\t');
            else if (e == 'u' && pos + 4 <= s.size()) {
                unsigned code = 0;
                for (int k = 0; k < 4; ++k) {
                    char h = s[pos + k];
                    code <<= 4;
                    if (h >= '0' && h <= '9') code |= unsigned(h - '0');
                    else if (h >= 'a' && h <= 'f') code |= unsigned(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') code |= unsigned(h - 'A' + 10);
                }
                pos += 4;
                if (code >= 0xD800 && code <= 0xDBFF && pos + 6 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                    unsigned low = 0;
                    for (int k = 0; k < 4; ++k) {
                        char h = s[pos + 2 + k];
                        low <<= 4;
                        if (h >= '0' && h <= '9') low |= unsigned(h - '0');
                        else if (h >= 'a' && h <= 'f') low |= unsigned(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') low |= unsigned(h - 'A' + 10);
                    }
                    if (low >= 0xDC00 && low <= 0xDFFF) {
                        pos += 6;
                        code = 0x10000 + (((code - 0xD800) << 10) | (low - 0xDC00));
                    }
                }
                if (code < 0x80) out.push_back(char(code));
                else if (code < 0x800) {
                    out.push_back(char(0xC0 | (code >> 6)));
                    out.push_back(char(0x80 | (code & 0x3F)));
                } else if (code < 0x10000) {
                    out.push_back(char(0xE0 | (code >> 12)));
                    out.push_back(char(0x80 | ((code >> 6) & 0x3F)));
                    out.push_back(char(0x80 | (code & 0x3F)));
                } else {
                    out.push_back(char(0xF0 | (code >> 18)));
                    out.push_back(char(0x80 | ((code >> 12) & 0x3F)));
                    out.push_back(char(0x80 | ((code >> 6) & 0x3F)));
                    out.push_back(char(0x80 | (code & 0x3F)));
                }
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

inline bool extractFirstNonEmptyString(const string &json, const string &key, string &out) {
    string needle = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = json.find(needle, pos)) != string::npos) {
        size_t p = json.find(':', pos + needle.size());
        if (p == string::npos) break;
        ++p;
        while (p < json.size() && (unsigned char)json[p] <= ' ') ++p;
        if (p < json.size() && json[p] == '"') {
            string val = jsonUnescapeAt(json, p);
            if (!val.empty()) {
                out = std::move(val);
                return true;
            }
        }
        pos += needle.size();
    }
    return false;
}

// ---------------- LRC Timestamp Parser ([mm:ss.xx] / [mm:ss.xxx] / multi-tag) ----------------

inline wstring trimLine(wstring s) {
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t' || s.front() == L'\r' || s.front() == L'\n'))
        s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t' || s.back() == L'\r' || s.back() == L'\n'))
        s.pop_back();
    return s;
}

inline bool parseLrcTimestamp(const wstring &tag, double &secOut) {
    size_t colon = tag.find(L':');
    if (colon == wstring::npos || colon == 0 || colon > 4 || colon + 1 >= tag.size()) return false;
    int mins = 0;
    for (size_t i = 0; i < colon; ++i) {
        if (tag[i] < L'0' || tag[i] > L'9') return false;
        mins = mins * 10 + int(tag[i] - L'0');
    }
    size_t p = colon + 1;
    int wholeSec = 0;
    int wholeDigits = 0;
    while (p < tag.size() && tag[p] >= L'0' && tag[p] <= L'9') {
        if (++wholeDigits > 3) return false;
        wholeSec = wholeSec * 10 + int(tag[p++] - L'0');
    }
    if (wholeDigits == 0) return false;
    double frac = 0.0;
    if (p < tag.size()) {
        if (tag[p++] != L'.' || p >= tag.size()) return false;
        double scale = 0.1;
        int fracDigits = 0;
        while (p < tag.size()) {
            if (tag[p] < L'0' || tag[p] > L'9') return false;
            if (++fracDigits <= 6) {
                frac += double(tag[p] - L'0') * scale;
                scale *= 0.1;
            }
            ++p;
        }
    }
    double secs = double(wholeSec) + frac;
    if (mins < 0 || secs < 0.0 || secs >= 120.0) return false;
    secOut = double(mins) * 60.0 + secs;
    return true;
}

inline vector<Line> parseLrc(const wstring &raw) {
    vector<Line> out;
    size_t i = 0;
    while (i < raw.size()) {
        size_t nl = raw.find(L'\n', i);
        wstring row = raw.substr(i, nl == wstring::npos ? wstring::npos : nl - i);
        i = (nl == wstring::npos) ? raw.size() : nl + 1;
        row = trimLine(std::move(row));
        if (row.empty()) continue;

        vector<double> stamps;
        size_t p = 0;
        while (p < row.size() && row[p] == L'[') {
            size_t close = row.find(L']', p + 1);
            if (close == wstring::npos) break;
            wstring tag = row.substr(p + 1, close - p - 1);
            double ts = 0.0;
            if (!parseLrcTimestamp(tag, ts)) break;
            stamps.push_back(ts);
            p = close + 1;
        }
        if (stamps.empty()) continue;
        wstring lyric = trimLine(row.substr(p));
        if (lyric.empty()) lyric = L"♪";
        for (double ts : stamps) out.push_back({ts, lyric});
    }
    std::stable_sort(out.begin(), out.end(), [](const Line &a, const Line &b) { return a.sec < b.sec; });
    return out;
}

inline bool extractJsonNumber(const string &json, const string &key, double &outVal) {
    string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == string::npos) return false;
    size_t p = json.find(':', pos + needle.size());
    if (p == string::npos) return false;
    ++p;
    while (p < json.size() && (unsigned char)json[p] <= ' ') ++p;
    if (p >= json.size() || json[p] < '0' || json[p] > '9') return false;
    double val = 0.0;
    while (p < json.size() && json[p] >= '0' && json[p] <= '9')
        val = val * 10.0 + double(json[p++] - '0');
    if (p < json.size() && json[p] == '.') {
        ++p;
        double scale = 0.1;
        while (p < json.size() && json[p] >= '0' && json[p] <= '9') {
            val += double(json[p++] - '0') * scale;
            scale *= 0.1;
        }
    }
    outVal = val;
    return true;
}

inline bool extractBestSyncedFromSearch(const string &json, int targetDurSec, string &outSynced) {
    outSynced.clear();
    string firstValid;
    string bestNear;
    double bestDiff = 1e9;
    bool inStr = false, esc = false;
    int depth = 0;
    size_t objStart = 0;
    for (size_t i = 0; i < json.size(); ++i) {
        char c = json[i];
        if (inStr) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') {
            inStr = true;
        } else if (c == '{') {
            if (depth == 0) objStart = i;
            ++depth;
        } else if (c == '}' && depth > 0) {
            --depth;
            if (depth == 0) {
                string obj = json.substr(objStart, i - objStart + 1);
                string candSynced;
                if (!extractFirstNonEmptyString(obj, "syncedLyrics", candSynced)) continue;
                if (parseLrc(utf16(candSynced)).empty()) continue;
                if (firstValid.empty()) firstValid = candSynced;
                if (targetDurSec > 0) {
                    double candDur = 0.0;
                    if (extractJsonNumber(obj, "duration", candDur)) {
                        double diff = fabs(candDur - double(targetDurSec));
                        if (diff <= 4.0 && diff < bestDiff) {
                            bestDiff = diff;
                            bestNear = std::move(candSynced);
                        }
                    }
                }
            }
        }
    }
    if (!bestNear.empty()) {
        outSynced = std::move(bestNear);
        return true;
    }
    if (!firstValid.empty()) {
        outSynced = std::move(firstValid);
        return true;
    }
    return false;
}

// ---------------- Live Lookup & WinHTTP Fetcher ----------------

inline bool httpGetLrclib(const wstring &path, string &outBody, DWORD &outStatus,
                          const std::atomic<bool> *stopFlag = nullptr) {
    outBody.clear();
    outStatus = 0;
    auto cancelled = [&]() { return stopFlag && stopFlag->load(); };
    struct HttpHandle {
        HINTERNET value;
        ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
    };
    if (cancelled()) return false;
    HttpHandle session{WinHttpOpen(L"TetoDesk/2.4.1 (https://github.com/Whitelord11111/TetoDesk)",
                                   WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 2500, 3000, 3000, 4000)) return false;
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!WinHttpSetOption(session.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect))) return false;
    HttpHandle connection{WinHttpConnect(session.value, L"lrclib.net", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value || cancelled()) return false;
    HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    HINTERNET req = request.value;
    if (!req || cancelled()) return false;
    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && !cancelled() &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD sz = sizeof(outStatus);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &outStatus, &sz, WINHTTP_NO_HEADER_INDEX);
        bool readOk = true;
        char buf[4096];
        while (!cancelled()) {
            DWORD got = 0;
            if (!WinHttpReadData(req, buf, sizeof(buf), &got)) {
                readOk = false;
                break;
            }
            if (got == 0) break;
            outBody.append(buf, got);
            if (outBody.size() > 512 * 1024) {
                readOk = false;
                break;
            }
        }
        ok = readOk && !cancelled() && outStatus >= 200 && outStatus < 300;
    }
    return ok;
}

inline wstring cleanTrackQuery(wstring s) {
    // Strip noisy suffixes like "(Official Video)", "[Remastered]", " - Topic"
    auto cutFrom = [&](const wchar_t *tok) {
        size_t pos = s.find(tok);
        if (pos != wstring::npos && pos > 2) s.resize(pos);
    };
    cutFrom(L" (Official");
    cutFrom(L" [Official");
    cutFrom(L" (official");
    cutFrom(L" - Topic");
    cutFrom(L" (feat.");
    cutFrom(L" feat.");
    return trimLine(std::move(s));
}

struct Engine {
    std::mutex mtx;
    HANDLE wake = nullptr;
    HANDLE thread = nullptr;
    std::atomic<bool> stopFlag{false};

    // Pending fetch job (latest wins)
    bool hasJob = false;
    wstring jobKey, jobArtist, jobTitle;
    int jobDur = 0;

    // Active loaded track lyrics + cache
    TrackLyrics current;
    std::unordered_map<wstring, TrackLyrics> cache;
    wstring lastRequestedKey;
    wstring lastDisplayedLine;
    Ticks lineChangedAt = 0;

    static bool isDefinitiveHttpStatus(DWORD st) {
        return (st >= 200 && st < 300) || st == 404;
    }

    static DWORD WINAPI workerProc(LPVOID param) {
        auto *self = (Engine *)param;
        while (!self->stopFlag.load() && !closing) {
            WaitForSingleObject(self->wake, 250);
            if (self->stopFlag.load() || closing) break;
            wstring key, artist, title;
            int dur = 0;
            {
                std::lock_guard<std::mutex> lk(self->mtx);
                if (!self->hasJob) continue;
                key = self->jobKey;
                artist = self->jobArtist;
                title = self->jobTitle;
                dur = self->jobDur;
                self->hasJob = false;
            }
            if (title.empty()) continue;

            wstring cleanTitle = cleanTrackQuery(title);
            wstring cleanArtist = cleanTrackQuery(artist);
            TrackLyrics res;
            res.key = key;
            bool transientError = false;
            bool anyDefinitive = false;

            // 1. Try exact lrclib.net/api/get first and actually parse non-empty syncedLyrics.
            if (!cleanArtist.empty()) {
                wstring q = L"/api/get?artist_name=" + utf16(urlEncode(cleanArtist)) + L"&track_name=" +
                            utf16(urlEncode(cleanTitle));
                if (dur > 10 && dur < 3600) q += L"&duration=" + num(dur);
                string body;
                DWORD status = 0;
                bool ok = httpGetLrclib(q, body, status, &self->stopFlag);
                if (ok || (!self->stopFlag.load() && !closing && status == 404)) anyDefinitive = true;
                else transientError = true;
                if (ok && !body.empty()) {
                    string synced;
                    if (extractFirstNonEmptyString(body, "syncedLyrics", synced)) {
                        auto lines = parseLrc(utf16(synced));
                        if (!lines.empty()) {
                            res.lines = std::move(lines);
                            res.found = true;
                            res.synced = true;
                        }
                    }
                }
            }

            // 2. Fallback to fuzzy /api/search if exact lookup had no valid syncedLyrics.
            if (!res.found && !self->stopFlag.load() && !closing) {
                wstring qStr = cleanArtist.empty() ? cleanTitle : (cleanArtist + L" " + cleanTitle);
                wstring sp = L"/api/search?q=" + utf16(urlEncode(qStr));
                string sbody;
                DWORD sst = 0;
                bool sok = httpGetLrclib(sp, sbody, sst, &self->stopFlag);
                if (sok || (!self->stopFlag.load() && !closing && sst == 404)) anyDefinitive = true;
                else transientError = true;
                if (sok && !sbody.empty()) {
                    string synced;
                    if (extractBestSyncedFromSearch(sbody, dur, synced)) {
                        auto lines = parseLrc(utf16(synced));
                        if (!lines.empty()) {
                            res.lines = std::move(lines);
                            res.found = true;
                            res.synced = true;
                        }
                    }
                }
            }

            bool canCache = res.found || (anyDefinitive && !transientError && !self->stopFlag.load() && !closing);
            {
                std::lock_guard<std::mutex> lk(self->mtx);
                if (canCache) {
                    if (self->cache.size() >= 40) self->cache.clear();
                    self->cache[key] = res;
                }
                if (self->lastRequestedKey == key) {
                    self->current = std::move(res);
                    self->lastDisplayedLine.clear();
                }
            }
            if (mainWnd && !closing && !self->stopFlag.load()) PostMessageW(mainWnd, wmLyrics, 0, 0);
        }
        return 0;
    }

    void start() {
        if (testing || thread) return;
        stopFlag.store(false);
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (wake) thread = CreateThread(nullptr, 0, workerProc, this, 0, nullptr);
    }

    void stop() {
        stopFlag.store(true);
        if (wake) SetEvent(wake);
        if (thread) {
            WaitForSingleObject(thread, INFINITE);
            CloseHandle(thread);
            thread = nullptr;
        }
        if (wake) {
            CloseHandle(wake);
            wake = nullptr;
        }
    }

    void requestTrack(const Playing &s) {
        if (testing || !p.lyrics) return;
        if (!s.hasTrackMeta || s.title.empty()) {
            std::lock_guard<std::mutex> lk(mtx);
            lastRequestedKey.clear();
            current = TrackLyrics{};
            lastDisplayedLine.clear();
            return;
        }
        wstring key = s.artist + L"\x1f" + s.title;
        std::lock_guard<std::mutex> lk(mtx);
        if (key == lastRequestedKey) return;
        lastRequestedKey = key;
        auto it = cache.find(key);
        if (it != cache.end()) {
            current = it->second;
            lastDisplayedLine.clear();
            if (mainWnd && !closing) PostMessageW(mainWnd, wmLyrics, 0, 0);
            return;
        }
        current = TrackLyrics{};
        current.key = key;
        lastDisplayedLine.clear();
        jobKey = key;
        jobArtist = s.artist;
        jobTitle = s.title;
        jobDur = int(lround(s.duration));
        hasJob = true;
        if (wake) SetEvent(wake);
    }

    // Pure lookup helper: returns true if an active lyric line exists for posSec
    static bool findLine(const vector<Line> &lines, double posSec, wstring &curOut, wstring &nextOut) {
        curOut.clear();
        nextOut.clear();
        if (lines.empty()) return false;
        double t = posSec + 0.18;
        int idx = -1;
        for (int i = 0; i < int(lines.size()); ++i) {
            if (lines[i].sec <= t) idx = i;
            else break;
        }
        if (idx < 0) {
            // Before first line: show upcoming intro line softly if within 4 seconds
            if (lines[0].sec - posSec <= 4.0) {
                curOut = L"♪ " + lines[0].text;
                if (lines.size() > 1) nextOut = lines[1].text;
                return true;
            }
            return false;
        }
        curOut = lines[idx].text;
        if (idx + 1 < int(lines.size())) nextOut = lines[idx + 1].text;
        return !curOut.empty();
    }

    bool activeLine(double posSec, wstring &curOut, wstring &nextOut, float &fadeOut) {
        curOut.clear();
        nextOut.clear();
        fadeOut = 1.f;
        if (!p.lyrics) return false;
        std::lock_guard<std::mutex> lk(mtx);
        if (!current.found || !current.synced) return false;
        if (!findLine(current.lines, posSec, curOut, nextOut)) return false;
        Ticks n = now();
        if (curOut != lastDisplayedLine) {
            lastDisplayedLine = curOut;
            lineChangedAt = n;
        }
        if (!motion.instant && lineChangedAt > 0) {
            fadeOut = MotionEngine::easeOut(clamp(float(n - lineChangedAt) / 220.f, 0.f, 1.f));
        }
        return true;
    }

    bool hasSynced() {
        std::lock_guard<std::mutex> lk(mtx);
        return p.lyrics && current.found && current.synced && !current.lines.empty();
    }
};

inline Engine engine;

} // namespace lyrics
