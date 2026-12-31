#pragma once
// Native Windows Media Foundation (+ animated GIF fallback) live video wallpaper engine for Teto Desk 2.0.
// Built-in scenes use DXVA NV12 -> one D3D11 BGRA target. Other video goes through
// Media Foundation's ARGB32 processor to preserve crop, range and transfer characteristics.
// Fallback path: Software IMFSourceReader (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING) -> BGRA buffer.
// Uses Windows media components.

#include "Compositor.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <atomic>
#include <mutex>
#include <vector>

struct VideoRuntime {
    using FnMFStartup = HRESULT(WINAPI *)(ULONG, DWORD);
    using FnMFShutdown = HRESULT(WINAPI *)();
    using FnMFCreateAttributes = HRESULT(WINAPI *)(IMFAttributes **, UINT32);
    using FnMFCreateMediaType = HRESULT(WINAPI *)(IMFMediaType **);
    using FnMFCreateDXGIDeviceManager = HRESULT(WINAPI *)(UINT *, IMFDXGIDeviceManager **);
    using FnMFCreateSourceReaderFromURL = HRESULT(WINAPI *)(LPCWSTR, IMFAttributes *, IMFSourceReader **);

    HMODULE modPlat = nullptr, modRW = nullptr;
    FnMFStartup fnStartup = nullptr;
    FnMFShutdown fnShutdown = nullptr;
    FnMFCreateAttributes fnCreateAttributes = nullptr;
    FnMFCreateMediaType fnCreateMediaType = nullptr;
    FnMFCreateDXGIDeviceManager fnCreateDXGIDeviceManager = nullptr;
    FnMFCreateSourceReaderFromURL fnCreateSourceReaderFromURL = nullptr;
    bool attempted = false;
    bool started = false;

    std::mutex startLock;
    bool ensure() {
        std::lock_guard<std::mutex> guard(startLock);
        if (started) return true;
        if (attempted) return false;
        attempted = true;
        modPlat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        modRW = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!modPlat || !modRW) {
            if (modRW) { FreeLibrary(modRW); modRW = nullptr; }
            if (modPlat) { FreeLibrary(modPlat); modPlat = nullptr; }
            return false;
        }
        fnStartup = reinterpret_cast<FnMFStartup>(GetProcAddress(modPlat, "MFStartup"));
        fnShutdown = reinterpret_cast<FnMFShutdown>(GetProcAddress(modPlat, "MFShutdown"));
        fnCreateAttributes = reinterpret_cast<FnMFCreateAttributes>(GetProcAddress(modPlat, "MFCreateAttributes"));
        fnCreateMediaType = reinterpret_cast<FnMFCreateMediaType>(GetProcAddress(modPlat, "MFCreateMediaType"));
        fnCreateDXGIDeviceManager =
            reinterpret_cast<FnMFCreateDXGIDeviceManager>(GetProcAddress(modPlat, "MFCreateDXGIDeviceManager"));
        fnCreateSourceReaderFromURL =
            reinterpret_cast<FnMFCreateSourceReaderFromURL>(GetProcAddress(modRW, "MFCreateSourceReaderFromURL"));
        if (!fnStartup || !fnShutdown || !fnCreateAttributes || !fnCreateMediaType || !fnCreateSourceReaderFromURL) {
            FreeLibrary(modRW);
            FreeLibrary(modPlat);
            modRW = modPlat = nullptr;
            return false;
        }
        HRESULT hr = fnStartup(MF_VERSION, MFSTARTUP_LITE);
        started = SUCCEEDED(hr);
        if (!started) {
            FreeLibrary(modRW);
            FreeLibrary(modPlat);
            modRW = modPlat = nullptr;
        }
        return started;
    }
    void shutdown() {
        if (started && fnShutdown) fnShutdown();
        started = false;
    }
};

inline VideoRuntime videoRuntime;

// scan0 must already point to visual scanline 0 (negative srcStride walks backwards from visual top row).
inline void copyBgrxToBgraOpaqueScan0(const uint8_t *scan0, int srcStride, uint8_t *dst, int w, int h) {
    if (!scan0 || !dst || w <= 0 || h <= 0) return;
    const int64_t absStride = srcStride < 0 ? -int64_t(srcStride) : int64_t(srcStride);
    if (absStride < int64_t(w) * 4) return;
    const uint8_t *rowSrc = scan0;
    for (int y = 0; y < h; ++y) {
        const uint32_t *s = reinterpret_cast<const uint32_t *>(rowSrc);
        uint32_t *d = reinterpret_cast<uint32_t *>(dst + size_t(y) * size_t(w) * 4);
        int x = 0;
        for (; x + 1 < w; x += 2) {
            uint64_t v = 0;
            memcpy(&v, s + x, 8);
            v |= 0xFF000000FF000000ULL;
            memcpy(d + x, &v, 8);
        }
        for (; x < w; ++x) d[x] = s[x] | 0xFF000000u;
        rowSrc += srcStride;
    }
}

// Downscale BGRA/BGRX buffer into a tight opaque PARGB buffer (maxDim caps longest edge).
// scan0 must already point to visual scanline 0 (negative srcStride walks backwards from visual top row).
inline void downsampleBgraOpaqueScan0(const uint8_t *scan0, int srcStride, int sw, int sh,
                                      std::vector<uint8_t> &dst, int &dw, int &dh, int maxDim = 1280) {
    const int64_t absStride = srcStride < 0 ? -int64_t(srcStride) : int64_t(srcStride);
    if (!scan0 || sw <= 0 || sh <= 0 || absStride < int64_t(sw) * 4) {
        dw = dh = 0;
        return;
    }
    float z = std::min(1.f, float(maxDim) / float(std::max(sw, sh)));
    dw = std::max(1, int(sw * z + 0.5f));
    dh = std::max(1, int(sh * z + 0.5f));
    dst.resize(size_t(dw) * size_t(dh) * 4);
    if (sw == dw && sh == dh) {
        copyBgrxToBgraOpaqueScan0(scan0, srcStride, dst.data(), dw, dh);
        return;
    }
    // Calculate the exact source columns once per image instead of dividing for every pixel of every row.
    int columns[1280];
    const bool indexed = dw <= int(std::size(columns));
    if (indexed)
        for (int x = 0; x < dw; ++x) columns[x] = int(int64_t(x) * sw / dw);
    for (int y = 0; y < dh; ++y) {
        int sy = int(int64_t(y) * sh / dh);
        const uint32_t *srow = reinterpret_cast<const uint32_t *>(scan0 + int64_t(sy) * srcStride);
        uint32_t *drow = reinterpret_cast<uint32_t *>(dst.data() + size_t(y) * size_t(dw) * 4);
        if (indexed) {
            for (int x = 0; x < dw; ++x) drow[x] = srow[columns[x]] | 0xFF000000u;
        } else {
            for (int x = 0; x < dw; ++x) drow[x] = srow[int64_t(x) * sw / dw] | 0xFF000000u;
        }
    }
}

// Legacy buffer-base wrappers (src points to lowest memory address; negative srcStride flips from bottom row).
inline void copyBgrxToBgraOpaque(const uint8_t *src, int srcStride, uint8_t *dst, int w, int h) {
    if (!src || !dst || w <= 0 || h <= 0) return;
    const int64_t absStride = srcStride < 0 ? -int64_t(srcStride) : int64_t(srcStride);
    const uint8_t *scan0 = srcStride < 0 ? (src + absStride * int64_t(h - 1)) : src;
    copyBgrxToBgraOpaqueScan0(scan0, srcStride, dst, w, h);
}

inline void downsampleBgraOpaque(const uint8_t *src, int srcStride, int sw, int sh,
                                 std::vector<uint8_t> &dst, int &dw, int &dh, int maxDim = 1280) {
    if (!src || sw <= 0 || sh <= 0) {
        dw = dh = 0;
        return;
    }
    const int64_t absStride = srcStride < 0 ? -int64_t(srcStride) : int64_t(srcStride);
    const uint8_t *scan0 = srcStride < 0 ? (src + absStride * int64_t(sh - 1)) : src;
    downsampleBgraOpaqueScan0(scan0, srcStride, sw, sh, dst, dw, dh, maxDim);
}

// Fast cover-crop BGRA blit directly into a 32bpp Surface (used for Win10 non-DComp live video fallback).
inline void coverBlitBgraOpaque(const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh) {
    if (!src || !dst || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    float scale = std::max(float(dw) / float(sw), float(dh) / float(sh));
    float visW = float(dw) / scale;
    float visH = float(dh) / scale;
    float ox = (float(sw) - visW) * 0.5f;
    float oy = (float(sh) - visH) * 0.5f;
    std::vector<int> sxMap(static_cast<size_t>(dw));
    for (int x = 0; x < dw; ++x) {
        int sx = int(ox + (float(x) + 0.5f) * visW / float(dw));
        sxMap[size_t(x)] = std::clamp(sx, 0, sw - 1);
    }
    for (int y = 0; y < dh; ++y) {
        int sy = std::clamp(int(oy + (float(y) + 0.5f) * visH / float(dh)), 0, sh - 1);
        const uint32_t *srow = reinterpret_cast<const uint32_t *>(src + size_t(sy) * size_t(sw) * 4);
        uint32_t *drow = reinterpret_cast<uint32_t *>(dst + size_t(y) * size_t(dw) * 4);
        for (int x = 0; x < dw; ++x) drow[x] = srow[sxMap[size_t(x)]] | 0xFF000000u;
    }
}

inline wstring videoExeDir() {
    auto pos = exe.rfind(L'\\');
    return pos == wstring::npos ? L"." : exe.substr(0, pos);
}

inline wstring videoCacheDir() {
    wstring dir;
    if (testing) {
        wchar_t tmp[MAX_PATH]{};
        GetTempPathW(MAX_PATH, tmp);
        dir = wstring(tmp) + L"TetoDesk_qa_videocache";
    } else {
        wstring base = folder;
        if (base.empty()) {
            wchar_t local[MAX_PATH]{};
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local))) {
                base = wstring(local) + L"\\TetoDesk";
                CreateDirectoryW(base.c_str(), nullptr);
            }
        }
        dir = base + L"\\VideoCache";
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

inline wstring videoCachePathFor(const wstring &srcPath) {
    if (srcPath.empty()) return L"";
    wstring canon = srcPath;
    std::replace(canon.begin(), canon.end(), L'/', L'\\');
    if (!canon.empty()) CharLowerBuffW(canon.data(), DWORD(canon.size()));
    uint64_t h = 14695981039346656037ULL;
    auto mixBytes = [&](const void *ptr, size_t n) {
        auto *pBytes = static_cast<const uint8_t *>(ptr);
        for (size_t i = 0; i < n; ++i) {
            h ^= pBytes[i];
            h *= 1099511628211ULL;
        }
    };
    mixBytes(canon.data(), canon.size() * sizeof(wchar_t));
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (GetFileAttributesExW(srcPath.c_str(), GetFileExInfoStandard, &fad)) {
        mixBytes(&fad.nFileSizeHigh, sizeof(fad.nFileSizeHigh));
        mixBytes(&fad.nFileSizeLow, sizeof(fad.nFileSizeLow));
        mixBytes(&fad.ftLastWriteTime, sizeof(fad.ftLastWriteTime));
    }
    return videoCacheDir() + fmt(L"\\%016llx.mp4", static_cast<unsigned long long>(h));
}

inline void touchVideoCacheFile(const wstring &path) {
    if (path.empty()) return;
    HANDLE hf = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf != INVALID_HANDLE_VALUE) {
        FILETIME ft{};
        GetSystemTimeAsFileTime(&ft);
        SetFileTime(hf, nullptr, nullptr, &ft);
        CloseHandle(hf);
    }
}

