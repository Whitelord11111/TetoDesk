#pragma once
// Hardware DirectComposition desktop layer compositor for Teto Desk 2.0.
// Proven empirically on Windows 11 26H2 (Build 26300, Progman WS_EX_NOREDIRECTIONBITMAP)
// as well as legacy Windows 10/11 WorkerW desktops.
//
// Key findings baked into this design:
// 1. On Windows 11 24H2-26H2, Progman has WS_EX_NOREDIRECTIONBITMAP; WS_CHILD|WS_EX_LAYERED
//    UpdateLayeredWindow produces 0 visible pixels. DirectComposition targets attached to
//    WS_CHILD|WS_EX_NOREDIRECTIONBITMAP windows render cleanly with full premultiplied alpha.
// 2. Child windows under Progman MUST NOT set WS_CLIPSIBLINGS, otherwise widgets clip out the
//    wallpaper window beneath them and blend against the underlying Windows default wallpaper.
// 3. WALL uses a single HWND behind SHELLDLL_DefView with a 3-visual DComp tree:
//    prevVisual (crossfade) -> mediaVisual (GPU cover-scaled live video or static art) -> fxVisual.
// 4. All per-frame updates batch into one atomic DesktopCompositor::commit() per tick().

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

template <typename T>
inline void safeRelease(T *&ptr) {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

struct GpuGuard {
    CRITICAL_SECTION *cs = nullptr;
    explicit GpuGuard(CRITICAL_SECTION *c) : cs(c) {
        if (cs) EnterCriticalSection(cs);
    }
    ~GpuGuard() {
        if (cs) LeaveCriticalSection(cs);
    }
    GpuGuard(const GpuGuard &) = delete;
    GpuGuard &operator=(const GpuGuard &) = delete;
};

struct DesktopCompositor {
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    IDXGIDevice *dxgi = nullptr;
    IDCompositionDevice *dcomp = nullptr;
    CRITICAL_SECTION gpuLock{};
    bool lockInit = false;
    bool ready = false;
    bool dirty = false;
    bool videoSupport = false;
    bool needsDeskRebuild = false;
    uint32_t deviceGen = 0;
    std::atomic<int> commitFailCount{0};

    DesktopCompositor() {
        InitializeCriticalSection(&gpuLock);
        lockInit = true;
    }

    ~DesktopCompositor() {
        shutdown();
        if (lockInit) {
            DeleteCriticalSection(&gpuLock);
            lockInit = false;
        }
    }

    bool init() {
        GpuGuard g(&gpuLock);
        return initLocked();
    }

    void shutdown() {
        GpuGuard g(&gpuLock);
        shutdownLocked();
    }

    bool isDeviceLost(HRESULT hr = S_OK) const {
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ||
            hr == DXGI_ERROR_DEVICE_HUNG || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR)
            return true;
        if (commitFailCount.load(std::memory_order_relaxed) >= 3) return true;
        if (dev && FAILED(dev->GetDeviceRemovedReason())) return true;
        return false;
    }

    void trimIdleCaches() {
        diagnostics::Scope trace(diagnostics::Phase::GraphicsTrim);
        GpuGuard guard(&gpuLock);
        IDXGIDevice3 *device = nullptr;
        if (ready && dxgi && SUCCEEDED(dxgi->QueryInterface(IID_PPV_ARGS(&device)))) {
            device->Trim();
            device->Release();
        }
    }

    bool recover() {
        diagnostics::Scope trace(diagnostics::Phase::CompositionRecover);
        GpuGuard g(&gpuLock);
        shutdownLocked();
        if (initLocked()) {
            needsDeskRebuild = true;
            return true;
        }
        return false;
    }

    bool commit() {
        diagnostics::Scope trace(diagnostics::Phase::CompositionCommit);
        if (!ready || !dcomp || !dirty) return true;
        GpuGuard g(&gpuLock);
        if (!ready || !dcomp) return false;
        HRESULT hr = dcomp->Commit();
        if (SUCCEEDED(hr)) {
            dirty = false;
            commitFailCount.store(0, std::memory_order_relaxed);
            return true;
        }
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ||
            hr == DXGI_ERROR_DEVICE_HUNG || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR) {
            commitFailCount.store(3, std::memory_order_relaxed);
        } else {
            commitFailCount.fetch_add(1, std::memory_order_relaxed);
        }
        return false;
    }

