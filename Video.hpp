#pragma once
// Native Windows Media Foundation (+ animated GIF fallback) live video wallpaper engine for Teto Desk 2.0.
// Primary path: Hardware DXVA2/D3D11 decode + GPU video processor -> zero-copy ID3D11Texture2D
//   (MFVideoFormat_ARGB32 -> DXGI_FORMAT_B8G8R8A8_UNORM, A=255) directly into WallCompositor.
// Fallback path: Software IMFSourceReader (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING) -> BGRA buffer.
// Zero external dependencies; seamless zero-stall looping; 0% CPU when paused or occluded.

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
        modPlat = LoadLibraryW(L"mfplat.dll");
        modRW = LoadLibraryW(L"mfreadwrite.dll");
        if (!modPlat || !modRW) return false;
        fnStartup = reinterpret_cast<FnMFStartup>(GetProcAddress(modPlat, "MFStartup"));
        fnShutdown = reinterpret_cast<FnMFShutdown>(GetProcAddress(modPlat, "MFShutdown"));
        fnCreateAttributes = reinterpret_cast<FnMFCreateAttributes>(GetProcAddress(modPlat, "MFCreateAttributes"));
        fnCreateMediaType = reinterpret_cast<FnMFCreateMediaType>(GetProcAddress(modPlat, "MFCreateMediaType"));
        fnCreateDXGIDeviceManager =
            reinterpret_cast<FnMFCreateDXGIDeviceManager>(GetProcAddress(modPlat, "MFCreateDXGIDeviceManager"));
        fnCreateSourceReaderFromURL =
            reinterpret_cast<FnMFCreateSourceReaderFromURL>(GetProcAddress(modRW, "MFCreateSourceReaderFromURL"));
        if (!fnStartup || !fnShutdown || !fnCreateAttributes || !fnCreateMediaType || !fnCreateSourceReaderFromURL)
            return false;
        HRESULT hr = fnStartup(MF_VERSION, MFSTARTUP_LITE);
        started = SUCCEEDED(hr);
        return started;
    }
    void shutdown() {
        if (started && fnShutdown) fnShutdown();
        started = false;
    }
};

inline VideoRuntime videoRuntime;