inline void pruneVideoCache(const wstring &keepPath = L"", uint64_t maxBytes = 1024ULL * 1024ULL * 1024ULL) {
    wstring dir = videoCacheDir();
    if (dir.empty()) return;
    struct CacheEntry {
        wstring path;
        uint64_t size = 0;
        uint64_t mtime = 0;
    };
    std::vector<CacheEntry> entries;
    uint64_t totalBytes = 0;

    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW((dir + L"\\*.mp4").c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        wstring name(fd.cFileName);
        if (name.size() >= 9 && _wcsicmp(name.c_str() + name.size() - 9, L".part.mp4") == 0) continue;
        uint64_t sz = (uint64_t(fd.nFileSizeHigh) << 32) | uint64_t(fd.nFileSizeLow);
        uint64_t mt = (uint64_t(fd.ftLastWriteTime.dwHighDateTime) << 32) | uint64_t(fd.ftLastWriteTime.dwLowDateTime);
        entries.push_back({dir + L"\\" + name, sz, mt});
        totalBytes += sz;
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);

    if (totalBytes <= maxBytes) return;
    std::sort(entries.begin(), entries.end(),
              [](const CacheEntry &a, const CacheEntry &b) { return a.mtime < b.mtime; });
    for (const auto &e : entries) {
        if (totalBytes <= maxBytes) break;
        if (!keepPath.empty() && _wcsicmp(e.path.c_str(), keepPath.c_str()) == 0) continue;
        if (DeleteFileW(e.path.c_str())) {
            totalBytes = totalBytes > e.size ? (totalBytes - e.size) : 0;
        }
    }
}

inline wstring findFfmpegExe() {
    auto fileOk = [](const wstring &p) -> bool {
        if (p.empty()) return false;
        DWORD a = GetFileAttributesW(p.c_str());
        return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
    };
    // 1. PATH or exe directory via SearchPathW.
    wchar_t found[MAX_PATH]{};
    if (SearchPathW(nullptr, L"ffmpeg.exe", nullptr, MAX_PATH, found, nullptr) > 0 && fileOk(found))
        return found;

    // 2. Alongside TetoDesk.exe.
    wstring ed = videoExeDir();
    for (auto rel : {L"\\ffmpeg.exe", L"\\bin\\ffmpeg.exe", L"\\ffmpeg\\bin\\ffmpeg.exe"}) {
        if (fileOk(ed + rel)) return ed + rel;
    }

    // 3. Common install paths + C:\ffmpeg\*\bin\ffmpeg.exe (e.g. essentials_build).
    auto scanSubBins = [&](const wstring &root, const wchar_t *pattern) -> wstring {
        WIN32_FIND_DATAW fd{};
        HANDLE hf = FindFirstFileW((root + L"\\" + pattern).c_str(), &fd);
        if (hf == INVALID_HANDLE_VALUE) return {};
        wstring res;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') {
                wstring sub = root + L"\\" + fd.cFileName;
                if (fileOk(sub + L"\\bin\\ffmpeg.exe")) {
                    res = sub + L"\\bin\\ffmpeg.exe";
                    break;
                }
                if (fileOk(sub + L"\\ffmpeg.exe")) {
                    res = sub + L"\\ffmpeg.exe";
                    break;
                }
                // One level deeper for WinGet packages: <pkg>\<ffmpeg-ver>\bin\ffmpeg.exe
                WIN32_FIND_DATAW fd2{};
                HANDLE hf2 = FindFirstFileW((sub + L"\\*").c_str(), &fd2);
                if (hf2 != INVALID_HANDLE_VALUE) {
                    do {
                        if ((fd2.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd2.cFileName[0] != L'.') {
                            wstring sub2 = sub + L"\\" + fd2.cFileName + L"\\bin\\ffmpeg.exe";
                            if (fileOk(sub2)) {
                                res = sub2;
                                break;
                            }
                        }
                    } while (FindNextFileW(hf2, &fd2));
                    FindClose(hf2);
                    if (!res.empty()) break;
                }
            }
        } while (FindNextFileW(hf, &fd));
        FindClose(hf);
        return res;
    };

    for (auto p : {L"C:\\ffmpeg\\bin\\ffmpeg.exe", L"C:\\ffmpeg\\ffmpeg.exe",
                   L"C:\\Program Files\\ffmpeg\\bin\\ffmpeg.exe",
                   L"C:\\Program Files (x86)\\ffmpeg\\bin\\ffmpeg.exe",
                   L"C:\\ProgramData\\chocolatey\\bin\\ffmpeg.exe"}) {
        if (fileOk(p)) return p;
    }
    if (auto p = scanSubBins(L"C:\\ffmpeg", L"*"); !p.empty()) return p;

    wchar_t local[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local))) {
        wstring lbase(local);
        if (fileOk(lbase + L"\\Microsoft\\WinGet\\Links\\ffmpeg.exe"))
            return lbase + L"\\Microsoft\\WinGet\\Links\\ffmpeg.exe";
        if (auto p = scanSubBins(lbase + L"\\Microsoft\\WinGet\\Packages", L"*FFmpeg*"); !p.empty())
            return p;
    }
    wchar_t prof[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, prof))) {
        wstring sc = wstring(prof) + L"\\scoop\\shims\\ffmpeg.exe";
        if (fileOk(sc)) return sc;
    }
    return {};
}

// Fast synchronous single-frame poster extractor (works for MP4/MOV/WMV/MKV/WEBM/AVI and animated GIF).
inline Pic extractVideoPoster(const wstring &path, int maxDim = 900) {
    if (path.empty() || !PathFileExistsW(path.c_str())) return {};
    if (isGifFile(path)) {
        if (auto wic = loadImageWic(path, maxDim)) return wic;
        Bitmap b(path.c_str(), FALSE);
        if (b.GetLastStatus() != Ok) return {};
        return shrink(b, maxDim);
    }
    if (!videoRuntime.ensure()) return {};

    IMFAttributes *attrs = nullptr;
    if (FAILED(videoRuntime.fnCreateAttributes(&attrs, 2)) || !attrs) return {};
    attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    attrs->SetUINT32(MF_LOW_LATENCY, TRUE); // Bound decoded frames queued ahead of the wallpaper clock.
    attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);

    IMFSourceReader *reader = nullptr;
    HRESULT hr = videoRuntime.fnCreateSourceReaderFromURL(path.c_str(), attrs, &reader);
    attrs->Release();
    if (FAILED(hr) || !reader) return {};

    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);

    IMFMediaType *outType = nullptr;
    if (SUCCEEDED(videoRuntime.fnCreateMediaType(&outType)) && outType) {
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, outType);
        if (FAILED(hr)) {
            outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_ARGB32);
            hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, outType);
        }
        outType->Release();
    }
    if (FAILED(hr)) {
        reader->Release();
        return {};
    }

    IMFMediaType *cur = nullptr;
    UINT32 w = 0, h = 0;
    LONG defStride = 0;
    if (SUCCEEDED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &cur)) && cur) {
        MFGetAttributeSize(cur, MF_MT_FRAME_SIZE, &w, &h);
        UINT32 rs = 0;
        if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &rs)) && rs != 0)
            defStride = LONG(rs);
        else
            defStride = LONG(w) * 4;
        cur->Release();
    }
    if (w == 0 || h == 0 || w > 8192 || h > 8192) {
        reader->Release();
        return {};
    }

    Pic result;
    for (int tries = 0; tries < 8; ++tries) {
        DWORD si = 0, flags = 0;
        LONGLONG ts = 0;
        IMFSample *smp = nullptr;
        hr = reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &si, &flags, &ts, &smp);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
            safeRelease(smp);
            break;
        }
        if (!smp) continue;
        IMFMediaBuffer *buf = nullptr;
        if (SUCCEEDED(smp->ConvertToContiguousBuffer(&buf)) && buf) {
            std::vector<uint8_t> scaled;
            int dw = 0, dh = 0;
            IMF2DBuffer *b2d = nullptr;
            BYTE *ptr = nullptr;
            LONG pitch = defStride;
            if (SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(&b2d))) && b2d) {
                if (SUCCEEDED(b2d->Lock2D(&ptr, &pitch)) && ptr) {
                    const uint64_t absPitch = pitch < 0 ? uint64_t(-int64_t(pitch)) : uint64_t(pitch);
                    if (absPitch >= uint64_t(w) * 4)
                        downsampleBgraOpaqueScan0(ptr, int(pitch), int(w), int(h), scaled, dw, dh, maxDim);
                    b2d->Unlock2D();
                }
                b2d->Release();
            } else {
                DWORD ml = 0, cl = 0;
                if (SUCCEEDED(buf->Lock(&ptr, &ml, &cl)) && ptr) {
                    const uint64_t absStride = defStride < 0 ? uint64_t(-int64_t(defStride)) : uint64_t(defStride);
                    if (absStride >= uint64_t(w) * 4 && uint64_t(cl) >= absStride * uint64_t(h)) {
                        const uint8_t *scan0 =
                            defStride < 0 ? (ptr + int64_t(absStride) * int64_t(h - 1)) : ptr;
                        downsampleBgraOpaqueScan0(scan0, int(defStride), int(w), int(h), scaled, dw, dh, maxDim);
                    }
                    buf->Unlock();
                }
            }
            buf->Release();
            if (dw > 0 && dh > 0 && !scaled.empty()) {
                Pic im(new Bitmap(dw, dh, PixelFormat32bppPARGB));
                BitmapData bd{};
                Rect rc(0, 0, dw, dh);
                if (im->LockBits(&rc, ImageLockModeWrite, PixelFormat32bppPARGB, &bd) == Ok) {
                    for (int y = 0; y < dh; ++y)
                        memcpy(static_cast<uint8_t *>(bd.Scan0) + int64_t(y) * int64_t(bd.Stride),
                               scaled.data() + size_t(y) * size_t(dw) * 4, size_t(dw) * 4);
                    im->UnlockBits(&bd);
                    result = std::move(im);
                }
            }
        }
        smp->Release();
        if (result) break;
    }

    reader->Release();
    return result;
}

// Assign samples to slots on the media timeline (100 ns). A late frame
// consumes its own slot without moving the deadlines of subsequent frames.
struct MediaCadence {
    int rate = 0;
    LONGLONG origin = 0, last = 0, slot = -1;

    bool accept(LONGLONG pts, int limit) {
        if (rate != limit || pts < last) {
            rate = limit;
            origin = pts;
            slot = -1;
        }
        last = pts;
        // Allow 0.1 ms for rounded container timestamps and rational frame rates.
        const auto elapsed = static_cast<ULONGLONG>(pts) - static_cast<ULONGLONG>(origin);
        const auto current = LONGLONG((elapsed + 1000) * rate / 10000000);
        if (current == slot) return false;
        slot = current;
        return true;
    }
};

// For bundled progressive, limited-range BT.709 1080p NV12 scenes, and B8G8R8X8 -> B8G8R8A8 opaque conversion.
// The H.264 decoder may pad to 1088 rows. Never expose the padding to DComp.
struct NativeVideoBlit {
    ID3D11VideoDevice *device = nullptr;
    ID3D11VideoContext *context = nullptr;
    ID3D11VideoProcessorEnumerator *formats = nullptr;
    ID3D11VideoProcessor *processor = nullptr;
    ID3D11VideoProcessorOutputView *target = nullptr;
    ID3D11Texture2D *boundDst = nullptr; // non-owning; re-init if dst changes
    UINT boundW = 0, boundH = 0;
    bool boundRgbx = false;

    ~NativeVideoBlit() { reset(); }
    void reset() {
        boundDst = nullptr;
        boundW = boundH = 0;
        boundRgbx = false;
        safeRelease(target);
        safeRelease(processor);
        safeRelease(formats);
        safeRelease(context);
        safeRelease(device);
    }