private:
    bool initLocked() {
        if (ready && dev && ctx && dcomp) return true;
        shutdownLocked();

        D3D_FEATURE_LEVEL fl{};
        HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx);
        if (SUCCEEDED(hr) && dev) {
            videoSupport = true;
        } else {
            videoSupport = false;
            hr = D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx);
            if (FAILED(hr) || !dev) {
                hr = D3D11CreateDevice(
                    nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                    D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx);
            }
        }
        if (FAILED(hr) || !dev || !ctx) {
            shutdownLocked();
            return false;
        }

        // Enable multithread protection so Video.hpp's MF decode thread can safely share dev/ctx.
        ID3D10Multithread *mt = nullptr;
        if (SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&mt))) && mt) {
            mt->SetMultithreadProtected(TRUE);
            mt->Release();
        }

        hr = dev->QueryInterface(IID_PPV_ARGS(&dxgi));
        if (FAILED(hr) || !dxgi) {
            shutdownLocked();
            return false;
        }

        hr = DCompositionCreateDevice(dxgi, IID_PPV_ARGS(&dcomp));
        if (FAILED(hr) || !dcomp) {
            shutdownLocked();
            return false;
        }

        ready = true;
        dirty = false;
        commitFailCount.store(0, std::memory_order_relaxed);
        if (++deviceGen == 0) ++deviceGen;
        return true;
    }

    void shutdownLocked() {
        const bool hadDevice = ready || dev || ctx || dxgi || dcomp;
        ready = false;
        dirty = false;
        videoSupport = false;
        commitFailCount.store(0, std::memory_order_relaxed);
        safeRelease(dcomp);
        safeRelease(dxgi);
        safeRelease(ctx);
        safeRelease(dev);
        if (hadDevice) {
            if (++deviceGen == 0) ++deviceGen;
        }
    }
};

inline DesktopCompositor compositor;

// Per-HWND DirectComposition surface presenter for widgets, dock, island, and top bars.
struct LayerTarget {
    HWND hwnd = nullptr;
    IDCompositionTarget *target = nullptr;
    IDCompositionVisual *visual = nullptr;
    IDCompositionSurface *surf = nullptr;
    int surfW = 0, surfH = 0;
    uint32_t gen = 0;

    ~LayerTarget() { reset(); }

    void reset() {
        safeRelease(surf);
        safeRelease(visual);
        safeRelease(target);
        hwnd = nullptr;
        surfW = surfH = 0;
        gen = 0;
        if (compositor.ready) compositor.dirty = true;
    }

    bool presentBgra(HWND h, const uint8_t *bgra, int w, int hgt, int stride) {
        if (!h || !bgra || w <= 0 || hgt <= 0) return false;
        if (!compositor.ready && !compositor.init()) return false;

        if (hwnd != h || gen != compositor.deviceGen || !target || !visual) {
            reset();
            HRESULT hr = compositor.dcomp->CreateTargetForHwnd(h, TRUE, &target);
            if (FAILED(hr) || !target) return false;
            hr = compositor.dcomp->CreateVisual(&visual);
            if (FAILED(hr) || !visual) {
                reset();
                return false;
            }
            hr = target->SetRoot(visual);
            if (FAILED(hr)) {
                reset();
                return false;
            }
            hwnd = h;
            gen = compositor.deviceGen;
        }

        if (!surf || surfW != w || surfH != hgt) {
            if (visual) visual->SetContent(nullptr);
            safeRelease(surf);
            HRESULT hr = compositor.dcomp->CreateSurface(
                UINT(w), UINT(hgt), DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &surf);
            if (FAILED(hr) || !surf) {
                surfW = surfH = 0;
                return false;
            }
            surfW = w;
            surfH = hgt;
            visual->SetContent(surf);
        }

        ID3D11Texture2D *tex = nullptr;
        POINT off{};
        HRESULT hr = surf->BeginDraw(nullptr, IID_PPV_ARGS(&tex), &off);
        if (FAILED(hr) || !tex) {
            if (compositor.isDeviceLost(hr)) return false;
            // Surface may need recreation after mode/display change
            if (visual) visual->SetContent(nullptr);
            safeRelease(surf);
            surfW = surfH = 0;
            return false;
        }
        {
            GpuGuard g(&compositor.gpuLock);
            D3D11_BOX box{UINT(off.x), UINT(off.y), 0, UINT(off.x + w), UINT(off.y + hgt), 1};
            compositor.ctx->UpdateSubresource(tex, 0, &box, bgra, UINT(stride), 0);
        }
        tex->Release();
        hr = surf->EndDraw();
        if (FAILED(hr)) return false;

        compositor.dirty = true;
        return true;
    }
};

