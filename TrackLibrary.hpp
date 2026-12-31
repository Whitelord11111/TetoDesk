#pragma once
// Included from Media.hpp after the GSMTC model. No UI references are shared
// with the disk and network threads, only value snapshots and completion tasks.
#include <deque>
#include <functional>
#include <mutex>
#include <unordered_map>

constexpr UINT wmMusicStore = WM_APP + 18;

wstring trackField(const wstring &value) {
    wstring s;
    bool space = false;
    for (auto ch : value) {
        if (ch <= L' ' || ch == 0xa0 || ch == 0x3000) {
            space = !s.empty();
            continue;
        }
        if (space) s += L' ';
        space = false;
        s += ch;
    }
    return s;
}

wstring normalized(const wstring &value) {
    auto s = trackField(value);
    if (s.empty()) return {};
    int n = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, s.data(), int(s.size()),
                          nullptr, 0, nullptr, nullptr, 0);
    if (!n) return s;
    wstring lower(n, 0);
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, s.data(), int(s.size()),
                  lower.data(), n, nullptr, nullptr, 0);
    return lower;
}

wstring trackKey(const wstring &artist, const wstring &title) {
    auto part = [](const wstring &value) {
        wstring result;
        for (auto c : normalized(value)) {
            if (c == L'|' || c == L'\\') result += L'\\';
            result += c;
        }
        return result;
    };
    auto name = part(title);
    return name.empty() ? wstring() : part(artist) + L"|" + name;
}

// One click owns these values for its entire lifetime, including after a song change.
struct TrackSnapshot {
    wstring title, artist, sourceAumid, trackId, key;
    double duration = 0;
    unsigned generation = 0, revision = 0;
    explicit operator bool() const { return !key.empty(); }
};
std::atomic<unsigned> trackGeneration{0};
TrackSnapshot snapshot(const Playing &p) {
    if (!p.connected || !p.hasTrackMeta || p.key.empty()) return {};
    return {p.title, p.artist, p.sourceAumid, p.trackId, p.key, p.duration, trackGeneration.load()};
}
void trackMetadata(Playing &p, const wstring &source, const wstring &title, const wstring &artist) {
    p.sourceAumid = source;
    if (p.sourceAumid.find_first_of(L"\t\r\n") != wstring::npos) p.sourceAumid.clear();
    p.source = source;
    auto slash = p.source.find_last_of(L"\\/");
    if (slash != wstring::npos) p.source.erase(0, slash + 1);
    auto package = p.source.find(L'!');
    if (package != wstring::npos) {
        auto name = p.source.substr(package + 1);
        if (name.empty() || !_wcsicmp(name.c_str(), L"App")) {
            name = p.source.substr(0, min(package, p.source.find(L'_')));
            auto dot = name.find_last_of(L'.');
            if (dot != wstring::npos) name.erase(0, dot + 1);
        }
        p.source = name;
    }
    if (PathMatchSpecW(p.source.c_str(), L"*.exe")) p.source.resize(p.source.size() - 4);
    p.title = trackField(title);
    p.artist = trackField(artist);
    p.key = trackKey(p.artist, p.title);
    p.hasTrackMeta = p.connected && !p.key.empty();
    p.trackId.clear();
}

bool sameTrack(const TrackSnapshot &s, const Playing &p) {
    return s && p.hasTrackMeta && p.connected && !s.sourceAumid.empty() &&
           s.sourceAumid == p.sourceAumid && s.key == p.key &&
           (s.trackId.empty() || p.trackId.empty() || s.trackId == p.trackId) &&
           (s.duration <= 0 || p.duration <= 0 || fabs(s.duration - p.duration) <= 1.5);
}
bool spotifyId(const wstring &id) {
    return id.size() == 22 && std::all_of(id.begin(), id.end(), [](wchar_t c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    });
}