    bool init(ID3D11Texture2D *dst, UINT fps, UINT width = 1920, UINT height = 1080, bool rgbxInput = false) {
        reset();
        if (!dst || !compositor.dev || !compositor.ctx || width == 0 || height == 0) return false;
        if (fps == 0) fps = 30;
        if (FAILED(compositor.dev->QueryInterface(IID_PPV_ARGS(&device))) || !device ||
            FAILED(compositor.ctx->QueryInterface(IID_PPV_ARGS(&context))) || !context) {
            reset();
            return false;
        }
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC info{};
        info.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        info.InputFrameRate = info.OutputFrameRate = DXGI_RATIONAL{fps, 1};
        info.InputWidth = info.OutputWidth = width;
        info.InputHeight = info.OutputHeight = height;
        info.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC out{};
        out.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
        if (FAILED(device->CreateVideoProcessorEnumerator(&info, &formats)) || !formats ||
            FAILED(device->CreateVideoProcessor(formats, 0, &processor)) || !processor ||
            FAILED(device->CreateVideoProcessorOutputView(dst, formats, &out, &target)) || !target) {
            reset();
            return false;
        }
        RECT rect{0, 0, LONG(width), LONG(height)};
        context->VideoProcessorSetStreamSourceRect(processor, 0, TRUE, &rect);
        context->VideoProcessorSetStreamDestRect(processor, 0, TRUE, &rect);
        context->VideoProcessorSetStreamFrameFormat(processor, 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
        context->VideoProcessorSetStreamAutoProcessingMode(processor, 0, FALSE);
        D3D11_VIDEO_PROCESSOR_COLOR_SPACE inSpace{}, outSpace{};
        if (rgbxInput) {
            inSpace.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
            outSpace.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
        } else {
            inSpace.YCbCr_Matrix = 1;
            inSpace.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
            outSpace.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
        }
        context->VideoProcessorSetStreamColorSpace(processor, 0, &inSpace);
        context->VideoProcessorSetOutputColorSpace(processor, &outSpace);
        // Best-effort opaque alpha fill for Win10 DXGI_ALPHA_MODE_PREMULTIPLIED fallback safety.
        context->VideoProcessorSetOutputAlphaFillMode(
            processor, D3D11_VIDEO_PROCESSOR_ALPHA_FILL_MODE_OPAQUE, 0);
        boundDst = dst;
        boundW = width;
        boundH = height;
        boundRgbx = rgbxInput;
        return true;
    }

    bool convert(ID3D11Texture2D *src, UINT slice, ID3D11Texture2D *dst, UINT fps,
                 UINT width = 1920, UINT height = 1080, bool rgbxInput = false) {
        if (!src || !dst) return false;
        if ((!target || dst != boundDst || width != boundW || height != boundH || rgbxInput != boundRgbx) &&
            !init(dst, fps, width, height, rgbxInput))
            return false;
        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC in{};
        in.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        in.Texture2D.ArraySlice = slice;
        ID3D11VideoProcessorInputView *view = nullptr;
        if (FAILED(device->CreateVideoProcessorInputView(src, formats, &in, &view)) || !view) return false;
        D3D11_VIDEO_PROCESSOR_STREAM stream{};
        stream.Enable = TRUE;
        stream.pInputSurface = view;
        HRESULT hr = context->VideoProcessorBlt(processor, target, 0, 1, &stream);
        view->Release();
        return SUCCEEDED(hr);
    }
};

// Asynchronous seamless-looping video player with hardware GPU transfer + CPU fallback + GIF support.
struct LiveVideo {
    wstring path;
    bool allowHardware = true;
    bool nativeScene = false;
    bool hardwareFailed = false; // worker only, cleared before starting a new thread

    HANDLE thread = nullptr;
    HANDLE wakeEvent = nullptr;
    CRITICAL_SECTION frameLock{};
    bool lockInit = false;

    std::atomic<bool> stopFlag{false};
    std::atomic<bool> pausedFlag{false};
    std::atomic<bool> wantPreview{false};
    std::atomic<bool> failedFlag{false};
    std::atomic<uint64_t> frameSeq{0};
    std::atomic<int> maxFps{60};
    std::atomic<int> sourceFps{30};
    std::atomic<uint64_t> decodedFrames{0};
    std::atomic<uint64_t> publishedFrames{0};
    std::atomic<uint64_t> presentedFrames{0};

    // frameLock serializes submission to the same immediate D3D context.
    // The next copy cannot overwrite the frame before the compositor reads it.
    int vidW = 0, vidH = 0;
    bool usingGpu = false;
    uint32_t gpuGen = 0;
    ID3D11Texture2D *gpuFrame = nullptr;
    std::vector<uint8_t> cpuPixels;

    // Optional downscaled preview buffer for Studio Hero / Wallpapers / Stage
    std::vector<uint8_t> previewPx;
    bool trimPreview = false; // UI thread only
    int previewW = 0, previewH = 0;
    uint64_t previewSeq = 0;
    // UI-thread owned GDI+ bitmap backed by uiPreviewData
    std::vector<uint8_t> uiPreviewData;
    int uiPreviewW = 0, uiPreviewH = 0;
    uint64_t uiPreviewSeq = 0;
    Pic uiPreviewBmp;

    const bool previewOnly;
    explicit LiveVideo(bool only = false) : previewOnly(only) {
        InitializeCriticalSection(&frameLock);
        lockInit = true;
    }

    ~LiveVideo() {
        close(INFINITE);
        if (lockInit) {
            DeleteCriticalSection(&frameLock);
            lockInit = false;
        }
    }

    bool isOpen() const { return thread != nullptr && !path.empty() && !stopFlag.load() && !failedFlag.load(); }

    void setPaused(bool pause) {
        bool prev = pausedFlag.exchange(pause);
        if (prev != pause && wakeEvent) SetEvent(wakeEvent);
    }

    void setWantPreview(bool want) {
        bool prev = wantPreview.exchange(want);
        if (prev != want && (want || pausedFlag.load()) && wakeEvent) SetEvent(wakeEvent);
        if (want) { trimPreview=false; return; }
        if (prev) {
            trimPreview=true;
            uiPreviewBmp.reset();
            std::vector<uint8_t>().swap(uiPreviewData);
            uiPreviewW=uiPreviewH=0;
            uiPreviewSeq=0;
        }
        // Never block a mouse event on the decoder; retry on the next sync.
        if (trimPreview && TryEnterCriticalSection(&frameLock)) {
            std::vector<uint8_t>().swap(previewPx);
            previewW=previewH=0;
            previewSeq=0;
            trimPreview=false;
            LeaveCriticalSection(&frameLock);
        }
    }

    void setMaxFps(int fps) { maxFps.store(std::clamp(fps, 15, 240)); }

    bool open(const wstring &filePath, bool hw = true, bool startPaused = false, bool native = false) {
        if (filePath.empty() || !PathFileExistsW(filePath.c_str())) {
            close();
            return false;
        }
        const bool wantNative = native && hw && !previewOnly;
        if (isOpen() && path == filePath && allowHardware == hw && nativeScene == wantNative) {
            setPaused(startPaused);
            return true;
        }
        if (!close()) return false; // sync retries on the next tick
        if (!PathMatchSpecW(filePath.c_str(), L"*.gif") && !videoRuntime.ensure()) return false;

        path = filePath;
        allowHardware = hw;
        nativeScene = wantNative;
        hardwareFailed = false;
        stopFlag.store(false);
        pausedFlag.store(startPaused);
        failedFlag.store(false);
        frameSeq.store(0);
        sourceFps.store(30);
        decodedFrames.store(0);
        publishedFrames.store(0);
        presentedFrames.store(0);
        uiPreviewSeq = 0;
        uiPreviewBmp.reset();
        std::vector<uint8_t>().swap(uiPreviewData);
        uiPreviewW = uiPreviewH = 0;

        wakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        thread = CreateThread(nullptr, 0, threadEntry, this, 0, nullptr);
        if (!thread) {
            close();
            return false;
        }
        return true;
    }

    // Never discard the buffers or event while the reader is still inside Media Foundation.
    // Normal scene changes poll, process teardown joins the worker.
    bool close(DWORD wait=0) {
        stopFlag.store(true);
        if (wakeEvent) SetEvent(wakeEvent);
        if (thread) {
            if (WaitForSingleObject(thread,wait)!=WAIT_OBJECT_0) return false;
            CloseHandle(thread);
            thread = nullptr;
        }
        if (wakeEvent) {
            CloseHandle(wakeEvent);
            wakeEvent = nullptr;
        }
        EnterCriticalSection(&frameLock);
        safeRelease(gpuFrame);
        std::vector<uint8_t>().swap(cpuPixels);
        std::vector<uint8_t>().swap(previewPx);
        vidW = vidH = previewW = previewH = 0;
        previewSeq = 0;
        usingGpu = false;
        gpuGen = 0;
        LeaveCriticalSection(&frameLock);
        uiPreviewBmp.reset();
        std::vector<uint8_t>().swap(uiPreviewData);
        uiPreviewW = uiPreviewH = 0;
        uiPreviewSeq = 0;
        path.clear();
        nativeScene = false;
        frameSeq.store(0);
        failedFlag.store(false);
        return true;
    }

    // Presents newest decoded frame to WallCompositor (zero-copy GPU when active).
    // Returns true if a new frame was uploaded, false if unchanged or not ready yet.
    bool presentTo(WallCompositor &wc, HWND hwnd, int screenW, int screenH, uint64_t &lastSeq) {
        uint64_t cur = frameSeq.load();
        if (cur == 0 || cur == lastSeq) return false;

        bool ok = false;
        if (!TryEnterCriticalSection(&frameLock)) return false;
        int w = vidW, h = vidH;
        if (w > 0 && h > 0) {
            if (usingGpu && gpuFrame && compositor.ready && gpuGen == compositor.deviceGen) {
                ok = wc.presentMediaTexture(hwnd, gpuFrame, 0, w, h, screenW, screenH);
            } else if (!usingGpu && cpuPixels.size()==size_t(w)*h*4) {
                ok = wc.presentMediaBgra(hwnd, cpuPixels.data(), w, h, w * 4, screenW, screenH);
            }
        }
        LeaveCriticalSection(&frameLock);

        if (ok) {
            lastSeq = cur;
            presentedFrames.fetch_add(1, std::memory_order_relaxed);
        }
        return ok;
    }

    // Presents newest decoded frame to a 32bpp Surface (Win10 non-DComp ULW/GDI fallback).
    bool presentToSurface(Surface &dst, uint64_t &lastSeq) {
        if (!dst.data || dst.w <= 0 || dst.h <= 0) return false;
        uint64_t cur = frameSeq.load();
        if (cur == 0 || cur == lastSeq) return false;

        bool ok = false;
        if (!TryEnterCriticalSection(&frameLock)) return false;
        if (!usingGpu && vidW > 0 && vidH > 0 && cpuPixels.size()==size_t(vidW)*vidH*4) {
            coverBlitBgraOpaque(cpuPixels.data(), vidW, vidH, dst.data, dst.w, dst.h);
            ok = true;
        } else if (previewW > 0 && previewH > 0 && !previewPx.empty()) {
            coverBlitBgraOpaque(previewPx.data(), previewW, previewH, dst.data, dst.w, dst.h);
            ok = true;
        }
        LeaveCriticalSection(&frameLock);

        if (ok) {
            lastSeq = cur;
            presentedFrames.fetch_add(1, std::memory_order_relaxed);
        }
        return ok;
    }

    // Returns a UI-thread-safe PARGB GDI+ Bitmap for Studio Hero / Wallpapers / Stage previews.
    Bitmap *getPreviewBitmap() {
        uint64_t cur = frameSeq.load();
        if (cur == 0) return uiPreviewBmp.get();
        if (cur == uiPreviewSeq && uiPreviewBmp) return uiPreviewBmp.get();

        if (!TryEnterCriticalSection(&frameLock)) return uiPreviewBmp.get();
        if (previewW > 0 && previewH > 0 && previewSeq > 0 && !previewPx.empty()) {
            if (uiPreviewSeq == previewSeq && uiPreviewBmp) {
                LeaveCriticalSection(&frameLock);
                return uiPreviewBmp.get();
            }
            if (uiPreviewW != previewW || uiPreviewH != previewH || !uiPreviewBmp) {
                uiPreviewBmp.reset();
                uiPreviewW = previewW;
                uiPreviewH = previewH;
                uiPreviewData.resize(size_t(uiPreviewW) * size_t(uiPreviewH) * 4);
                uiPreviewBmp.reset(new Bitmap(uiPreviewW, uiPreviewH, uiPreviewW * 4,
                                              PixelFormat32bppPARGB, uiPreviewData.data()));
            }
            if (previewPx.size() == uiPreviewData.size()) {
                memcpy(uiPreviewData.data(), previewPx.data(), uiPreviewData.size());
                uiPreviewSeq = previewSeq;
            }
        } else if (!usingGpu && vidW > 0 && vidH > 0 && cpuPixels.size()==size_t(vidW)*vidH*4) {
            int dw = 0, dh = 0;
            // A paused CPU frame has no preview yet. Reuse the UI storage directly.
            uiPreviewBmp.reset();
            downsampleBgraOpaqueScan0(cpuPixels.data(), vidW * 4, vidW, vidH, uiPreviewData, dw, dh, 1280);
            if (dw > 0 && dh > 0 && !uiPreviewData.empty()) {
                uiPreviewW = dw;
                uiPreviewH = dh;
                uiPreviewBmp.reset(new Bitmap(dw, dh, dw * 4, PixelFormat32bppPARGB, uiPreviewData.data()));
                uiPreviewSeq = cur;
            }
        }
        LeaveCriticalSection(&frameLock);
        return uiPreviewBmp.get();
    }

private:
    static DWORD WINAPI threadEntry(LPVOID param) {
        auto *self = static_cast<LiveVideo *>(param);
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (PathMatchSpecW(self->path.c_str(), L"*.gif"))
            self->runGifLoop();
        else
            self->runMfLoop();
        if (SUCCEEDED(hr)) CoUninitialize();
        return 0;
    }