// Dedicated 3-layer DirectComposition visual tree for the full-screen WALL HWND:
//   prevVisual (smooth theme crossfade)
//   mediaVisual (GPU cover-scaled live video or static wallpaper, zero CPU scaling!)
//   fxVisual (premultiplied-alpha ambient effects rendered right on top of video/art!)
struct WallCompositor {
    HWND hwnd = nullptr;
    uint32_t gen = 0;
    int dstW = 0, dstH = 0;

    IDCompositionTarget *target = nullptr;
    IDCompositionVisual *root = nullptr;
    IDCompositionRectangleClip *rootClip = nullptr;

    IDCompositionVisual *prevVis = nullptr;
    IDCompositionScaleTransform *prevScale = nullptr;
    IDCompositionSurface *prevSurf = nullptr;
    int prevW = 0, prevH = 0;

    IDCompositionVisual *mediaVis = nullptr;
    IDCompositionScaleTransform *mediaScale = nullptr;
    IDCompositionEffectGroup *mediaEff = nullptr;
    IDCompositionSurface *mediaSurf = nullptr;
    int mediaW = 0, mediaH = 0;
    bool crossfading = false;

    IDCompositionVisual *fxVis = nullptr;
    IDCompositionScaleTransform *fxScale = nullptr;
    IDCompositionEffectGroup *fxEff = nullptr;
    IDCompositionSurface *fxSurf = nullptr;
    ID3D11Texture2D *fxUpload = nullptr;
    bool fxUploadUnavailable = false;
    float fxOpacity = 1.f;

    void releaseUpload() {
        safeRelease(fxUpload);
        fxUploadUnavailable = false;
    }
    int fxW = 0, fxH = 0;

    ~WallCompositor() { reset(); }

    void reset() {
        releaseUpload();
        safeRelease(fxSurf);
        safeRelease(fxEff);
        safeRelease(fxScale);
        safeRelease(fxVis);
        safeRelease(mediaSurf);
        safeRelease(mediaEff);
        safeRelease(mediaScale);
        safeRelease(mediaVis);
        safeRelease(prevSurf);
        safeRelease(prevScale);
        safeRelease(prevVis);
        safeRelease(rootClip);
        safeRelease(root);
        safeRelease(target);
        hwnd = nullptr;
        gen = 0;
        dstW = dstH = mediaW = mediaH = prevW = prevH = fxW = fxH = 0;
        crossfading = false;
        fxOpacity = 1.f;
        if (compositor.ready) compositor.dirty = true;
    }

    bool bind(HWND h, int w, int hgt) {
        if (!h || w <= 0 || hgt <= 0) return false;
        if (!compositor.ready && !compositor.init()) return false;

        if (hwnd != h || gen != compositor.deviceGen || !target || !root) {
            reset();
            auto *dc = compositor.dcomp;
            if (FAILED(dc->CreateTargetForHwnd(h, TRUE, &target)) || !target) return false;
            if (FAILED(dc->CreateVisual(&root)) || !root) { reset(); return false; }
            if (FAILED(dc->CreateRectangleClip(&rootClip)) || !rootClip) { reset(); return false; }

            if (FAILED(dc->CreateVisual(&prevVis)) || !prevVis) { reset(); return false; }
            if (FAILED(dc->CreateScaleTransform(&prevScale)) || !prevScale) { reset(); return false; }
            prevVis->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);

            if (FAILED(dc->CreateVisual(&mediaVis)) || !mediaVis) { reset(); return false; }
            if (FAILED(dc->CreateScaleTransform(&mediaScale)) || !mediaScale) { reset(); return false; }
            if (FAILED(dc->CreateEffectGroup(&mediaEff)) || !mediaEff) { reset(); return false; }
            mediaVis->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
            mediaEff->SetOpacity(1.f);
            mediaVis->SetEffect(mediaEff);

            if (FAILED(dc->CreateVisual(&fxVis)) || !fxVis) { reset(); return false; }
            if (FAILED(dc->CreateScaleTransform(&fxScale)) || !fxScale) { reset(); return false; }
            fxVis->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
            fxOpacity = 1.f;
            if (SUCCEEDED(dc->CreateEffectGroup(&fxEff)) && fxEff) {
                fxEff->SetOpacity(1.f);
                if (FAILED(fxVis->SetEffect(fxEff))) {
                    safeRelease(fxEff);
                }
            }

            root->AddVisual(prevVis, FALSE, nullptr);
            root->AddVisual(mediaVis, TRUE, prevVis);
            root->AddVisual(fxVis, TRUE, mediaVis);
            target->SetRoot(root);
            hwnd = h;
            gen = compositor.deviceGen;
        }