namespace music {
using Job = std::function<void()>;
struct Queue {
    std::mutex lock;
    std::deque<Job> jobs;
    void put(Job job) {
        std::lock_guard<std::mutex> guard(lock);
        jobs.push_back(std::move(job));
    }
    void drain() {
        for (;;) {
            Job job;
            {
                std::lock_guard<std::mutex> guard(lock);
                if (jobs.empty()) break;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            job();
        }
    }
} completions;
void onUI(Job job) {
    completions.put(std::move(job));
    PostMessageW(mainWnd, wmMusicStore, 0, 0);
}

struct Worker {
    HANDLE thread = nullptr, wake = nullptr;
    std::atomic<bool> quit{false};
    Queue queue;
    bool start() {
        quit = false;
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!wake) return false;
        thread = CreateThread(nullptr, 0, [](void *ctx) -> DWORD {
            auto &self = *static_cast<Worker *>(ctx);
            auto hr = RoInitialize(RO_INIT_MULTITHREADED);
            do {
                WaitForSingleObject(self.wake, INFINITE);
                self.queue.drain();
            } while (!self.quit);
            self.queue.drain();
            if (SUCCEEDED(hr)) RoUninitialize();
            return 0;
        }, this, 0, nullptr);
        if (!thread) {
            CloseHandle(wake);
            wake = nullptr;
        }
        return thread != nullptr;
    }
    void post(Job task) {
        queue.put(std::move(task));
        SetEvent(wake);
    }
    void stop() {
        if (!thread) return;
        quit = true;
        SetEvent(wake);
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
        CloseHandle(wake);
        thread = wake = nullptr;
    }
} files, network;

constexpr size_t MaxBytes = 32 * 1024 * 1024;
bool readFile(const wstring &path, string &result) {
    result.clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    LARGE_INTEGER n{};
    bool ok = GetFileSizeEx(f, &n) && n.QuadPart >= 0 && n.QuadPart <= LL(MaxBytes);
    if (ok && n.QuadPart) {
        result.resize(size_t(n.QuadPart));
        DWORD got = 0;
        ok = ReadFile(f, result.data(), DWORD(result.size()), &got, nullptr) && got == result.size();
    }
    CloseHandle(f);
    if (result.compare(0, 3, "\xef\xbb\xbf") == 0) result.erase(0, 3);
    return ok && result.find('\0') == string::npos &&
           (result.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, result.data(),
                                                   int(result.size()), nullptr, 0) > 0);
}
bool atomicWrite(const wstring &path, const string &data) {
    if (data.size() > MaxBytes || path.empty()) return false;
    static std::atomic<unsigned> seq{0};
    auto temp = path + fmt(L".%lu.%llu.%u.tmp", GetCurrentProcessId(), now(), ++seq);
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    bool ok = WriteFile(f, data.data(), DWORD(data.size()), &wrote, nullptr) &&
              wrote == data.size() && FlushFileBuffers(f);
    CloseHandle(f);
    if (ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

struct Favorite {
    LL timestamp = 0;
    TrackSnapshot track;
};
struct Index {
    std::unordered_map<wstring, Favorite> favorites;
    vector<wstring> recent;
    std::unordered_map<wstring, vector<int>> bookmarks;

    void set(const Favorite &item, bool liked) {
        auto &key = item.track.key;
        if (key.empty()) return;
        recent.erase(std::remove(recent.begin(), recent.end(), key), recent.end());
        if (liked) {
            favorites[key] = item;
            recent.insert(recent.begin(), key);
        } else favorites.erase(key);
    }
    bool liked(const Playing &p) const { return p.hasTrackMeta && favorites.count(p.key); }
    const vector<int> &marks(const wstring &key) const {
        static const vector<int> empty;
        auto it = bookmarks.find(key);
        return it == bookmarks.end() ? empty : it->second;
    }
    bool setMark(const wstring &key, int sec, bool present) {
        if (key.empty() || sec < 0 || sec > 864000) return false;
        auto &list = bookmarks[key];
        auto i = std::lower_bound(list.begin(), list.end(), sec);
        bool exists = i != list.end() && *i == sec;
        if (present && !exists) list.insert(i, sec);
        if (!present && exists) list.erase(i);
        if (list.empty()) bookmarks.erase(key);
        return exists != present;
    }
    string tsv(bool marksOnly) const {
        string data;
        if (marksOnly) {
            for (auto &pair : bookmarks) {
                auto key = utf8(pair.first);
                for (int sec : pair.second) data += key + "\t" + std::to_string(sec) + "\n";
            }
        } else for (auto &key : recent) {
            auto &f = favorites.at(key);
            auto &t = f.track;
            data += std::to_string(f.timestamp) + "\t" + utf8(t.title) + "\t" +
                    utf8(t.artist) + "\t" + utf8(t.sourceAumid) + "\t" + utf8(t.trackId) + "\n";
        }
        return data;
    }
    bool parse(const string &raw, bool marksOnly) {
        for (size_t i = 0; i < raw.size();) {
            auto end = raw.find('\n', i);
            auto line = raw.substr(i, end - i);
            i = end == string::npos ? raw.size() : end + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            std::array<wstring, 5> fields{};
            size_t count = 0;
            bool extra = false;
            for (size_t start = 0;;) {
                if (count == fields.size()) {
                    extra = true;
                    break;
                }
                auto tab = line.find('\t', start);
                fields[count++] = utf16(line.substr(start, tab - start));
                if (tab == string::npos) break;
                start = tab + 1;
            }
            if (extra || count != (marksOnly ? 2 : 5)) continue;
            auto &number = fields[marksOnly ? 1 : 0];
            if (number.empty() || number.size() > 18 || number.find_first_not_of(L"0123456789") != wstring::npos)
                continue;
            LL n = wcstoll(number.c_str(), nullptr, 10);
            if (marksOnly) {
                if (n > 864000 || fields[0].empty()) continue;
                setMark(fields[0], int(n), true);
            } else {
                TrackSnapshot t{fields[1], fields[2], fields[3], fields[4], trackKey(fields[2], fields[1])};
                if (!t || (!t.trackId.empty() && !spotifyId(t.trackId))) continue;
                if (favorites.emplace(t.key, Favorite{n, t}).second) recent.push_back(t.key);
            }
        }
        if (!marksOnly)
            std::stable_sort(recent.begin(), recent.end(), [&](auto &a, auto &b) {
                return favorites.at(a).timestamp > favorites.at(b).timestamp;
            });
        return true;
    }
    string playlist(int &resolved) const {
        string out = "\xEF\xBB\xBF#EXTM3U\r\n";
        resolved = 0;
        for (auto &key : recent) {
            auto &t = favorites.at(key).track;
            string label = utf8(t.artist.empty() ? t.title : t.artist + L" — " + t.title);
            if (spotifyId(t.trackId)) {
                out += "#EXTINF:-1," + label + "\r\nspotify:track:" + utf8(t.trackId) + "\r\n";
                ++resolved;
            } else {
                // GSMTC supplies no stream URL. Keep such entries as metadata only.
                out += "# " + label + "\r\n";
            }
        }
        return out;
    }
};

struct Library {
    Index index;
    wstring root;
    bool ready = false, configured = false, busy = false, saveError = false, marksError = false;
    wstring status;
} ui;
struct Archive {
    Index index;
    wstring favorites, bookmarks;
    bool load(const wstring &root) {
        favorites = root + L"\\favorites.tsv";
        bookmarks = root + L"\\bookmarks.tsv";
        Index data;
        string raw;
        if (!readFile(favorites, raw) || !data.parse(raw, false) ||
            !readFile(bookmarks, raw) || !data.parse(raw, true)) return false;
        index = std::move(data);
        return true;
    }
    bool save(bool marks) {
        bool ok = atomicWrite(marks ? bookmarks : favorites, index.tsv(marks));
        onUI([ok, marks] {
            (marks ? ui.marksError : ui.saveError) = !ok;
            if (!ok) notify(marks ? tr(L"Не удалось записать закладки", L"Could not save bookmarks") : tr(L"Не удалось записать избранное", L"Could not save favorites"));
        });
        return ok;
    }
} disk;
std::atomic<unsigned> likeRevision{0};
std::atomic<bool> shuttingDown{false};
} // namespace music