    void waitMs(DWORD ms) {
        if (ms == 0 || stopFlag.load()) return;
        if (wakeEvent)
            WaitForSingleObject(wakeEvent, ms);
        else
            Sleep(ms);
    }

    bool waitIfPaused() {
        while (pausedFlag.load() && !stopFlag.load()) {
            if (wakeEvent)
                WaitForSingleObject(wakeEvent, INFINITE);
            else
                Sleep(50);
        }
        return !stopFlag.load();
    }

    bool runGifWicLoop() {
        IWICImagingFactory *fac = nullptr;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac))) || !fac)
            return false;

        IWICBitmapDecoder *dec = nullptr;
        HRESULT hr = fac->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                    WICDecodeMetadataCacheOnLoad, &dec);
        if (FAILED(hr) || !dec) {
            fac->Release();
            return false;
        }

        UINT count = 0;
        if (FAILED(dec->GetFrameCount(&count)) || count == 0) {
            dec->Release();
            fac->Release();
            return false;
        }

        auto readMetaUint = [](IWICMetadataQueryReader *qr, const wchar_t *name, UINT defVal) -> UINT {
            if (!qr) return defVal;
            PROPVARIANT pv;
            PropVariantInit(&pv);
            UINT out = defVal;
            if (SUCCEEDED(qr->GetMetadataByName(name, &pv))) {
                if (pv.vt == VT_UI1) out = pv.bVal;
                else if (pv.vt == VT_UI2) out = pv.uiVal;
                else if (pv.vt == VT_UI4) out = pv.ulVal;
            }
            PropVariantClear(&pv);
            return out;
        };

        UINT canvasW = 0, canvasH = 0;
        IWICMetadataQueryReader *globalMeta = nullptr;
        if (SUCCEEDED(dec->GetMetadataQueryReader(&globalMeta)) && globalMeta) {
            canvasW = readMetaUint(globalMeta, L"/logscrdesc/Width", 0);
            canvasH = readMetaUint(globalMeta, L"/logscrdesc/Height", 0);
            globalMeta->Release();
        }
        if (canvasW == 0 || canvasH == 0) {
            IWICBitmapFrameDecode *f0 = nullptr;
            if (SUCCEEDED(dec->GetFrame(0, &f0)) && f0) {
                f0->GetSize(&canvasW, &canvasH);
                f0->Release();
            }
        }
        if (canvasW == 0 || canvasH == 0 || canvasW > 4096 || canvasH > 4096) {
            dec->Release();
            fac->Release();
            return false;
        }

        const int cw = int(canvasW), ch = int(canvasH);
        const size_t canvasBytes = size_t(cw) * size_t(ch) * 4;
        std::vector<uint8_t> canvas(canvasBytes, 0);
        std::vector<uint8_t> prevCanvas; // Needed only for GIF Restore Previous frames.
        auto fillOpaqueBlack = [&](std::vector<uint8_t> &buf) {
            uint32_t *px = reinterpret_cast<uint32_t *>(buf.data());
            std::fill(px, px + size_t(cw) * size_t(ch), 0xFF000000u);
        };
        fillOpaqueBlack(canvas);
        std::vector<uint8_t> framePx;

        MediaCadence cadence;
        LONGLONG pts = 0;
        UINT frame = 0;
        while (!stopFlag.load()) {
            if (frame == 0) fillOpaqueBlack(canvas);

            IWICBitmapFrameDecode *frm = nullptr;
            if (SUCCEEDED(dec->GetFrame(frame, &frm)) && frm) {
                UINT fw = 0, fh = 0;
                frm->GetSize(&fw, &fh);
                UINT fl = 0, ft = 0, rawDelay = 10, disposal = 0;
                IWICMetadataQueryReader *fmeta = nullptr;
                if (SUCCEEDED(frm->GetMetadataQueryReader(&fmeta)) && fmeta) {
                    fl = readMetaUint(fmeta, L"/imgdesc/Left", 0);
                    ft = readMetaUint(fmeta, L"/imgdesc/Top", 0);
                    rawDelay = readMetaUint(fmeta, L"/grctlext/Delay", 10);
                    disposal = readMetaUint(fmeta, L"/grctlext/Disposal", 0);
                    fmeta->Release();
                }
                if (disposal == 3) prevCanvas = canvas;

                IWICFormatConverter *conv = nullptr;
                if (fw > 0 && fh > 0 && SUCCEEDED(fac->CreateFormatConverter(&conv)) && conv) {
                    if (SUCCEEDED(conv->Initialize(frm, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                                   nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                        framePx.resize(size_t(fw) * size_t(fh) * 4);
                        if (SUCCEEDED(conv->CopyPixels(nullptr, fw * 4, UINT(framePx.size()), framePx.data()))) {
                            int x0 = int(fl), y0 = int(ft);
                            int x1 = std::min(cw, x0 + int(fw));
                            int y1 = std::min(ch, y0 + int(fh));
                            for (int y = std::max(0, y0); y < y1; ++y) {
                                const uint8_t *srow = framePx.data() + size_t(y - y0) * size_t(fw) * 4;
                                uint8_t *drow = canvas.data() + size_t(y) * size_t(cw) * 4;
                                for (int x = std::max(0, x0); x < x1; ++x) {
                                    const uint8_t *sp = srow + size_t(x - x0) * 4;
                                    uint8_t *dp = drow + size_t(x) * 4;
                                    uint32_t sa = sp[3];
                                    if (sa == 255) {
                                        dp[0] = sp[0];
                                        dp[1] = sp[1];
                                        dp[2] = sp[2];
                                        dp[3] = 255;
                                    } else if (sa > 0) {
                                        uint32_t inv = 255 - sa;
                                        dp[0] = uint8_t(std::min<uint32_t>(255, sp[0] + (dp[0] * inv + 127) / 255));
                                        dp[1] = uint8_t(std::min<uint32_t>(255, sp[1] + (dp[1] * inv + 127) / 255));
                                        dp[2] = uint8_t(std::min<uint32_t>(255, sp[2] + (dp[2] * inv + 127) / 255));
                                        dp[3] = 255;
                                    }
                                }
                            }

                            decodedFrames.fetch_add(1, std::memory_order_relaxed);
                            if (cadence.accept(pts, maxFps.load())) {
                                EnterCriticalSection(&frameLock);
                                usingGpu = false;
                                vidW = cw;
                                vidH = ch;
                                if (!previewOnly) cpuPixels = canvas;
                                if (wantPreview.load()) {
                                    downsampleBgraOpaqueScan0(canvas.data(), cw * 4, cw, ch, previewPx,
                                                              previewW, previewH, 1280);
                                    previewSeq = frameSeq.load() + 1;
                                }
                                LeaveCriticalSection(&frameLock);
                                publishedFrames.fetch_add(1, std::memory_order_relaxed);
                                frameSeq.fetch_add(1);
                            }
                        }
                    }
                    conv->Release();
                }
                frm->Release();

                if (count <= 1) {
                    while (!stopFlag.load()) waitMs(250);
                    break;
                }
                DWORD delayMs = rawDelay <= 1 ? 100u : DWORD(std::clamp<UINT>(rawDelay * 10u, 20u, 5000u));
                sourceFps.store(std::clamp<int>(int(1000 / std::max<DWORD>(16, delayMs)), 5, 60), std::memory_order_relaxed);
                pts += LONGLONG(delayMs) * 10000;
                waitMs(delayMs);
                if (!waitIfPaused()) break;

                // Apply GIF frame disposal after presenting.
                if (disposal == 2) {
                    int x0 = std::max(0, int(fl)), y0 = std::max(0, int(ft));
                    int x1 = std::min(cw, int(fl) + int(fw)), y1 = std::min(ch, int(ft) + int(fh));
                    for (int y = y0; y < y1; ++y) {
                        uint32_t *drow = reinterpret_cast<uint32_t *>(canvas.data() + size_t(y) * size_t(cw) * 4);
                        for (int x = x0; x < x1; ++x) drow[x] = 0xFF000000u;
                    }
                } else if (disposal == 3) {
                    canvas = prevCanvas;
                }
            } else {
                waitMs(50);
            }
            frame = (frame + 1) % count;
        }

        dec->Release();
        fac->Release();
        return true;
    }

    void runGifLoop() {
        if (runGifWicLoop()) return;
        // Fallback: GDI+ multi-frame GIF decoder if WIC is unavailable.
        std::unique_ptr<Image> img(new Image(path.c_str(), FALSE));
        if (!img || img->GetLastStatus() != Ok) {
            failedFlag.store(true);
            return;
        }
        int w = int(img->GetWidth()), h = int(img->GetHeight());
        if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
            failedFlag.store(true);
            return;
        }
        GUID dim = FrameDimensionTime;
        UINT count = img->GetFrameCount(&dim);
        if (count == 0) count = 1;

        std::vector<UINT> delays(count, 66);
        UINT propSz = img->GetPropertyItemSize(PropertyTagFrameDelay);
        if (propSz > 0) {
            std::vector<uint8_t> raw(propSz);
            auto *pi = reinterpret_cast<PropertyItem *>(raw.data());
            if (img->GetPropertyItem(PropertyTagFrameDelay, propSz, pi) == Ok && pi->value) {
                auto *vals = reinterpret_cast<const UINT32 *>(pi->value);
                UINT n = std::min(count, UINT(pi->length / 4));
                for (UINT i = 0; i < n; ++i) delays[i] = std::max<UINT>(20, vals[i] * 10);
            }
        }

        MediaCadence cadence;
        LONGLONG pts = 0;
        Bitmap scratch(w, h, PixelFormat32bppPARGB);
        UINT frame = 0;
        while (!stopFlag.load()) {
            if (count > 1) img->SelectActiveFrame(&dim, frame);
            {
                Graphics g(&scratch);
                g.Clear(Color(0xFF000000));
                g.DrawImage(img.get(), 0, 0, w, h);
            }
            BitmapData bd{};
            Rect rc(0, 0, w, h);
            decodedFrames.fetch_add(1, std::memory_order_relaxed);
            if (cadence.accept(pts, maxFps.load()) &&
                scratch.LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok) {
                EnterCriticalSection(&frameLock);
                usingGpu = false;
                vidW = w;
                vidH = h;
                const auto *pixels = static_cast<const uint8_t *>(bd.Scan0);
                if (!previewOnly) {
                    cpuPixels.resize(size_t(w) * size_t(h) * 4);
                    copyBgrxToBgraOpaqueScan0(pixels, int(bd.Stride), cpuPixels.data(), w, h);
                }
                if (wantPreview.load()) {
                    downsampleBgraOpaqueScan0(pixels, int(bd.Stride), w, h, previewPx, previewW, previewH, 1280);
                    previewSeq = frameSeq.load() + 1;
                }
                LeaveCriticalSection(&frameLock);
                frameSeq.fetch_add(1);
                publishedFrames.fetch_add(1, std::memory_order_relaxed);
                scratch.UnlockBits(&bd);
            }
            if (count <= 1) {
                while (!stopFlag.load()) waitMs(250);
                break;
            }
            pts += LONGLONG(delays[frame]) * 10000;
            sourceFps.store(std::clamp(int(1000 / delays[frame]), 5, 60));
            waitMs(delays[frame]);
            if (!waitIfPaused()) break;
            frame = (frame + 1) % count;
        }
    }

    bool openReader(IMFSourceReader *&reader, IMFDXGIDeviceManager *&mgr,
                    bool &isHw, UINT32 &w, UINT32 &h, LONG &defStride, double &frameDurMs, bool native) {
        reader = nullptr;
        mgr = nullptr;
        isHw = false;
        w = h = 0;
        defStride = 0;
        frameDurMs = 33.333;

        // 1. Try Hardware DXVA + D3D11 Video Processor zero-copy path first.
        if (allowHardware && !hardwareFailed && videoRuntime.fnCreateDXGIDeviceManager) {
            UINT resetTok = 0;
            if (SUCCEEDED(videoRuntime.fnCreateDXGIDeviceManager(&resetTok, &mgr)) && mgr) {
                HRESULT hr = E_FAIL;
                {
                    GpuGuard lock(&compositor.gpuLock);
                    if (compositor.ready && compositor.videoSupport && compositor.dev)
                        hr = mgr->ResetDevice(compositor.dev, resetTok);
                }
                if (SUCCEEDED(hr)) {
                    IMFAttributes *attrs = nullptr;
                    if (SUCCEEDED(videoRuntime.fnCreateAttributes(&attrs, 4)) && attrs) {
                        if (!native) attrs->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
                        attrs->SetUINT32(MF_LOW_LATENCY, TRUE); // Bound decoded frames queued ahead of the wallpaper clock.
                        attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
                        attrs->SetUnknown(MF_SOURCE_READER_D3D_MANAGER, mgr);
                        hr = videoRuntime.fnCreateSourceReaderFromURL(path.c_str(), attrs, &reader);
                        attrs->Release();
                    }
                    if (SUCCEEDED(hr) && reader) {
                        reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
                        reader->SetStreamSelection(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);
                        IMFMediaType *outType = nullptr;
                        hr = videoRuntime.fnCreateMediaType(&outType);
                        if (SUCCEEDED(hr) && outType) {
                            outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                            outType->SetGUID(MF_MT_SUBTYPE, native ? MFVideoFormat_NV12 : MFVideoFormat_ARGB32);
                            hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                                             nullptr, outType);
                            outType->Release();
                        }
                        if (SUCCEEDED(hr)) {
                            isHw = true;
                        } else {
                            safeRelease(reader);
                            safeRelease(mgr);
                        }
                    } else {
                        safeRelease(mgr);
                    }
                } else {
                    safeRelease(mgr);
                }
            }
        }

        // 2. Fallback to fast CPU video-processing path if hardware path wasn't available.
        if (native && !reader) return false;
        if (!reader) {
            IMFAttributes *attrs = nullptr;
            if (FAILED(videoRuntime.fnCreateAttributes(&attrs, 2)) || !attrs) return false;
            attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
            attrs->SetUINT32(MF_LOW_LATENCY, TRUE); // Bound decoded frames queued ahead of the wallpaper clock.
            attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
            HRESULT hr = videoRuntime.fnCreateSourceReaderFromURL(path.c_str(), attrs, &reader);
            attrs->Release();
            if (FAILED(hr) || !reader) return false;

            reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
            reader->SetStreamSelection(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);

            IMFMediaType *outType = nullptr;
            if (SUCCEEDED(videoRuntime.fnCreateMediaType(&outType)) && outType) {
                outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
                hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, outType);
                if (FAILED(hr)) {
                    outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_ARGB32);
                    hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, outType);
                }
                outType->Release();
            }
            if (FAILED(hr)) {
                safeRelease(reader);
                return false;
            }
        }

        IMFMediaType *cur = nullptr;
        if (SUCCEEDED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &cur)) && cur) {
            MFGetAttributeSize(cur, MF_MT_FRAME_SIZE, &w, &h);
            GUID subtype{};
            if (native && (FAILED(cur->GetGUID(MF_MT_SUBTYPE, &subtype)) || subtype != MFVideoFormat_NV12)) {
                cur->Release();
                safeRelease(reader);
                safeRelease(mgr);
                return false;
            }
            UINT32 num = 30, den = 1;
            if (SUCCEEDED(MFGetAttributeRatio(cur, MF_MT_FRAME_RATE, &num, &den)) && num > 0 && den > 0) {
                double fps = std::clamp(double(num) / double(den), 5.0, 240.0);
                frameDurMs = 1000.0 / fps;
                sourceFps.store(int(lround(fps)), std::memory_order_relaxed);
            }
            UINT32 rs = 0;
            if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &rs)) && rs != 0)
                defStride = LONG(rs);
            else
                defStride = LONG(w) * 4;
            cur->Release();
        }
        if (w == 0 || h == 0 || w > 8192 || h > 8192) {
            safeRelease(reader);
            safeRelease(mgr);
            return false;
        }
        return true;
    }

    void runMfLoop() {
        IMFSourceReader *reader = nullptr;
        IMFDXGIDeviceManager *mgr = nullptr;
        ID3D11Texture2D *stagingTex[2] = {nullptr, nullptr};
        bool stagingReady[2] = {false, false};
        int stagingWriteIdx = 0;
        UINT32 stagingW = 0, stagingH = 0;
        std::vector<uint8_t> stagingRaw;
        bool gpuBindRt = false;
        bool isHw = false;
        UINT32 w = 0, h = 0;
        LONG defStride = 0;
        double frameDurMs = 33.333;
        auto generation = [] {
            GpuGuard lock(&compositor.gpuLock);
            return compositor.deviceGen;
        };
        uint32_t openedGen = 0;
        bool hwFallbackFromDeviceLost = false;
        uint32_t deviceLostFallbackGen = 0;

        bool native = nativeScene;
        NativeVideoBlit blit;
        auto releaseStaging = [&]() {
            safeRelease(stagingTex[0]);
            safeRelease(stagingTex[1]);
            stagingReady[0] = stagingReady[1] = false;
            stagingWriteIdx = 0;
            stagingW = stagingH = 0;
            std::vector<uint8_t>().swap(stagingRaw);
        };
        int consecutiveEos = 0;
        int consecutiveNull = 0;
        auto reopen = [&]() {
            blit.reset();
            releaseStaging();
            safeRelease(reader);
            safeRelease(mgr);
            EnterCriticalSection(&frameLock);
            safeRelease(gpuFrame);
            usingGpu = false;
            gpuGen = 0;
            LeaveCriticalSection(&frameLock);
            gpuBindRt = false;
            consecutiveEos = 0;
            consecutiveNull = 0;
            openedGen = generation();
            if (native) {
                if (openReader(reader, mgr, isHw, w, h, defStride, frameDurMs, true) &&
                    isHw && w == 1920 && (h == 1080 || h == 1088)) {
                    h = 1080;
                    return true;
                }
                safeRelease(reader);
                safeRelease(mgr);
                native = false;
            }
            return openReader(reader, mgr, isHw, w, h, defStride, frameDurMs, false);
        };
        if (!reopen()) {
            failedFlag.store(true);
            return;
        }

        LARGE_INTEGER qpcFreq{}, anchorQpc{};
        QueryPerformanceFrequency(&qpcFreq);
        bool hasAnchor = false;
        MediaCadence cadence;
        LONGLONG anchorPts = 0;
        uint64_t lastPreviewTick = 0;

        while (!stopFlag.load()) {
            // Handle GPU device-lost recovery seamlessly if compositor recreated D3D11 device.
            const uint32_t curGen = generation();
            if (isHw && openedGen != curGen) {
                bool compReady = false;
                {
                    GpuGuard lock(&compositor.gpuLock);
                    compReady = compositor.ready && !compositor.isDeviceLost();
                }
                if (compReady) {
                    if (!reopen()) {
                        failedFlag.store(true);
                        break;
                    }
                    hasAnchor = false;
                    cadence = {};
                } else {
                    // Compositor torn down (e.g. mid-TDR); wait up to ~5s for new device before temporary CPU fallback.
                    const uint64_t deadline = GetTickCount64() + 5000;
                    bool recovered = false;
                    while (!stopFlag.load() && GetTickCount64() < deadline) {
                        uint32_t gNow = 0;
                        bool readyNow = false;
                        {
                            GpuGuard lock(&compositor.gpuLock);
                            gNow = compositor.deviceGen;
                            readyNow = compositor.ready && !compositor.isDeviceLost();
                        }
                        if (gNow != openedGen && readyNow) {
                            recovered = true;
                            break;
                        }
                        waitMs(50);
                    }
                    if (stopFlag.load()) break;
                    if (recovered) {
                        if (!reopen()) {
                            failedFlag.store(true);
                            break;
                        }
                        hasAnchor = false;
                        cadence = {};
                    } else {
                        hwFallbackFromDeviceLost = true;
                        deviceLostFallbackGen = generation();
                        hardwareFailed = true;
                        native = false;
                        bool reopened = reopen();
                        hardwareFailed = false;
                        if (!reopened) {
                            failedFlag.store(true);
                            break;
                        }
                        hasAnchor = false;
                        cadence = {};
                    }
                }
            } else if (!isHw && hwFallbackFromDeviceLost && allowHardware && curGen != deviceLostFallbackGen) {
                // Re-attempt HW decode once compositor advances to a healthy new deviceGen.
                bool compReady = false;
                {
                    GpuGuard lock(&compositor.gpuLock);
                    compReady = compositor.ready && !compositor.isDeviceLost();
                }
                if (compReady) {
                    hwFallbackFromDeviceLost = false;
                    hardwareFailed = false;
                    native = nativeScene;
                    if (!reopen()) {
                        failedFlag.store(true);
                        break;
                    }
                    hasAnchor = false;
                    cadence = {};
                }
            }

            // Preview may close while Eco has already suspended decoding.
            if ((stagingTex[0] || stagingTex[1] || !stagingRaw.empty()) && !wantPreview.load()) {
                releaseStaging();
            }
            if (!stopFlag.load() && frameSeq.load() > 0 && pausedFlag.load()) {
                if (wakeEvent)
                    WaitForSingleObject(wakeEvent, INFINITE);
                else
                    Sleep(50);
                hasAnchor = false;
                cadence = {};
                continue;
            }

            DWORD si = 0, flags = 0;
            LONGLONG ts = 0;
            IMFSample *smp = nullptr;
            HRESULT hr = reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &si, &flags, &ts, &smp);
            if (FAILED(hr)) {
                safeRelease(smp);
                // If hardware reader hit a transient D3D device-lost during TDR/Alt+Tab, poll up to ~5s
                // for compositor recovery without poisoning hardwareFailed permanently.
                bool lost = false;
                if (isHw) {
                    GpuGuard lock(&compositor.gpuLock);
                    lost = !compositor.ready || compositor.isDeviceLost(hr);
                }
                if (lost) {
                    const uint64_t deadline = GetTickCount64() + 5000;
                    bool recovered = false;
                    while (!stopFlag.load() && GetTickCount64() < deadline) {
                        uint32_t gNow = 0;
                        bool readyNow = false;
                        {
                            GpuGuard lock(&compositor.gpuLock);
                            gNow = compositor.deviceGen;
                            readyNow = compositor.ready && !compositor.isDeviceLost();
                        }
                        if (gNow != openedGen && readyNow) {
                            recovered = true;
                            break;
                        }
                        waitMs(50);
                    }
                    if (stopFlag.load()) break;
                    if (recovered) continue;
                    // Still lost after ~5s wait: temporary CPU fallback without poisoning hardwareFailed.
                    hwFallbackFromDeviceLost = true;
                    deviceLostFallbackGen = generation();
                    hardwareFailed = true;
                    native = false;
                    bool reopened = reopen();
                    hardwareFailed = false;
                    if (reopened) {
                        hasAnchor = false;
                        cadence = {};
                        continue;
                    }
                    failedFlag.store(true);
                    break;
                }
                // Fall back once per path: native NV12 -> MF ARGB -> CPU.
                if (isHw) {
                    if (native) native = false;
                    else hardwareFailed = true;
                    if (reopen()) {
                        hasAnchor = false;
                        cadence = {};
                        continue;
                    }
                }
                failedFlag.store(true);
                break;
            }

            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
                IMFMediaType *cur = nullptr;
                GUID type{};
                UINT32 nw = 0, nh = 0;
                LONG newStride = 0;
                bool gotType = false;
                if (SUCCEEDED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &cur)) && cur) {
                    if (SUCCEEDED(MFGetAttributeSize(cur, MF_MT_FRAME_SIZE, &nw, &nh))) {
                        gotType = true;
                        cur->GetGUID(MF_MT_SUBTYPE, &type);
                        UINT32 rs = 0;
                        if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &rs)) && rs != 0)
                            newStride = LONG(rs);
                        else
                            newStride = LONG(nw) * 4;
                        UINT32 num = 30, den = 1;
                        if (SUCCEEDED(MFGetAttributeRatio(cur, MF_MT_FRAME_RATE, &num, &den)) && num > 0 && den > 0) {
                            double fps = std::clamp(double(num) / double(den), 5.0, 240.0);
                            frameDurMs = 1000.0 / fps;
                            sourceFps.store(int(lround(fps)), std::memory_order_relaxed);
                        }
                    }
                    cur->Release();
                }
                if (!gotType || nw == 0 || nh == 0 || nw > 8192 || nh > 8192) {
                    safeRelease(smp);
                    if (native) {
                        native = false;
                        if (reopen()) {
                            hasAnchor = false;
                            cadence = {};
                            continue;
                        }
                    }
                    failedFlag.store(true);
                    break;
                }
                w = nw;
                h = nh;
                defStride = newStride;
                if (native) {
                    if (type == MFVideoFormat_NV12 && w == 1920 && (h == 1080 || h == 1088)) {
                        h = 1080;
                    } else {
                        safeRelease(smp);
                        native = false;
                        if (!reopen()) { failedFlag.store(true); break; }
                        hasAnchor = false;
                        cadence = {};
                        continue;
                    }
                }
            }

            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                safeRelease(smp);
                if (++consecutiveEos >= 3) {
                    failedFlag.store(true);
                    break;
                }
                PROPVARIANT pos;
                PropVariantInit(&pos);
                pos.vt = VT_I8;
                pos.hVal.QuadPart = 0;
                HRESULT hrSeek = reader->SetCurrentPosition(GUID_NULL, pos);
                PropVariantClear(&pos);
                cadence = {};
                hasAnchor = false;
                if (FAILED(hrSeek)) {
                    waitMs(DWORD(50 * consecutiveEos));
                    if (consecutiveEos >= 2) {
                        failedFlag.store(true);
                        break;
                    }
                } else if (consecutiveEos > 1) {
                    waitMs(50);
                }
                continue;
            }

            if (!smp) {
                if (++consecutiveNull > 4) waitMs(16);
                if (consecutiveNull >= 64) {
                    failedFlag.store(true);
                    break;
                }
                continue;
            }
            consecutiveEos = 0;
            consecutiveNull = 0;
            decodedFrames.fetch_add(1, std::memory_order_relaxed);

            // Real-time 1.0x frame pacing based on sample PTS (100ns units).
            LARGE_INTEGER nowQpc{};
            QueryPerformanceCounter(&nowQpc);
            if (!hasAnchor) {
                anchorQpc = nowQpc;
                anchorPts = ts;
                hasAnchor = true;
            } else if (ts > anchorPts) {
                double targetMs = double(ts - anchorPts) / 10000.0;
                double elapsedMs = double(nowQpc.QuadPart - anchorQpc.QuadPart) * 1000.0 / double(qpcFreq.QuadPart);
                double wait = targetMs - elapsedMs;
                if (wait > 1.5 && wait < 500.0) {
                    waitMs(DWORD(wait));
                    if (stopFlag.load()) {
                        smp->Release();
                        break;
                    }
                } else if (wait >= 500.0) {
                    // Large forward PTS jump (VFR / discontinuity): sleep one nominal frame and re-anchor.
                    waitMs(DWORD(std::clamp(frameDurMs, 4.0, 100.0)));
                    if (stopFlag.load()) {
                        smp->Release();
                        break;
                    }
                    QueryPerformanceCounter(&anchorQpc);
                    anchorPts = ts;
                } else if (wait < -250.0) {
                    // Resync clock after hiccup or sleep
                    anchorQpc = nowQpc;
                    anchorPts = ts;
                }
            } else {
                waitMs(DWORD(std::clamp(frameDurMs, 4.0, 100.0)));
                if (stopFlag.load()) {
                    smp->Release();
                    break;
                }
            }

            if (!cadence.accept(ts, maxFps.load())) {
                smp->Release();
                continue;
            }

            // Copy the newest frame for the compositor
            bool stored = false, staleDevice = false;
            bool needPreview = wantPreview.load() && (GetTickCount64() - lastPreviewTick >= 30 || frameSeq.load() == 0);

            if (isHw) {
                int mapIdx = -1;
                UINT32 mapW = 0, mapH = 0;
                IMFMediaBuffer *buf = nullptr;
                if (SUCCEEDED(smp->GetBufferByIndex(0, &buf)) && buf) {
                    IMFDXGIBuffer *db = nullptr;
                    if (SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(&db))) && db) {
                        ID3D11Texture2D *srcTex = nullptr;
                        UINT subIdx = 0;
                        db->GetSubresourceIndex(&subIdx);
                        if (SUCCEEDED(db->GetResource(IID_PPV_ARGS(&srcTex))) && srcTex) {
                            D3D11_TEXTURE2D_DESC sd{};
                            srcTex->GetDesc(&sd);
                            const bool isRgbx = !native && sd.Format == DXGI_FORMAT_B8G8R8X8_UNORM;
                            const bool fmtOk = native
                                ? (sd.Format == DXGI_FORMAT_NV12)
                                : (sd.Format == DXGI_FORMAT_B8G8R8A8_UNORM || isRgbx);
                            if (fmtOk && sd.Width >= w && sd.Height >= h) {
                                const bool needRt = native || isRgbx;
                                {
                                    GpuGuard frame(&frameLock);
                                    GpuGuard gpu(&compositor.gpuLock);
                                    if (!compositor.ready || !compositor.dev || !compositor.ctx ||
                                        openedGen != compositor.deviceGen) {
                                        // Discard the old device's sample. Reopen on the next iteration.
                                        staleDevice = true;
                                    } else if (!gpuFrame || vidW != int(w) || vidH != int(h) ||
                                               gpuGen != openedGen || gpuBindRt != needRt) {
                                        blit.reset();
                                        safeRelease(gpuFrame);
                                        D3D11_TEXTURE2D_DESC td{};
                                        td.Width = w;
                                        td.Height = h;
                                        td.MipLevels = 1;
                                        td.ArraySize = 1;
                                        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                                        td.SampleDesc.Count = 1;
                                        td.Usage = D3D11_USAGE_DEFAULT;
                                        td.BindFlags = needRt ? D3D11_BIND_RENDER_TARGET : D3D11_BIND_SHADER_RESOURCE;
                                        compositor.dev->CreateTexture2D(&td, nullptr, &gpuFrame);
                                        gpuGen = openedGen;
                                        gpuBindRt = needRt;
                                    }
                                    if (!staleDevice && gpuFrame) {
                                        D3D11_BOX sbox{0, 0, 0, w, h, 1};
                                        if (native) {
                                            stored = blit.convert(srcTex, subIdx, gpuFrame, sourceFps.load());
                                        } else if (isRgbx) {
                                            stored = blit.convert(srcTex, subIdx, gpuFrame, sourceFps.load(),
                                                                  w, h, true);
                                        } else {
                                            compositor.ctx->CopySubresourceRegion(
                                                gpuFrame, 0, 0, 0, 0, srcTex, subIdx, &sbox);
                                            stored = true;
                                        }
                                        // Enqueue non-blocking GPU->staging copy into ping-pong slot; map previous slot outside frameLock.
                                        if (stored && needPreview && wantPreview.load()) {
                                            if (!stagingTex[0] || !stagingTex[1] || stagingW != w || stagingH != h) {
                                                releaseStaging();
                                                D3D11_TEXTURE2D_DESC st{};
                                                st.Width = w;
                                                st.Height = h;
                                                st.MipLevels = 1;
                                                st.ArraySize = 1;
                                                st.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                                                st.SampleDesc.Count = 1;
                                                st.Usage = D3D11_USAGE_STAGING;
                                                st.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                                                if (SUCCEEDED(compositor.dev->CreateTexture2D(&st, nullptr, &stagingTex[0])) &&
                                                    SUCCEEDED(compositor.dev->CreateTexture2D(&st, nullptr, &stagingTex[1]))) {
                                                    stagingW = w;
                                                    stagingH = h;
                                                } else {
                                                    releaseStaging();
                                                }
                                            }
                                            if (stagingTex[stagingWriteIdx]) {
                                                compositor.ctx->CopySubresourceRegion(
                                                    stagingTex[stagingWriteIdx], 0, 0, 0, 0, gpuFrame, 0, &sbox);
                                                stagingReady[stagingWriteIdx] = true;
                                                const int readIdx = stagingWriteIdx ^ 1;
                                                if (stagingReady[readIdx] && stagingTex[readIdx]) {
                                                    mapIdx = readIdx;
                                                    mapW = w;
                                                    mapH = h;
                                                }
                                                stagingWriteIdx = readIdx;
                                            }
                                        }
                                        usingGpu = stored;
                                        vidW = int(w);
                                        vidH = int(h);
                                    }
                                }

                                // Non-blocking readback of the previous ping-pong staging slot outside frameLock,
                                // releasing gpuLock before CPU downsampling.
                                if (mapIdx >= 0 && !staleDevice && wantPreview.load()) {
                                    bool gotRaw = false;
                                    {
                                        GpuGuard gpu(&compositor.gpuLock);
                                        if (compositor.ready && compositor.ctx && openedGen == compositor.deviceGen &&
                                            stagingTex[mapIdx] && stagingW == mapW && stagingH == mapH) {
                                            D3D11_MAPPED_SUBRESOURCE map{};
                                            HRESULT mhr = compositor.ctx->Map(
                                                stagingTex[mapIdx], 0, D3D11_MAP_READ,
                                                D3D11_MAP_FLAG_DO_NOT_WAIT, &map);
                                            if (SUCCEEDED(mhr) && map.pData) {
                                                const size_t rowBytes = size_t(mapW) * 4;
                                                const size_t totalBytes = rowBytes * size_t(mapH);
                                                if (map.RowPitch >= rowBytes) {
                                                    stagingRaw.resize(totalBytes);
                                                    const auto *srcRows = static_cast<const uint8_t *>(map.pData);
                                                    if (map.RowPitch == rowBytes) {
                                                        memcpy(stagingRaw.data(), srcRows, totalBytes);
                                                    } else {
                                                        for (UINT32 y = 0; y < mapH; ++y) {
                                                            memcpy(stagingRaw.data() + size_t(y) * rowBytes,
                                                                   srcRows + size_t(y) * size_t(map.RowPitch),
                                                                   rowBytes);
                                                        }
                                                    }
                                                    gotRaw = true;
                                                }
                                                compositor.ctx->Unmap(stagingTex[mapIdx], 0);
                                                stagingReady[mapIdx] = false;
                                            } else if (mhr != DXGI_ERROR_WAS_STILL_DRAWING) {
                                                stagingReady[mapIdx] = false;
                                            }
                                        }
                                    }
                                    if (gotRaw && wantPreview.load()) {
                                        std::vector<uint8_t> localPreview;
                                        int lpW = 0, lpH = 0;
                                        downsampleBgraOpaqueScan0(stagingRaw.data(), int(mapW) * 4, int(mapW), int(mapH),
                                                                  localPreview, lpW, lpH, 1280);
                                        if (lpW > 0 && lpH > 0 && !localPreview.empty()) {
                                            GpuGuard frame(&frameLock);
                                            if (wantPreview.load()) {
                                                previewPx.swap(localPreview);
                                                previewW = lpW;
                                                previewH = lpH;
                                                previewSeq = frameSeq.load() + 1;
                                                lastPreviewTick = GetTickCount64();
                                            }
                                        }
                                    }
                                }
                            }
                            srcTex->Release();
                        }
                        db->Release();
                    }
                    buf->Release();
                }
            }

            if (staleDevice) {
                smp->Release();
                continue;
            }
            // A raw NV12 buffer must never enter the packed RGB fallback.
            if (native && !stored) {
                smp->Release();
                native = false;
                if (!reopen()) { failedFlag.store(true); break; }
                hasAnchor = false;
                cadence = {};
                continue;
            }
            if (!stored) {
                IMFMediaBuffer *buf = nullptr;
                if (SUCCEEDED(smp->ConvertToContiguousBuffer(&buf)) && buf) {
                    IMF2DBuffer *b2d = nullptr;
                    BYTE *ptr = nullptr;
                    const uint8_t *scan0 = nullptr;
                    LONG pitch = defStride;
                    bool locked = false;
                    if (SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(&b2d))) && b2d) {
                        if (SUCCEEDED(b2d->Lock2D(&ptr, &pitch)) && ptr) {
                            locked = true;
                            const uint64_t absPitch = pitch < 0 ? uint64_t(-int64_t(pitch)) : uint64_t(pitch);
                            if (absPitch >= uint64_t(w) * 4) scan0 = ptr;
                        }
                    } else {
                        DWORD ml = 0, cl = 0;
                        if (SUCCEEDED(buf->Lock(&ptr, &ml, &cl)) && ptr) {
                            locked = true;
                            const uint64_t absStride =
                                defStride < 0 ? uint64_t(-int64_t(defStride)) : uint64_t(defStride);
                            if (absStride >= uint64_t(w) * 4 && uint64_t(cl) >= absStride * uint64_t(h)) {
                                scan0 = defStride < 0 ? (ptr + int64_t(absStride) * int64_t(h - 1)) : ptr;
                                pitch = defStride;
                            }
                        }
                    }
                    if (locked) {
                        if (scan0) {
                            std::vector<uint8_t> localPreview;
                            int lpW = 0, lpH = 0;
                            if (needPreview && wantPreview.load()) {
                                downsampleBgraOpaqueScan0(scan0, int(pitch), int(w), int(h),
                                                          localPreview, lpW, lpH, 1280);
                            }
                            EnterCriticalSection(&frameLock);
                            usingGpu = false;
                            vidW = int(w);
                            vidH = int(h);
                            if (!previewOnly) {
                                cpuPixels.resize(size_t(w) * size_t(h) * 4);
                                copyBgrxToBgraOpaqueScan0(scan0, int(pitch), cpuPixels.data(), int(w), int(h));
                            }
                            if (lpW > 0 && lpH > 0 && !localPreview.empty() && wantPreview.load()) {
                                previewPx.swap(localPreview);
                                previewW = lpW;
                                previewH = lpH;
                                previewSeq = frameSeq.load() + 1;
                                lastPreviewTick = GetTickCount64();
                            }
                            stored = true;
                            LeaveCriticalSection(&frameLock);
                        }
                        if (b2d)
                            b2d->Unlock2D();
                        else
                            buf->Unlock();
                    }
                    safeRelease(b2d);
                    buf->Release();
                }
            }

            smp->Release();
            if (stored) {
                publishedFrames.fetch_add(1, std::memory_order_relaxed);
                frameSeq.fetch_add(1);
            }
        }

        blit.reset();
        releaseStaging();
        safeRelease(reader);
        safeRelease(mgr);
    }
};