inline void copyBgrxToBgraOpaque(const uint8_t *src, int srcStride, uint8_t *dst, int w, int h) {
    if (!src || !dst || w <= 0 || h <= 0) return;
    const uint8_t *rowSrc = srcStride < 0 ? (src + int64_t(-srcStride) * (h - 1)) : src;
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
inline void downsampleBgraOpaque(const uint8_t *src, int srcStride, int sw, int sh,
                                 std::vector<uint8_t> &dst, int &dw, int &dh, int maxDim = 1280) {
    if (!src || sw <= 0 || sh <= 0) {
        dw = dh = 0;
        return;
    }
    float z = std::min(1.f, float(maxDim) / float(std::max(sw, sh)));
    dw = std::max(1, int(sw * z + 0.5f));
    dh = std::max(1, int(sh * z + 0.5f));
    dst.resize(size_t(dw) * size_t(dh) * 4);
    const uint8_t *base = srcStride < 0 ? (src + int64_t(-srcStride) * (sh - 1)) : src;
    for (int y = 0; y < dh; ++y) {
        int sy = std::min(sh - 1, int(int64_t(y) * sh / dh));
        const uint32_t *srow = reinterpret_cast<const uint32_t *>(base + int64_t(sy) * srcStride);
        uint32_t *drow = reinterpret_cast<uint32_t *>(dst.data() + size_t(y) * size_t(dw) * 4);
        for (int x = 0; x < dw; ++x) {
            int sx = std::min(sw - 1, int(int64_t(x) * sw / dw));
            drow[x] = srow[sx] | 0xFF000000u;
        }
    }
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
        if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &rs)))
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
                    downsampleBgraOpaque(ptr, int(pitch), int(w), int(h), scaled, dw, dh, maxDim);
                    b2d->Unlock2D();
                }
                b2d->Release();
            } else {
                DWORD ml = 0, cl = 0;
                if (SUCCEEDED(buf->Lock(&ptr, &ml, &cl)) && ptr) {
                    downsampleBgraOpaque(ptr, int(defStride), int(w), int(h), scaled, dw, dh, maxDim);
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
                        memcpy(static_cast<uint8_t *>(bd.Scan0) + size_t(y) * size_t(bd.Stride),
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

// Asynchronous seamless-looping video player with hardware zero-copy GPU ring + CPU fallback + GIF support.
struct LiveVideo {
    wstring path;
    bool allowHardware = true;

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

    // Double-buffered outputs protected by frameLock
    int readIdx = 0;
    int vidW = 0, vidH = 0;
    bool usingGpu = false;
    uint32_t gpuGen = 0;
    ID3D11Texture2D *gpuRing[2]{nullptr, nullptr};
    std::vector<uint8_t> cpuPixels;

    // Optional downscaled preview buffer for Studio Hero / Wallpapers / Stage
    // CPU access on both sides is serialized by frameLock; only the GPU needs two textures.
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
        if (!prev && want && wakeEvent) SetEvent(wakeEvent);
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

    void setMaxFps(int fps) { maxFps.store(std::clamp(fps, 15, 60)); }

    bool open(const wstring &filePath, bool hw = true, bool startPaused = false) {
        if (filePath.empty() || !PathFileExistsW(filePath.c_str())) {
            close();
            return false;
        }
        if (isOpen() && path == filePath && allowHardware == hw) {
            setPaused(startPaused);
            return true;
        }
        if (!close()) return false; // sync retries on the next tick
        if (!PathMatchSpecW(filePath.c_str(), L"*.gif") && !videoRuntime.ensure()) return false;

        path = filePath;
        allowHardware = hw;
        stopFlag.store(false);
        pausedFlag.store(startPaused);
        failedFlag.store(false);
        frameSeq.store(0);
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

    // Never discard the rings or event while the reader is still inside Media Foundation.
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
        for (int i = 0; i < 2; ++i) {
            safeRelease(gpuRing[i]);
        }
        std::vector<uint8_t>().swap(cpuPixels);
        std::vector<uint8_t>().swap(previewPx);
        vidW = vidH = previewW = previewH = 0;
        previewSeq = 0;
        usingGpu = false;
        gpuGen = 0;
        readIdx = 0;
        LeaveCriticalSection(&frameLock);
        uiPreviewBmp.reset();
        std::vector<uint8_t>().swap(uiPreviewData);
        uiPreviewW = uiPreviewH = 0;
        uiPreviewSeq = 0;
        path.clear();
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
        int idx = readIdx;
        int w = vidW, h = vidH;
        if (w > 0 && h > 0) {
            if (usingGpu && gpuRing[idx] && gpuGen == compositor.deviceGen) {
                ok = wc.presentMediaTexture(hwnd, gpuRing[idx], 0, w, h, screenW, screenH);
            } else if (!usingGpu && cpuPixels.size()==size_t(w)*h*4) {
                ok = wc.presentMediaBgra(hwnd, cpuPixels.data(), w, h, w * 4, screenW, screenH);
            }
        }
        LeaveCriticalSection(&frameLock);

        if (ok) lastSeq = cur;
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

        if (ok) lastSeq = cur;
        return ok;
    }

    // Returns a UI-thread-safe PARGB GDI+ Bitmap for Studio Hero / Wallpapers / Stage previews.
    Bitmap *getPreviewBitmap() {
        uint64_t cur = frameSeq.load();
        if (cur == 0) return uiPreviewBmp.get();
        if (cur == uiPreviewSeq && uiPreviewBmp) return uiPreviewBmp.get();

        if (!TryEnterCriticalSection(&frameLock)) return uiPreviewBmp.get();
        if (previewW > 0 && previewH > 0 && previewSeq > 0 && !previewPx.empty()) {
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
                uiPreviewSeq = cur;
            }
        } else if (!usingGpu && vidW > 0 && vidH > 0 && cpuPixels.size()==size_t(vidW)*vidH*4) {
            int dw = 0, dh = 0;
            std::vector<uint8_t> tmp;
            downsampleBgraOpaque(cpuPixels.data(), vidW * 4, vidW, vidH, tmp, dw, dh, 1280);
            if (dw > 0 && dh > 0 && !tmp.empty()) {
                if (uiPreviewW != dw || uiPreviewH != dh || !uiPreviewBmp) {
                    uiPreviewBmp.reset();
                    uiPreviewW = dw;
                    uiPreviewH = dh;
                    uiPreviewData.resize(tmp.size());
                    uiPreviewBmp.reset(new Bitmap(uiPreviewW, uiPreviewH, uiPreviewW * 4,
                                                  PixelFormat32bppPARGB, uiPreviewData.data()));
                }
                memcpy(uiPreviewData.data(), tmp.data(), tmp.size());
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
                WaitForSingleObject(wakeEvent, 200);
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
        std::vector<uint8_t> prevCanvas(canvasBytes, 0);
        auto fillOpaqueBlack = [&](std::vector<uint8_t> &buf) {
            uint32_t *px = reinterpret_cast<uint32_t *>(buf.data());
            std::fill(px, px + size_t(cw) * size_t(ch), 0xFF000000u);
        };
        fillOpaqueBlack(canvas);
        std::vector<uint8_t> framePx;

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

                            EnterCriticalSection(&frameLock);
                            int wi = 1 - readIdx;
                            usingGpu = false;
                            vidW = cw;
                            vidH = ch;
                            cpuPixels = canvas;
                            if (wantPreview.load()) {
                                downsampleBgraOpaque(cpuPixels.data(), cw * 4, cw, ch, previewPx,
                                                     previewW, previewH, 1280);
                                previewSeq = frameSeq.load() + 1;
                            }
                            readIdx = wi;
                            LeaveCriticalSection(&frameLock);
                            frameSeq.fetch_add(1);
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
            if (scratch.LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok) {
                EnterCriticalSection(&frameLock);
                int wi = 1 - readIdx;
                usingGpu = false;
                vidW = w;
                vidH = h;
                cpuPixels.resize(size_t(w) * size_t(h) * 4);
                copyBgrxToBgraOpaque(static_cast<const uint8_t *>(bd.Scan0), int(bd.Stride),
                                     cpuPixels.data(), w, h);
                if (wantPreview.load()) {
                    downsampleBgraOpaque(cpuPixels.data(), w * 4, w, h, previewPx, previewW, previewH, 1280);
                    previewSeq = frameSeq.load() + 1;
                }
                readIdx = wi;
                LeaveCriticalSection(&frameLock);
                frameSeq.fetch_add(1);
                scratch.UnlockBits(&bd);
            }
            if (count <= 1) {
                while (!stopFlag.load()) waitMs(250);
                break;
            }
            waitMs(delays[frame]);
            if (!waitIfPaused()) break;
            frame = (frame + 1) % count;
        }
    }

    bool openReader(IMFSourceReader *&reader, IMFDXGIDeviceManager *&mgr,
                    bool &isHw, UINT32 &w, UINT32 &h, LONG &defStride, double &frameDurMs) {
        reader = nullptr;
        mgr = nullptr;
        isHw = false;
        w = h = 0;
        defStride = 0;
        frameDurMs = 33.333;

        // 1. Try Hardware DXVA + D3D11 Video Processor zero-copy path first.
        if (allowHardware && compositor.ready && compositor.videoSupport && compositor.dev &&
            videoRuntime.fnCreateDXGIDeviceManager) {
            UINT resetTok = 0;
            if (SUCCEEDED(videoRuntime.fnCreateDXGIDeviceManager(&resetTok, &mgr)) && mgr) {
                HRESULT hr = mgr->ResetDevice(compositor.dev, resetTok);
                if (SUCCEEDED(hr)) {
                    IMFAttributes *attrs = nullptr;
                    if (SUCCEEDED(videoRuntime.fnCreateAttributes(&attrs, 4)) && attrs) {
                        attrs->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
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
                        if (SUCCEEDED(videoRuntime.fnCreateMediaType(&outType)) && outType) {
                            outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                            outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_ARGB32);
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
            UINT32 num = 30, den = 1;
            if (SUCCEEDED(MFGetAttributeRatio(cur, MF_MT_FRAME_RATE, &num, &den)) && num > 0 && den > 0) {
                double fps = std::clamp(double(num) / double(den), 5.0, 120.0);
                frameDurMs = 1000.0 / fps;
            }
            UINT32 rs = 0;
            if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &rs)))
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
        ID3D11Texture2D *stagingTex = nullptr;
        UINT32 stagingW = 0, stagingH = 0;
        bool isHw = false;
        UINT32 w = 0, h = 0;
        LONG defStride = 0;
        double frameDurMs = 33.333;
        uint32_t openedGen = compositor.deviceGen;

        if (!openReader(reader, mgr, isHw, w, h, defStride, frameDurMs)) {
            failedFlag.store(true);
            return;
        }

        LARGE_INTEGER qpcFreq{}, anchorQpc{};
        QueryPerformanceFrequency(&qpcFreq);
        bool hasAnchor = false;
        LONGLONG anchorPts = 0;
        int emptyEos = 0;
        uint64_t lastPreviewTick = 0;

        while (!stopFlag.load()) {
            // Handle GPU device-lost recovery seamlessly if compositor recreated D3D11 device.
            if (isHw && openedGen != compositor.deviceGen) {
                safeRelease(stagingTex);
                stagingW = stagingH = 0;
                safeRelease(reader);
                safeRelease(mgr);
                EnterCriticalSection(&frameLock);
                safeRelease(gpuRing[0]);
                safeRelease(gpuRing[1]);
                usingGpu = false;
                LeaveCriticalSection(&frameLock);
                openedGen = compositor.deviceGen;
                if (!openReader(reader, mgr, isHw, w, h, defStride, frameDurMs)) {
                    failedFlag.store(true);
                    break;
                }
                hasAnchor = false;
            }

            // Wait while paused (after decoding frame 0 so poster/first frame is always ready).
            if (frameSeq.load() > 0 && pausedFlag.load()) {
                if (!waitIfPaused()) break;
                hasAnchor = false; // re-anchor wall clock on resume
            }

            DWORD si = 0, flags = 0;
            LONGLONG ts = 0;
            IMFSample *smp = nullptr;
            HRESULT hr = reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &si, &flags, &ts, &smp);
            if (FAILED(hr)) {
                safeRelease(smp);
                // If hardware reader failed mid-stream, drop to CPU reader once before failing.
                if (isHw) {
                    allowHardware = false;
                    safeRelease(stagingTex);
                    stagingW = stagingH = 0;
                    safeRelease(reader);
                    safeRelease(mgr);
                    if (openReader(reader, mgr, isHw, w, h, defStride, frameDurMs)) {
                        hasAnchor = false;
                        continue;
                    }
                }
                failedFlag.store(true);
                break;
            }

            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
                IMFMediaType *cur = nullptr;
                if (SUCCEEDED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &cur)) && cur) {
                    MFGetAttributeSize(cur, MF_MT_FRAME_SIZE, &w, &h);
                    UINT32 rs = 0;
                    if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &rs))) defStride = LONG(rs);
                    cur->Release();
                }
            }

            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                safeRelease(smp);
                if (frameSeq.load() == 0 && ++emptyEos >= 3) {
                    failedFlag.store(true);
                    break;
                }
                PROPVARIANT pos;
                PropVariantInit(&pos);
                pos.vt = VT_I8;
                pos.hVal.QuadPart = 0;
                reader->SetCurrentPosition(GUID_NULL, pos);
                PropVariantClear(&pos);
                hasAnchor = false;
                continue;
            }

            if (!smp) continue;
            emptyEos = 0;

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
                } else if (wait < -250.0) {
                    // Resync clock after hiccup or sleep
                    anchorQpc = nowQpc;
                    anchorPts = ts;
                }
            } else {
                waitMs(DWORD(std::clamp(frameDurMs, 10.0, 100.0)));
                if (stopFlag.load()) {
                    smp->Release();
                    break;
                }
            }

            // Copy decoded frame into double-buffered ring
            if (stagingTex && !wantPreview.load()) {
                safeRelease(stagingTex);
                stagingW=stagingH=0;
            }
            bool stored = false;
            bool needPreview = wantPreview.load() && (GetTickCount64() - lastPreviewTick >= 30 || frameSeq.load() == 0);

            if (isHw && compositor.ready && compositor.dev && compositor.ctx && openedGen == compositor.deviceGen) {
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
                            if (sd.Format == DXGI_FORMAT_B8G8R8A8_UNORM && sd.Width >= w && sd.Height >= h) {
                                EnterCriticalSection(&frameLock);
                                int wi = 1 - readIdx;
                                // Reallocate GPU ring if dimensions changed
                                if (!gpuRing[wi] || vidW != int(w) || vidH != int(h) || gpuGen != openedGen) {
                                    safeRelease(gpuRing[0]);
                                    safeRelease(gpuRing[1]);
                                    D3D11_TEXTURE2D_DESC td{};
                                    td.Width = w;
                                    td.Height = h;
                                    td.MipLevels = 1;
                                    td.ArraySize = 1;
                                    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                                    td.SampleDesc.Count = 1;
                                    td.Usage = D3D11_USAGE_DEFAULT;
                                    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                                    GpuGuard gg(&compositor.gpuLock);
                                    compositor.dev->CreateTexture2D(&td, nullptr, &gpuRing[0]);
                                    compositor.dev->CreateTexture2D(&td, nullptr, &gpuRing[1]);
                                    gpuGen = openedGen;
                                }
                                if (gpuRing[wi]) {
                                    D3D11_BOX sbox{0, 0, 0, w, h, 1};
                                    {
                                        GpuGuard gg(&compositor.gpuLock);
                                        compositor.ctx->CopySubresourceRegion(
                                            gpuRing[wi], 0, 0, 0, 0, srcTex, subIdx, &sbox);
                                        // Only do CPU staging readback when Studio/Stage actively needs a preview!
                                        if (needPreview && wantPreview.load()) {
                                            if (!stagingTex || stagingW != w || stagingH != h) {
                                                safeRelease(stagingTex);
                                                D3D11_TEXTURE2D_DESC st{};
                                                st.Width = w;
                                                st.Height = h;
                                                st.MipLevels = 1;
                                                st.ArraySize = 1;
                                                st.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                                                st.SampleDesc.Count = 1;
                                                st.Usage = D3D11_USAGE_STAGING;
                                                st.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                                                if (SUCCEEDED(compositor.dev->CreateTexture2D(&st, nullptr, &stagingTex))) {
                                                    stagingW = w;
                                                    stagingH = h;
                                                }
                                            }
                                            if (stagingTex) {
                                                compositor.ctx->CopySubresourceRegion(
                                                    stagingTex, 0, 0, 0, 0, srcTex, subIdx, &sbox);
                                                D3D11_MAPPED_SUBRESOURCE map{};
                                                if (SUCCEEDED(compositor.ctx->Map(stagingTex, 0, D3D11_MAP_READ, 0, &map))) {
                                                    downsampleBgraOpaque(static_cast<const uint8_t *>(map.pData),
                                                                         int(map.RowPitch), int(w), int(h),
                                                                         previewPx, previewW, previewH, 1280);
                                                    compositor.ctx->Unmap(stagingTex, 0);
                                                    previewSeq = frameSeq.load() + 1;
                                                    lastPreviewTick = GetTickCount64();
                                                }
                                            }
                                        }
                                    }
                                    usingGpu = true;
                                    vidW = int(w);
                                    vidH = int(h);
                                    readIdx = wi;
                                    stored = true;
                                }
                                LeaveCriticalSection(&frameLock);
                            }
                            srcTex->Release();
                        }
                        db->Release();
                    }
                    buf->Release();
                }
            }

            if (!stored) {
                IMFMediaBuffer *buf = nullptr;
                if (SUCCEEDED(smp->ConvertToContiguousBuffer(&buf)) && buf) {
                    IMF2DBuffer *b2d = nullptr;
                    BYTE *ptr = nullptr;
                    LONG pitch = defStride;
                    bool locked = false;
                    if (SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(&b2d))) && b2d) {
                        locked = SUCCEEDED(b2d->Lock2D(&ptr, &pitch)) && ptr != nullptr;
                    } else {
                        DWORD ml = 0, cl = 0;
                        locked = SUCCEEDED(buf->Lock(&ptr, &ml, &cl)) && ptr != nullptr;
                    }
                    if (locked) {
                        EnterCriticalSection(&frameLock);
                        int wi = 1 - readIdx;
                        usingGpu = false;
                        vidW = int(w);
                        vidH = int(h);
                        if (!previewOnly) {
                            cpuPixels.resize(size_t(w) * size_t(h) * 4);
                            copyBgrxToBgraOpaque(ptr, int(pitch), cpuPixels.data(), int(w), int(h));
                        }
                        if (needPreview && wantPreview.load()) {
                            downsampleBgraOpaque(ptr, int(pitch), int(w), int(h),
                                                 previewPx, previewW, previewH, 1280);
                            previewSeq = frameSeq.load() + 1;
                            lastPreviewTick = GetTickCount64();
                        }
                        readIdx = wi;
                        stored = true;
                        LeaveCriticalSection(&frameLock);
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
            if (stored) frameSeq.fetch_add(1);
        }

        safeRelease(stagingTex);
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
            convertingFlag.store(false);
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

                wstring cmd = L"\"" + j->ffmpeg +
                              L"\" -y -hide_banner -loglevel error -i \"" + j->src +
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
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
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
                        j->mgr->convertStatusText.clear();
                    }
                }
                if (!cancelled) {
                    j->mgr->convertingFlag.store(false);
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
        wstring deskPath = deskActive ? resolveSlotPath(deskSlot) : L"";
        wstring prevPath = previewActive ? resolveSlotPath(previewSlot) : L"";

        desk.setMaxFps(p.fps);
        uiPreview.setMaxFps(std::min(p.fps, 30));

        if (!deskPath.empty()) {
            bool sameAsPreview = !prevPath.empty() && prevPath == deskPath;
            desk.setWantPreview(sameAsPreview);
            bool effectiveDeskPause = sameAsPreview ? (deskPaused && previewPaused) : deskPaused;
            if (!(desk.failedFlag.load() && desk.path == deskPath && desk.allowHardware == deskAllowHw)) {
                if (!desk.isOpen() || desk.path != deskPath || desk.allowHardware != deskAllowHw) {
                    desk.open(deskPath, deskAllowHw, effectiveDeskPause);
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