        if (dstW != w || dstH != hgt) {
            dstW = w;
            dstH = hgt;
            rootClip->SetLeft(0.f);
            rootClip->SetTop(0.f);
            rootClip->SetRight(float(dstW));
            rootClip->SetBottom(float(dstH));
            root->SetClip(rootClip);
            if (mediaW > 0 && mediaH > 0) applyCover(mediaVis, mediaScale, mediaW, mediaH);
            if (prevW > 0 && prevH > 0) applyCover(prevVis, prevScale, prevW, prevH);
            if (fxW > 0 && fxH > 0) applyFill(fxVis, fxScale, fxW, fxH);
            compositor.dirty = true;
        }
        return true;
    }

    // Snapshot current media surface into prevVisual so new wallpaper/video crossfades smoothly.
    void beginCrossfade() {
        if (!target || !mediaSurf || mediaW <= 0 || mediaH <= 0) return;
        safeRelease(prevSurf);
        prevSurf = mediaSurf;
        prevW = mediaW;
        prevH = mediaH;
        mediaSurf = nullptr;
        mediaW = mediaH = 0;

        prevVis->SetContent(prevSurf);
        applyCover(prevVis, prevScale, prevW, prevH);
        mediaVis->SetContent(nullptr);
        mediaEff->SetOpacity(0.f);
        crossfading = true;
        compositor.dirty = true;
    }

    void setCrossfade(float t) {
        if (!crossfading || !mediaEff) return;
        t = std::clamp(t, 0.f, 1.f);
        mediaEff->SetOpacity(t);
        if (t >= 0.998f) {
            mediaEff->SetOpacity(1.f);
            prevVis->SetContent(nullptr);
            safeRelease(prevSurf);
            prevW = prevH = 0;
            crossfading = false;
        }
        compositor.dirty = true;
    }

    bool hasCrossfade() const { return crossfading; }

    // Zero-copy GPU-to-GPU upload from Media Foundation hardware-decoded ID3D11Texture2D!
    bool presentMediaTexture(HWND h, ID3D11Texture2D *srcTex, UINT subIdx,
                             int srcW, int srcH, int screenW, int screenH) {
        if (!srcTex || srcW <= 0 || srcH <= 0) return false;
        if (!compositor.ready) return false;
        const uint32_t beforeGen = compositor.deviceGen;
        if (!bind(h, screenW, screenH)) return false;
        if (!compositor.ready || compositor.deviceGen != beforeGen) return false;
        if (!ensureMediaSurface(srcW, srcH)) return false;

        ID3D11Texture2D *dstTex = nullptr;
        POINT off{};
        HRESULT hr = mediaSurf->BeginDraw(nullptr, IID_PPV_ARGS(&dstTex), &off);
        if (FAILED(hr) || !dstTex) {
            if (!compositor.isDeviceLost(hr)) {
                if (mediaVis) mediaVis->SetContent(nullptr);
                safeRelease(mediaSurf);
                mediaW = mediaH = 0;
            }
            return false;
        }
        bool copied = false;
        {
            GpuGuard g(&compositor.gpuLock);
            if (compositor.ready && compositor.ctx && compositor.deviceGen == beforeGen) {
                D3D11_BOX srcBox{0, 0, 0, UINT(srcW), UINT(srcH), 1};
                compositor.ctx->CopySubresourceRegion(
                    dstTex, 0, UINT(off.x), UINT(off.y), 0, srcTex, subIdx, &srcBox);
                copied = true;
            }
        }
        dstTex->Release();
        hr = mediaSurf->EndDraw();
        if (FAILED(hr) || !copied) return false;

        compositor.dirty = true;
        return true;
    }

    // Upload CPU BGRA buffer (static wallpaper, CPU-decoded video, or animated GIF) with GPU cover scaling.
    bool presentMediaBgra(HWND h, const uint8_t *bgra, int srcW, int srcH, int stride,
                          int screenW, int screenH) {
        if (!bgra || srcW <= 0 || srcH <= 0) return false;
        if (!bind(h, screenW, screenH)) return false;
        if (!ensureMediaSurface(srcW, srcH)) return false;

        ID3D11Texture2D *dstTex = nullptr;
        POINT off{};
        HRESULT hr = mediaSurf->BeginDraw(nullptr, IID_PPV_ARGS(&dstTex), &off);
        if (FAILED(hr) || !dstTex) {
            if (!compositor.isDeviceLost(hr)) {
                if (mediaVis) mediaVis->SetContent(nullptr);
                safeRelease(mediaSurf);
                mediaW = mediaH = 0;
            }
            return false;
        }
        {
            GpuGuard g(&compositor.gpuLock);
            D3D11_BOX box{UINT(off.x), UINT(off.y), 0, UINT(off.x + srcW), UINT(off.y + srcH), 1};
            compositor.ctx->UpdateSubresource(dstTex, 0, &box, bgra, UINT(stride), 0);
        }
        dstTex->Release();
        hr = mediaSurf->EndDraw();
        if (FAILED(hr)) return false;

        compositor.dirty = true;
        return true;
    }

    // Upload premultiplied-alpha ambient FX overlay on top of wallpaper/video.
    bool presentFxBgra(HWND h, const uint8_t *bgra, int srcW, int srcH, int stride,
                       int screenW, int screenH) {
        if (!bgra || srcW <= 0 || srcH <= 0) return false;
        if (!bind(h, screenW, screenH)) return false;

        if (!fxSurf || fxW != srcW || fxH != srcH) {
            if (fxVis) fxVis->SetContent(nullptr);
            releaseUpload();
            safeRelease(fxSurf);
            HRESULT hr = compositor.dcomp->CreateSurface(
                UINT(srcW), UINT(srcH), DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &fxSurf);
            if (FAILED(hr) || !fxSurf) {
                fxW = fxH = 0;
                return false;
            }
            fxW = srcW;
            fxH = srcH;
            fxVis->SetContent(fxSurf);
            applyFill(fxVis, fxScale, fxW, fxH);
        }

        ID3D11Texture2D *dstTex = nullptr;
        POINT off{};
        HRESULT hr = fxSurf->BeginDraw(nullptr, IID_PPV_ARGS(&dstTex), &off);
        if (FAILED(hr) || !dstTex) {
            if (!compositor.isDeviceLost(hr)) {
                if (fxVis) fxVis->SetContent(nullptr);
                releaseUpload();
                safeRelease(fxSurf);
                fxW = fxH = 0;
            }
            return false;
        }
        {
            GpuGuard g(&compositor.gpuLock);
            D3D11_BOX box{UINT(off.x), UINT(off.y), 0, UINT(off.x + srcW), UINT(off.y + srcH), 1};
            // Keep one upload surface for large overlays instead of queuing full
            // driver-managed copies. Never wait for the GPU to finish a prior copy.
            if (!fxUpload && !fxUploadUnavailable && size_t(srcW) * srcH >= 512 * 512) {
                D3D11_TEXTURE2D_DESC td{};
                td.Width = srcW;
                td.Height = srcH;
                td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
                td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                td.Usage = D3D11_USAGE_STAGING;
                td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                fxUploadUnavailable = FAILED(compositor.dev->CreateTexture2D(&td, nullptr, &fxUpload));
            }
            D3D11_MAPPED_SUBRESOURCE map{};
            if (fxUpload && SUCCEEDED(compositor.ctx->Map(fxUpload, 0, D3D11_MAP_WRITE,
                                                          D3D11_MAP_FLAG_DO_NOT_WAIT, &map))) {
                auto *out = static_cast<BYTE *>(map.pData);
                for (int y = 0; y < srcH; ++y)
                    memcpy(out + size_t(y) * map.RowPitch, bgra + size_t(y) * stride, size_t(srcW) * 4);
                compositor.ctx->Unmap(fxUpload, 0);
                compositor.ctx->CopySubresourceRegion(dstTex, 0, off.x, off.y, 0, fxUpload, 0, nullptr);
            } else {
                compositor.ctx->UpdateSubresource(dstTex, 0, &box, bgra, UINT(stride), 0);
            }
        }
        dstTex->Release();
        hr = fxSurf->EndDraw();
        if (FAILED(hr)) return false;

        compositor.dirty = true;
        return true;
    }

    bool hasFxOpacityEffect() const { return fxEff != nullptr; }
    float currentFxOpacity() const { return fxOpacity; }

    // Apply opacity once to fxVis via its dedicated effect group (never touches mediaEff).
    // Returns false if fxEff is unavailable so caller can run software premultiplied alpha fallback once.
    bool setFxOpacity(float opacity) {
        opacity = std::clamp(opacity, 0.f, 1.f);
        if (!fxEff) return false;
        if (fabsf(opacity - fxOpacity) > 0.001f) {
            if (FAILED(fxEff->SetOpacity(opacity))) return false;
            fxOpacity = opacity;
            compositor.dirty = true;
        }
        return true;
    }

    void clearFx() {
        bool hadFx = (fxSurf != nullptr) || (fabsf(fxOpacity - 1.f) > 0.001f);
        if (!hadFx) return;
        if (fxVis) fxVis->SetContent(nullptr);
        if (fxEff) fxEff->SetOpacity(1.f);
        fxOpacity = 1.f;
        releaseUpload();
        safeRelease(fxSurf);
        fxW = fxH = 0;
        if (compositor.ready) compositor.dirty = true;
    }