// High-level video wallpaper slot manager + async ffmpeg converter + VideoBridge for Teto Desk 2.3.
struct VideoManager {
    struct PendingConvert {
        uint64_t gen = 0;
        bool valid = false;
        bool ok = false;
        wstring srcPath;
        wstring outPath;
        wstring error;
        Pic poster;
    };

    LiveVideo desk;
    LiveVideo uiPreview{true};
    Pic posters[BG_SLOTS+1];
    wstring posterSrc[BG_SLOTS+1];
    wstring extractedPaths[BUILTIN_BG];
    bool extractedChecked[BUILTIN_BG]{};

    // Non-blocking background ffmpeg conversion state
    std::mutex convertLock;
    HANDLE convertThread = nullptr;
    HANDLE convertProc = nullptr;
    std::atomic<bool> convertingFlag{false};
    std::atomic<bool> convertCancel{false};
    std::atomic<uint64_t> convertGen{0};
    wstring convertStatusText;
    PendingConvert pendingConvert;
    wstring failedNativePath;
    wstring deskFailPath;
    Ticks deskFailRetryAt = 0;
    int deskFailRetries = 0;

    void clearDeskFailure() {
        deskFailRetries = 0;
        deskFailRetryAt = 0;
        deskFailPath.clear();
        if (desk.failedFlag.load()) desk.close();
    }

    wstring exeDir() const { return videoExeDir(); }

    wstring extractDir() const {
        if (testing) {
            wchar_t tmp[MAX_PATH]{};
            GetTempPathW(MAX_PATH, tmp);
            wstring d = wstring(tmp) + L"TetoDesk_qa_wallpapers";
            CreateDirectoryW(d.c_str(), nullptr);
            return d;
        }
        wstring d = folder + L"\\wallpapers";
        CreateDirectoryW(d.c_str(), nullptr);
        return d;
    }

    // UI thread only. Revalidate external files periodically, not on every paint and WM_TIMER.
    struct PathCache { wstring path; Ticks next=0; };
    PathCache cache[BG_SLOTS+1];
    wstring customKey[2];
    wstring resolveSlotPath(int slot) {
        if (slot < 0 || slot > wallLib::deskSlot) return L"";
        auto &entry=cache[slot];
        Ticks n=now();
        if (slot>=CUSTOM_BG && wallLib::pathFor(slot)!=customKey[slot-CUSTOM_BG]) {
            entry.next=0;
            customKey[slot-CUSTOM_BG]=wallLib::pathFor(slot);
        }
        if (n>=entry.next) {
            entry.path=probeSlot(slot);
            entry.next=n+1000;
        }
        return entry.path;
    }
    wstring probeSlot(int slot) {
        if (slot < 0 || slot > wallLib::deskSlot) return L"";
        if (slot >= CUSTOM_BG) {
            const auto &file=wallLib::pathFor(slot);
            if (file.empty() || !isVideoFile(file)) return L"";
            if (!isGifFile(file)) {
                wstring cached=videoCachePathFor(file);
                if (!cached.empty() && PathFileExistsW(cached.c_str())) return cached;
            }
            if (slot==CUSTOM_BG && !failedNativePath.empty() && _wcsicmp(failedNativePath.c_str(),file.c_str())==0)
                return L"";
            return PathFileExistsW(file.c_str()) ? file : L"";
        }
        // 1. Local override alongside exe: <exeDir>\Art\Live<slot+1>.mp4
        wstring local = exeDir() + L"\\Art\\Live" + num(slot + 1) + L".mp4";
        if (PathFileExistsW(local.c_str())) return local;

        // 2. Embedded single-EXE RCDATA resource 201 + slot
        if (!extractedChecked[slot]) {
            extractedChecked[slot] = true;
            Data d = resource(201 + slot);
            if (d.ptr && d.len > 0) {
                wstring target = extractDir() + L"\\live_" + num(slot + 1) + L".mp4";
                WIN32_FILE_ATTRIBUTE_DATA fad{};
                bool same = GetFileAttributesExW(target.c_str(), GetFileExInfoStandard, &fad) &&
                            fad.nFileSizeHigh == 0 && fad.nFileSizeLow == d.len;
                if (same || writeData(target, d)) extractedPaths[slot] = target;
            }
        }
        if (!extractedPaths[slot].empty() && PathFileExistsW(extractedPaths[slot].c_str()))
            return extractedPaths[slot];
        return L"";
    }