private:
    bool ensureMediaSurface(int w, int h) {
        if (mediaSurf && mediaW == w && mediaH == h) return true;
        if (mediaVis) mediaVis->SetContent(nullptr);
        safeRelease(mediaSurf);
        // DXGI_ALPHA_MODE_IGNORE guarantees opaque wallpaper even if a codec emits alpha=0,
        // while mediaEff->SetOpacity() still crossfades cleanly on the GPU.
        // Fall back to DXGI_ALPHA_MODE_PREMULTIPLIED on older Win10 drivers that reject IGNORE.
        HRESULT hr = compositor.dcomp->CreateSurface(
            UINT(w), UINT(h), DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &mediaSurf);
        if (FAILED(hr) || !mediaSurf) {
            hr = compositor.dcomp->CreateSurface(
                UINT(w), UINT(h), DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &mediaSurf);
        }
        if (FAILED(hr) || !mediaSurf) {
            mediaW = mediaH = 0;
            return false;
        }
        mediaW = w;
        mediaH = h;
        mediaVis->SetContent(mediaSurf);
        applyCover(mediaVis, mediaScale, mediaW, mediaH);
        return true;
    }

    void applyCover(IDCompositionVisual *vis, IDCompositionScaleTransform *sc, int srcW, int srcH) {
        if (!vis || !sc || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return;
        float s = std::max(float(dstW) / float(srcW), float(dstH) / float(srcH));
        float ox = (float(dstW) - float(srcW) * s) * 0.5f;
        float oy = (float(dstH) - float(srcH) * s) * 0.5f;
        sc->SetScaleX(s);
        sc->SetScaleY(s);
        vis->SetTransform(sc);
        vis->SetOffsetX(ox);
        vis->SetOffsetY(oy);
    }

    void applyFill(IDCompositionVisual *vis, IDCompositionScaleTransform *sc, int srcW, int srcH) {
        if (!vis || !sc || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return;
        sc->SetScaleX(float(dstW) / float(srcW));
        sc->SetScaleY(float(dstH) / float(srcH));
        vis->SetTransform(sc);
        vis->SetOffsetX(0.f);
        vis->SetOffsetY(0.f);
    }
};