    bool isBundled(int slot, const wstring &path) const {
        return slot >= 0 && slot < BUILTIN_BG && !path.empty() && path == extractedPaths[slot];
    }

    bool hasVideo(int slot) { return !resolveSlotPath(slot).empty(); }

    bool isConverting() const { return convertingFlag.load(); }

    // The converter can be done while its completion message is still queued.
    bool customImportPending() {
        std::lock_guard<std::mutex> g(convertLock);
        return convertingFlag.load() || pendingConvert.valid;
    }

    // The imported media belongs to the user. Release only our in-memory references.
    void forgetCustom(bool desktop, bool preview) {
        if (desktop) desk.close();
        if (preview) uiPreview.close();
        posters[CUSTOM_BG].reset();
        posterSrc[CUSTOM_BG].clear();
        cache[CUSTOM_BG] = {};
        customKey[0].clear();
        if (desktop) {
            posters[wallLib::deskSlot].reset();
            posterSrc[wallLib::deskSlot].clear();
            cache[wallLib::deskSlot] = {};
            customKey[1].clear();
        }
        failedNativePath.clear();
    }

    wstring convertStatus() {
        std::lock_guard<std::mutex> g(convertLock);
        return convertStatusText;
    }

    Bitmap *posterFrame(int slot) {
        if (slot < 0 || slot > wallLib::deskSlot) return nullptr;
        wstring vp = resolveSlotPath(slot);
        if (vp.empty()) return nullptr;
        if (posters[slot] && posterSrc[slot] == vp) return posters[slot].get();
        posterSrc[slot] = vp;
        // Packaged stills do not need a separate decoder for every tile in the gallery.
        if (slot < BUILTIN_BG && vp == extractedPaths[slot])
            posters[slot] = fromData(resource(101 + slot), 900);
        else
            posters[slot] = extractVideoPoster(vp, 900);
        if (!posters[slot] && slot == CUSTOM_BG && !isGifFile(vp) && vp == p.custom) {
            failedNativePath = p.custom;
            cache[CUSTOM_BG].next=0;
        }
        if (!posters[slot] && slot < BUILTIN_BG) posters[slot] = fromData(resource(101 + slot), 900);
        return posters[slot].get();
    }

    Bitmap *cachedFrame(int slot) {
        if (slot < 0 || slot > wallLib::deskSlot) return nullptr;
        wstring path = resolveSlotPath(slot);
        if (path.empty()) return nullptr;
        if (desk.isOpen() && desk.path == path) {
            if (auto *frame = desk.getPreviewBitmap()) return frame;
        }
        if (uiPreview.isOpen() && uiPreview.path == path) {
            if (auto *frame = uiPreview.getPreviewBitmap()) return frame;
        }
        return posterSrc[slot] == path ? posters[slot].get() : nullptr;
    }

    Bitmap *liveFrame(int slot) {
        if (slot < 0 || slot > wallLib::deskSlot) return nullptr;
        wstring vp = resolveSlotPath(slot);
        if (vp.empty()) return nullptr;
        // Reuse desktop player directly if it's already decoding this exact video!
        if (desk.isOpen() && desk.path == vp) {
            if (auto *bm = desk.getPreviewBitmap()) return bm;
            return posterFrame(slot);
        }
        // A crossfade paints two sources. Only sync() may switch the preview decoder.
        if (uiPreview.isOpen() && uiPreview.path == vp) {
            if (auto *bm = uiPreview.getPreviewBitmap()) return bm;
        }
        return posterFrame(slot);
    }

    bool cancelConversion(DWORD wait=INFINITE) {
        convertCancel.store(true);
        HANDLE th = nullptr;
        {
            std::lock_guard<std::mutex> g(convertLock);
            if (convertProc) TerminateProcess(convertProc,1);
            th = convertThread;
        }
        if (th) {
            if (WaitForSingleObject(th, wait)!=WAIT_OBJECT_0) return false;
            std::lock_guard<std::mutex> g(convertLock);
            convertThread = nullptr;
            CloseHandle(th);
        }
        convertingFlag.store(false);
        {
            std::lock_guard<std::mutex> g(convertLock);
            convertStatusText.clear();
        }
        return true;
    }

    bool convertVideoAsync(const wstring &srcPath, const wstring &ffmpegPath) {
        if (srcPath.empty() || ffmpegPath.empty()) return false;
        if (!cancelConversion(80)) {
            notify(tr(L"Завершается предыдущая конвертация. Повторите импорт.",L"Previous conversion is closing. Try importing again."));
            return false;
        }

        uint64_t myGen = convertGen.fetch_add(1) + 1;
        convertCancel.store(false);
        convertingFlag.store(true);
        wstring outPath = videoCachePathFor(srcPath);
        wstring shortName = srcPath;
        if (auto sl = shortName.find_last_of(L"\\/"); sl != wstring::npos) shortName.erase(0, sl + 1);
        {
            std::lock_guard<std::mutex> g(convertLock);
            convertStatusText = tr(L"Конвертация ", L"Converting ") + shortName + L"…";
            pendingConvert = PendingConvert{};
        }

        struct Job {
            VideoManager *mgr;
            uint64_t gen;
            wstring src, out, ffmpeg;
        };
        auto *job = new Job{this, myGen, srcPath, outPath, ffmpegPath};
        HANDLE th = CreateThread(
            nullptr, 0,
            [](LPVOID raw) -> DWORD {
                unique_ptr<Job> j(static_cast<Job *>(raw));
                HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                wstring tmpOut = j->out + L".part.mp4";
                DeleteFileW(tmpOut.c_str());

                SYSTEM_INFO sysInfo{};
                GetSystemInfo(&sysInfo);
                int maxThreads = clamp(int(sysInfo.dwNumberOfProcessors / 2), 1, 4);
                wstring cmd = L"\"" + j->ffmpeg +
                              L"\" -y -hide_banner -loglevel error -threads " + num(maxThreads) +
                              L" -i \"" + j->src +
                              L"\" -an -c:v libx264 -preset veryfast -crf 20 -pix_fmt yuv420p"
                              L" -vf \"scale='if(gt(iw,1920),1920,iw)':'if(gt(ih,1080),1080,ih)':"
                              L"force_original_aspect_ratio=decrease,scale=trunc(iw/2)*2:trunc(ih/2)*2\""
                              L" -movflags +faststart \"" + tmpOut + L"\"";

                STARTUPINFOW si{};
                si.cb = sizeof(si);
                PROCESS_INFORMATION pi{};
                bool ok = false;
                wstring err;
                if (CreateProcessW(j->ffmpeg.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                                   CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
                    {
                        std::lock_guard<std::mutex> g(j->mgr->convertLock);
                        j->mgr->convertProc = pi.hProcess;
                        if (j->mgr->convertCancel.load()) TerminateProcess(pi.hProcess,1);
                    }
                    WaitForSingleObject(pi.hProcess, 180000);
                    DWORD exitCode = 1;
                    GetExitCodeProcess(pi.hProcess, &exitCode);
                    if (exitCode == STILL_ACTIVE) {
                        TerminateProcess(pi.hProcess, 1);
                        WaitForSingleObject(pi.hProcess, 2000);
                        err = tr(L"Превышено время конвертации видео", L"Conversion timed out");
                    }
                    {
                        std::lock_guard<std::mutex> g(j->mgr->convertLock);
                        if (j->mgr->convertProc == pi.hProcess) j->mgr->convertProc = nullptr;
                    }
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);

                    if (!j->mgr->convertCancel.load() && exitCode == 0 && PathFileExistsW(tmpOut.c_str())) {
                        if (MoveFileExW(tmpOut.c_str(), j->out.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                            ok = true;
                        } else {
                            err = tr(L"Не удалось сохранить сконвертированное видео", L"Could not save converted video");
                        }
                    } else if (err.empty() && !j->mgr->convertCancel.load()) {
                        err = tr(L"ffmpeg не смог декодировать файл", L"ffmpeg could not decode this file");
                    }
                } else {
                    err = tr(L"Не удалось запустить ffmpeg", L"Could not start ffmpeg");
                }
                if (!ok) DeleteFileW(tmpOut.c_str());

                Pic poster;
                if (ok && !j->mgr->convertCancel.load()) {
                    poster = extractVideoPoster(j->out, 900);
                    if (!poster) {
                        ok = false;
                        err = tr(L"Конвертированное видео не открывается Media Foundation", L"Media Foundation could not open converted video");
                        DeleteFileW(j->out.c_str());
                    } else {
                        pruneVideoCache(j->out);
                    }
                }

                bool cancelled = j->mgr->convertCancel.load() || j->gen != j->mgr->convertGen.load();
                {
                    std::lock_guard<std::mutex> g(j->mgr->convertLock);
                    if (!cancelled) {
                        j->mgr->pendingConvert.gen = j->gen;
                        j->mgr->pendingConvert.valid = true;
                        j->mgr->pendingConvert.ok = ok;
                        j->mgr->pendingConvert.srcPath = j->src;
                        j->mgr->pendingConvert.outPath = j->out;
                        j->mgr->pendingConvert.error = err;
                        j->mgr->pendingConvert.poster = std::move(poster);
                    }
                    if (j->gen == j->mgr->convertGen.load()) {
                        j->mgr->convertStatusText.clear();
                        j->mgr->convertingFlag.store(false);
                    }
                }
                if (!cancelled) {
                    if (mainWnd && IsWindow(mainWnd)) {
                        PostMessageW(mainWnd, wmVideoReady, ok ? 1 : 0, LPARAM(j->gen));
                    }
                }
                if (SUCCEEDED(hrCom)) CoUninitialize();
                return 0;
            },
            job, 0, nullptr);

        if (!th) {
            delete job;
            convertingFlag.store(false);
            std::lock_guard<std::mutex> g(convertLock);
            convertStatusText.clear();
            return false;
        }
        {
            std::lock_guard<std::mutex> g(convertLock);
            convertThread = th;
        }
        notify(tr(L"Конвертация видео для аппаратного декодера…", L"Converting for hardware decoding…"), 7000);
        return true;
    }

    int importAnyVideo(const wstring &filePath) {
        if (filePath.empty() || !isVideoFile(filePath) || !PathFileExistsW(filePath.c_str())) {
            notify(tr(L"Не удалось найти видеофайл", L"Video not found"));
            return VID_FAILED;
        }
        failedNativePath.clear();
        cache[CUSTOM_BG].next=0;

        // 1. Native multi-frame animated GIF (zero external tools required).
        if (isGifFile(filePath)) {
            auto poster = extractVideoPoster(filePath, 900);
            if (!poster) {
                notify(tr(L"Не удалось открыть GIF-файл", L"Could not open GIF"));
                return VID_FAILED;
            }
            p.custom = filePath;
            posters[CUSTOM_BG] = std::move(poster);
            posterSrc[CUSTOM_BG] = filePath;
            thumb[CUSTOM_BG].reset();
            notify(tr(L"GIF-обои загружены", L"GIF wallpaper loaded"));
            return VID_READY;
        }

        // 2. Check content-addressed VideoCache hit first (instant reload of previously converted files).
        wstring cached = videoCachePathFor(filePath);
        if (!cached.empty() && PathFileExistsW(cached.c_str())) {
            if (auto poster = extractVideoPoster(cached, 900)) {
                touchVideoCacheFile(cached);
                p.custom = filePath;
                posters[CUSTOM_BG] = std::move(poster);
                posterSrc[CUSTOM_BG] = cached;
                thumb[CUSTOM_BG].reset();
                notify(tr(L"Видео загружено", L"Video loaded"));
                return VID_READY;
            }
            DeleteFileW(cached.c_str());
        }

        // 3. Try native Windows Media Foundation hardware decode directly (instant for MP4/MOV/WMV/M4V
        //    and any MKV/WEBM/AVI whose codec is supported by installed Windows codecs).
        if (auto poster = extractVideoPoster(filePath, 900)) {
            p.custom = filePath;
            posters[CUSTOM_BG] = std::move(poster);
            posterSrc[CUSTOM_BG] = filePath;
            thumb[CUSTOM_BG].reset();
            notify(tr(L"Видео загружено", L"Video loaded"));
            return VID_READY;
        }

        // 4. Unsupported container/codec -> background H.264 MP4 transcoding via ffmpeg into VideoCache.
        wstring ffmpeg = findFfmpegExe();
        if (ffmpeg.empty()) {
            notify(tr(L"Формат не поддерживается Windows — установите ffmpeg (winget install Gyan.FFmpeg)", L"Unsupported format. Install ffmpeg (winget install Gyan.FFmpeg)"), 5500);
            return VID_FAILED;
        }
        if (convertVideoAsync(filePath, ffmpeg)) return VID_CONVERTING;
        notify(tr(L"Не удалось запустить конвертацию видео", L"Could not start conversion"));
        return VID_FAILED;
    }

    bool openCustom(const wstring &filePath) {
        if (importAnyVideo(filePath) != VID_READY) return false;
        choice = CUSTOM_BG;
        return true;
    }

    bool onVideoReady(WPARAM wp, LPARAM lp) {
        PendingConvert done;
        {
            std::lock_guard<std::mutex> g(convertLock);
            if (!pendingConvert.valid) return false;
            if (lp && uint64_t(lp) != pendingConvert.gen) return false;
            done = std::move(pendingConvert);
            pendingConvert = PendingConvert{};
        }
        if (!done.ok || !wp || done.outPath.empty() || !PathFileExistsW(done.outPath.c_str())) {
            notify(done.error.empty() ? tr(L"Не удалось сконвертировать видео", L"Video conversion failed") : done.error, 5000);
            return false;
        }
        failedNativePath.clear();
        cache[CUSTOM_BG].next=0;
        wallLib::thumbs.clear();
        if (p.custom!=done.srcPath || wallLib::find(done.srcPath)<0) return false;
        posters[CUSTOM_BG] = std::move(done.poster);
        posterSrc[CUSTOM_BG] = done.outPath;
        thumb[CUSTOM_BG].reset();
        notify(tr(L"Видео готово к просмотру", L"Video ready for preview"));
        return true;
    }

    void sync(bool deskActive, int deskSlot, bool deskPaused,
              bool previewActive, int previewSlot, bool previewPaused,
              bool deskAllowHw = true) {
        diagnostics::Scope trace(diagnostics::Phase::VideoSync);
        wstring deskPath = deskActive ? resolveSlotPath(deskSlot) : L"";
        wstring prevPath = previewActive ? resolveSlotPath(previewSlot) : L"";

        desk.setMaxFps(displays::fps());
        uiPreview.setMaxFps(std::min(displays::fps(), 30));

        if (!deskPath.empty()) {
            bool sameAsPreview = !prevPath.empty() && prevPath == deskPath;
            desk.setWantPreview(sameAsPreview);
            bool effectiveDeskPause = sameAsPreview ? (deskPaused && previewPaused) : deskPaused;
            if (deskFailPath != deskPath) {
                deskFailPath = deskPath;
                deskFailRetries = 0;
                deskFailRetryAt = 0;
            }
            bool allowRetry = false;
            if (desk.failedFlag.load() && desk.path == deskPath) {
                Ticks curT = now();
                if (deskFailRetries < 3) {
                    if (!deskFailRetryAt) deskFailRetryAt = curT + 1200;
                    else if (curT >= deskFailRetryAt) {
                        ++deskFailRetries;
                        deskFailRetryAt = 0;
                        allowRetry = true;
                    }
                }
            }
            // Do not guess the crop or color space of external video, including Art overrides.
            const bool bundled = isBundled(deskSlot, deskPath);
            const bool wantNative = bundled && deskAllowHw && !desk.previewOnly;
            if (allowRetry || !(desk.failedFlag.load() && desk.path == deskPath &&
                                desk.allowHardware == deskAllowHw && desk.nativeScene == wantNative)) {
                if (allowRetry || !desk.isOpen() || desk.path != deskPath ||
                    desk.allowHardware != deskAllowHw || desk.nativeScene != wantNative) {
                    desk.open(deskPath, deskAllowHw, effectiveDeskPause, bundled);
                } else {
                    desk.setPaused(effectiveDeskPause);
                }
            }
        } else {
            if (desk.thread) desk.close();
        }

        if (!prevPath.empty() && prevPath != deskPath) {
            uiPreview.setWantPreview(true);
            if (!(uiPreview.failedFlag.load() && uiPreview.path == prevPath)) {
                if (!uiPreview.isOpen() || uiPreview.path != prevPath) {
                    uiPreview.open(prevPath, false, previewPaused);
                } else {
                    uiPreview.setPaused(previewPaused);
                }
            }
        } else {
            if (uiPreview.thread) uiPreview.close();
        }
    }

    void shutdown() {
        wallLib::thumbs.stop();
        cancelConversion();
        desk.close(INFINITE);
        uiPreview.close(INFINITE);
        pendingConvert = PendingConvert{};
        for (auto &ps : posters) ps.reset();
        for (auto &s : posterSrc) s.clear();
        failedNativePath.clear();
        cache[CUSTOM_BG].next=0;
        videoRuntime.shutdown();
    }
};

inline VideoManager videoMgr;

inline void attachVideoBridge() {
    videoBridge.hasVideo = [](int slot) -> bool { return videoMgr.hasVideo(slot); };
    videoBridge.cachedFrame = [](int slot) { return videoMgr.cachedFrame(slot); };
    videoBridge.liveFrame = [](int slot) -> Bitmap * { return videoMgr.liveFrame(slot); };
    videoBridge.posterFrame = [](int slot) -> Bitmap * { return videoMgr.posterFrame(slot); };
    videoBridge.isPlaying = []() -> bool {
        return !paused && (videoMgr.desk.isOpen() || videoMgr.uiPreview.isOpen());
    };
    videoBridge.openCustom = [](const wstring &path) -> bool { return videoMgr.openCustom(path); };
    videoBridge.importAnyVideo = [](const wstring &path) -> int { return videoMgr.importAnyVideo(path); };
    videoBridge.isConverting = []() -> bool { return videoMgr.isConverting(); };
    videoBridge.convertStatus = []() -> wstring { return videoMgr.convertStatus(); };
    videoBridge.onVideoReady = [](WPARAM wp, LPARAM lp) -> bool { return videoMgr.onVideoReady(wp, lp); };
    videoBridge.onSelect = [](int slot) {
        if (videoMgr.hasVideo(slot)) {
            videoMgr.posterFrame(slot);
        }
    };
    videoBridge.videoPath = [](int slot) -> wstring { return videoMgr.resolveSlotPath(slot); };
}
