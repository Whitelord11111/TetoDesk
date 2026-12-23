#pragma once
// 60fps kinetic motion engine for Teto Desk 2.0.
// Motion tokens and curve cubic-bezier(0.22, 1, 0.36, 1) adapted from unslop
// by Damir Sokolovsky (@heydamir, https://heydamir.design/unslop), CC BY 4.0.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

static_assert(NWIN <= 32, "Motion dirty mask is 32 bits");
constexpr int DOCK_SLOTS = 32;

// Coordinates are relative to the rail centre, so resizing its canvas doesn't
// displace surviving apps. Hit testing and painting use the same animated centres.
struct DockSlot {
    std::wstring key;
    int action = -1;
    float x = 0, from = 0, to = 0;
    float zoom = 0, lift = 0, hover = 0, opacity = 1, fromOpacity = 1;
    float reorderOffset = 0;
    bool divider = false;
};
struct DockLayout {
    static constexpr float STEP = 56.f, GAP = 12.f, PAD = 12.f, DURATION = .24f;
    std::array<DockSlot, DOCK_SLOTS> slots{};
    int count = 0;
    float width = 0, from = 0, to = 0, elapsed = DURATION;
    int index(int action) const {
        for (int i = 0; i < count; ++i)
            if (slots[i].action == action) return i;
        return -1;
    }
    const DockSlot *find(const std::wstring &key) const {
        for (int i = 0; i < count; ++i)
            if (slots[i].key == key) return &slots[i];
        return nullptr;
    }
    void add(int action, const std::wstring &key, bool divider = false) {
        if (count >= DOCK_SLOTS) return;
        auto &s = slots[count++];
        s.key = key;
        s.action = action;
        s.divider = divider;
        if (divider) to += GAP;
        s.to = PAD + to + STEP * .5f;
        to += STEP;
    }
    int canvas() const { return int(32.f + (elapsed < DURATION ? std::max(from, to) : to)); }
    void finish() {
        to += PAD * 2;
        for (int i = 0; i < count; ++i) {
            auto &s = slots[i];
            s.to -= to * .5f;
            s.from = s.x = s.to;
        }
        from = width = to;
    }
};

struct MotionEngine {
    static constexpr float NAV_DUR = 0.18f;
    static constexpr float PAGE_DUR = 0.24f;
    static constexpr float STAGGER_STEP = 0.04f;
    static constexpr float HERO_DUR = 0.32f;
    static constexpr float ISLAND_OPEN_DUR = 0.26f;
    static constexpr float ISLAND_CLOSE_DUR = 0.21f;
    static constexpr int HIST_N = 60;

    // Exact cubic-bezier(0.22, 1.0, 0.36, 1.0) solver via Newton-Raphson.
    static float easeOut(float t) {
        if (t <= 0.f) return 0.f;
        if (t >= 1.f) return 1.f;
        constexpr float x1 = 0.22f, y1 = 1.0f, x2 = 0.36f, y2 = 1.0f;
        float u = t;
        for (int i = 0; i < 6; ++i) {
            float inv = 1.f - u;
            float x = 3.f * inv * inv * u * x1 + 3.f * inv * u * u * x2 + u * u * u;
            float dx = 3.f * inv * inv * x1 + 6.f * inv * u * (x2 - x1) + 3.f * u * u * (1.f - x2);
            if (fabsf(dx) < 1e-6f) break;
            u = std::clamp(u - (x - t) / dx, 0.f, 1.f);
        }
        float inv = 1.f - u;
        return std::clamp(3.f * inv * inv * u * y1 + 3.f * inv * u * u * y2 + u * u * u, 0.f, 1.f);
    }

    static float lerp(float a, float b, float t) { return a + (b - a) * t; }

    static float damp(float cur, float target, float rate, float dt, float eps = 0.0005f) {
        if (fabsf(target - cur) <= eps) return target;
        float next = cur + (target - cur) * (1.f - expf(-rate * dt));
        return fabsf(target - next) <= eps ? target : next;
    }

    struct CtrlState {
        float hover = 0.f;
        float press = 0.f;
        float val = 0.f;
        bool hasVal = false;
        bool targetHover = false;
        bool targetPress = false;
        float targetVal = 0.f;
        uint32_t seenFrame = 0;
    };

    std::unordered_map<uint32_t, CtrlState> ctrls;
    uint32_t frameNo = 1;
    LARGE_INTEGER qpcFreq{};
    LARGE_INTEGER qpcLast{};
    bool qpcInit = false;
    bool instant = false; // true during static headless screenshot rendering

    // Active animation flags computed each step()
    bool studioActive = false;
    bool desktopActive = false;
    uint32_t dirtyTiles = 0;

    // Studio sidebar sliding highlight
    float navFromY = 112.f, navTargetY = 112.f, navY = 112.f;
    float navElapsed = NAV_DUR;

    // Studio page crossfade + 8px upward entrance with 40ms stagger
    float pageElapsed = PAGE_DUR + STAGGER_STEP * 6.f;
    int lastPage = 0;

    // Hero / wallpaper crossfade
    int heroFrom = 0, heroTo = 0;
    float heroElapsed = HERO_DUR;

    // Toast animation
    float toastT = 0.f;
    bool toastVisible = false;

    // Smooth tweened numeric readouts
    bool numsInit = false;
    float dispCpu = 0.f, dispMem = 0.f, dispOurs = 0.f, dispPriv = 0.f, dispVol = 0.f;

    // Real-time telemetry rolling history (60 samples)
    std::array<float, HIST_N> cpuHist{};
    std::array<float, HIST_N> memHist{};
    bool histInit = false;
    int histCount = 0;

    // Dynamic Island smooth morph (0 = collapsed 216x34, 1 = expanded 424x284)
    float islandFrom = 0.f, islandTarget = 0.f, islandT = 0.f;
    float islandElapsed = ISLAND_OPEN_DUR;
    float islandTabX = 104.f, islandTabTarget = 104.f;
    bool islandTabInit = false;
    static constexpr float LIKE_DURATION = .220f;
    bool musicDirty = false;
    float likeElapsed = LIKE_DURATION, likePulse = 1.f;
    void pulseLike() {
        likeElapsed = 0.f;
        likePulse = 1.f;
        desktopActive = studioActive = true;
    }
    void stepLike(float dt) {
        likeElapsed = std::min(LIKE_DURATION, likeElapsed + dt);
        float t = 2.f * likeElapsed / LIKE_DURATION;
        likePulse = t < 1.f ? 1.f + .18f * easeOut(t) : 1.18f - .18f * easeOut(t - 1.f);
        if (likeElapsed >= LIKE_DURATION) likePulse = 1.f;
    }

    float waveAmp = 0.f; // 0 = flat paused seekbar, 1 = undulating living crimson sine wave

    // Visualizer widget sliding tab indicator
    float faceTabX = 12.f, faceTabTarget = 12.f;
    bool faceTabInit = false;

    // Fluid 60fps Dock motion
    bool dockNeedsPaint = false;
    float dockFocus = 0.f;
    float dockCursorX = -1000.f;
    float dockHideT = 0.f; // 0 = visible, 1 = tucked
    float dockTipT = 0.f;
    float dockTipX = 0.f;
    std::wstring dockTipText;
    DockLayout rail;
    bool dockHovered = false, dockHiddenTarget = false, dockZoomEnabled = true;
    bool dockCursorInit = false;
    int dockHotIdx = -1;
    float dockRawCursorX = 0;
    std::wstring volumeKey;
    int volumePercent = 0;
    float volumeTime = 0;

    // Smooth in-Dock drag-to-reorder & pin-by-drag (rail slot indices)
    bool dockReordering = false;
    bool dockDragPinAction = false;
    int dockDragFromSlot = -1;
    int dockDragToSlot = -1;
    int dockDragMinSlot = -1;
    int dockDragMaxSlot = -1;
    float dockDragX = 0.f;
    float dockDragTargetX = 0.f;
    float dockDragVelX = 0.f;
    float dockDragTilt = 0.f;
    float dockDragDropX = 0.f;
    float dockDragLiftT = 0.f;
    float dockDragPulse = 0.f;
    std::wstring dockDragTip;

    // Smooth drop-settle flight + landing crimson pulse after releasing mouse
    static constexpr float DROP_SETTLE_DUR = 0.22f;
    static constexpr float LAND_GLOW_DUR = 0.34f;
    std::wstring dockDropKey;
    float dockDropFromX = 0.f;
    float dockDropFromLift = 0.f;
    float dockDropFromScale = 1.f;
    float dockDropFromTilt = 0.f;
    float dockDropElapsed = DROP_SETTLE_DUR;
    float dockLandGlowElapsed = LAND_GLOW_DUR;

    bool dockDropping() const {
        return !dockDropKey.empty() &&
               (dockDropElapsed < DROP_SETTLE_DUR || dockLandGlowElapsed < LAND_GLOW_DUR);
    }

    // Interactive snow globe physics & lighting
    float globeSwirlVel = 0.f;
    float globeSwirlPhase = 0.f;
    float globeLitT = 1.f;
    float globeLitTarget = 1.f;

    static uint32_t keyOf(int scope, int id) {
        return (uint32_t(scope & 0xFFFF) << 16) | uint32_t(id & 0xFFFF);
    }

    static float navYForTab(int tab) {
        // Strict 4px grid: primary tabs start at y=112 (stride 40), system tabs start at y=360 (stride 40).
        return tab < 5 ? 112.f + tab * 40.f : 360.f + (tab - 5) * 40.f;
    }

    void onPageChange(int newPage) {
        if (newPage == lastPage) return;
        lastPage = newPage;
        navFromY = navY;
        navTargetY = navYForTab(newPage);
        navElapsed = 0.f;
        pageElapsed = 0.f;
        studioActive = true;
    }

    void snapPage(int pg) {
        lastPage = pg;
        navFromY = navTargetY = navY = navYForTab(pg);
        navElapsed = NAV_DUR;
        pageElapsed = PAGE_DUR + STAGGER_STEP * 6.f;
    }

    void onHeroChange(int fromSlot, int toSlot) {
        if (fromSlot == toSlot) return;
        heroFrom = fromSlot;
        heroTo = toSlot;
        heroElapsed = 0.f;
        studioActive = true;
    }

    void snapHero(int slot) {
        heroFrom = heroTo = slot;
        heroElapsed = HERO_DUR;
    }

    void setIsland(bool open) {
        float target = open ? 1.f : 0.f;
        if (fabsf(islandTarget - target) < 0.001f) return;
        islandFrom = islandT;
        islandTarget = target;
        islandElapsed = 0.f;
        desktopActive = true;
    }

    void snapIsland(bool open) {
        islandFrom = islandTarget = islandT = open ? 1.f : 0.f;
        islandElapsed = ISLAND_OPEN_DUR;
    }

    void setIslandTab(int idx, float x) {
        (void)idx;
        if (!islandTabInit) {
            islandTabInit = true;
            islandTabX = islandTabTarget = x;
        } else if (fabsf(islandTabTarget - x) > 0.25f) {
            islandTabTarget = x;
            desktopActive = true;
        }
    }

    void setFaceTab(int idx, float x) {
        (void)idx;
        if (!faceTabInit) {
            faceTabInit = true;
            faceTabX = faceTabTarget = x;
        } else if (fabsf(faceTabTarget - x) > 0.25f) {
            faceTabTarget = x;
            desktopActive = true;
        }
    }

    void triggerGlobe(bool isLit) {
        globeLitTarget = isLit ? 1.f : 0.f;
        globeSwirlVel = 5.2f;
        desktopActive = true;
    }

    bool installDock(DockLayout next) {
        bool changed = next.count != rail.count || next.to != rail.to;
        for (int i = 0; i < next.count && !changed; ++i) {
            auto &a = rail.slots[i], &b = next.slots[i];
            changed = a.key != b.key || a.action != b.action || a.to != b.to;
        }
        if (!changed && !(instant && rail.elapsed < DockLayout::DURATION)) return false;
        if (rail.count && !instant) {
            next.elapsed = 0;
            next.width = next.from = rail.width;
            for (int i = 0; i < next.count; ++i) {
                auto &slot = next.slots[i];
                if (auto *prev = rail.find(slot.key)) {
                    slot.x = slot.from = prev->x + prev->reorderOffset;
                    slot.zoom = prev->zoom;
                    slot.lift = prev->lift;
                    slot.hover = prev->hover;
                    slot.opacity = slot.fromOpacity = prev->opacity;
                } else {
                    slot.opacity = slot.fromOpacity = 0;
                }
            }
        }
        rail = std::move(next);
        dockHotIdx = -1;
        dockTipT = 0;
        dockHovered = dockCursorInit = false;
        dockNeedsPaint = desktopActive = true;
        return true;
    }

    void setDockInput(float x, int idx, bool zoomOn, const std::wstring &tip) {
        bool hovered = idx >= 0 && idx < rail.count;
        bool changed = (hovered != dockHovered) || (idx != dockHotIdx) ||
                       (hovered && fabsf(x - dockRawCursorX) > .5f);
        dockHovered = hovered;
        dockRawCursorX = x;
        dockZoomEnabled = zoomOn;
        dockHotIdx = hovered ? idx : -1;
        if (hovered) {
            if (dockTipText != tip) {
                dockTipText = tip;
                changed = true;
            }
            if (dockTipT < .02f) dockTipX = rail.slots[idx].x;
        } else dockCursorInit = false;
        if (changed) dockNeedsPaint = desktopActive = true;
    }

    void showVolume(const std::wstring &key, int percent) {
        volumeKey = key;
        volumePercent = percent;
        volumeTime = 1.1f;
        dockNeedsPaint = desktopActive = true;
    }

    void beginDockReorder(int slotIdx, int minSlot, int maxSlot, float railX, const std::wstring &tip) {
        if (slotIdx < 0 || slotIdx >= rail.count) return;
        dockReordering = true;
        dockDragPinAction = false;
        dockDragFromSlot = dockDragToSlot = slotIdx;
        dockDragMinSlot = minSlot;
        dockDragMaxSlot = maxSlot;
        dockDragX = dockDragTargetX = railX;
        dockDragVelX = dockDragTilt = 0.f;
        dockDragDropX = rail.slots[slotIdx].x;
        dockDragLiftT = 0.f;
        dockDragPulse = 0.f;
        dockDragTip = tip;
        dockDropKey.clear();
        dockDropElapsed = DROP_SETTLE_DUR;
        dockLandGlowElapsed = LAND_GLOW_DUR;
        dockNeedsPaint = desktopActive = true;
    }

    void updateDockReorder(float railX, int targetSlotIdx, bool isPinAction = false,
                           const std::wstring &tip = L"") {
        if (!dockReordering) return;
        dockDragTargetX = railX;
        if (targetSlotIdx >= 0 && targetSlotIdx < rail.count) dockDragToSlot = targetSlotIdx;
        dockDragPinAction = isPinAction;
        if (!tip.empty()) dockDragTip = tip;
        dockNeedsPaint = desktopActive = true;
    }

    void startDockDropSettle(const std::wstring &key, float fromX, float fromLift, float fromScale, float fromTilt) {
        dockDropKey = key;
        dockDropFromX = fromX;
        dockDropFromLift = fromLift;
        dockDropFromScale = fromScale;
        dockDropFromTilt = fromTilt;
        dockDropElapsed = 0.f;
        dockLandGlowElapsed = 0.f;
        dockNeedsPaint = desktopActive = true;
    }

    void endDockReorder() {
        dockReordering = false;
        dockDragPinAction = false;
        dockDragFromSlot = dockDragToSlot = dockDragMinSlot = dockDragMaxSlot = -1;
        dockDragVelX = dockDragTilt = dockDragLiftT = 0.f;
        dockDragTip.clear();
        for (int i = 0; i < rail.count; ++i) rail.slots[i].reorderOffset = 0.f;
        dockNeedsPaint = desktopActive = true;
    }

    void pushTelemetry(int cpu, int mem, float ours, float priv, int vol) {
        if (!numsInit) {
            numsInit = true;
            dispCpu = float(cpu);
            dispMem = float(mem);
            dispOurs = ours;
            dispPriv = priv;
            dispVol = float(vol);
        }
        if (!histInit) {
            histInit = true;
            for (int i = 0; i < HIST_N; ++i) {
                cpuHist[i] = float(cpu);
                memHist[i] = float(mem);
            }
            histCount = 1;
        } else {
            for (int i = 0; i < HIST_N - 1; ++i) {
                cpuHist[i] = cpuHist[i + 1];
                memHist[i] = memHist[i + 1];
            }
            cpuHist[HIST_N - 1] = float(cpu);
            memHist[HIST_N - 1] = float(mem);
            histCount = std::min(HIST_N, histCount + 1);
        }
    }

    float hover(int scope, int id, bool isHovered) {
        if (instant) return isHovered ? 1.f : 0.f;
        auto &st = ctrls[keyOf(scope, id)];
        st.seenFrame = frameNo;
        st.targetHover = isHovered;
        return st.hover;
    }

    float press(int scope, int id, bool isPressed) {
        if (instant) return isPressed ? 1.f : 0.f;
        auto &st = ctrls[keyOf(scope, id)];
        st.seenFrame = frameNo;
        st.targetPress = isPressed;
        return st.press;
    }

    float toggle(int scope, int id, bool on) {
        if (instant) return on ? 1.f : 0.f;
        auto &st = ctrls[keyOf(scope, id)];
        st.seenFrame = frameNo;
        float t = on ? 1.f : 0.f;
        if (!st.hasVal) {
            st.hasVal = true;
            st.val = t;
        }
        st.targetVal = t;
        return st.val;
    }

    float pageAlpha(int groupIdx = 0) const {
        if (instant) return 1.f;
        float delay = std::min(groupIdx, 5) * STAGGER_STEP;
        return easeOut(std::clamp((pageElapsed - delay) / PAGE_DUR, 0.f, 1.f));
    }

    float pageRise(int groupIdx = 0) const {
        if (instant) return 0.f;
        return 8.f * (1.f - pageAlpha(groupIdx));
    }

    float heroCrossfade() const {
        if (instant) return 1.f;
        return easeOut(std::clamp(heroElapsed / HERO_DUR, 0.f, 1.f));
    }

    float step(int targetCpu, int targetMem, float targetOurs, float targetPriv, int targetVol,
               bool toastWanted, bool isPaused, bool mediaPlaying = false) {
        if (!qpcInit) {
            QueryPerformanceFrequency(&qpcFreq);
            QueryPerformanceCounter(&qpcLast);
            qpcInit = true;
        }
        LARGE_INTEGER cur{};
        QueryPerformanceCounter(&cur);
        float dt = qpcFreq.QuadPart > 0
                       ? float(double(cur.QuadPart - qpcLast.QuadPart) / double(qpcFreq.QuadPart))
                       : 0.016f;
        if (dt < 0.0005f) return 0.f;
        qpcLast = cur;
        dt = std::clamp(dt, 0.001f, 0.05f);
        ++frameNo;

        bool sAct = false;
        bool dAct = false;
        uint32_t dMask = 0;

        // 1. Per-control hover / press / toggle smoothing
        for (auto it = ctrls.begin(); it != ctrls.end();) {
            auto &st = it->second;
            int scope = int(it->first >> 16);
            float nh = damp(st.hover, st.targetHover ? 1.f : 0.f, 20.f, dt);
            float np = damp(st.press, st.targetPress ? 1.f : 0.f, 32.f, dt);
            float nv = st.hasVal ? damp(st.val, st.targetVal, 18.f, dt) : st.val;
            bool moved = (nh != st.hover) || (np != st.press) || (st.hasVal && nv != st.val);
            st.hover = nh;
            st.press = np;
            st.val = nv;
            if (moved) {
                if (scope == STUDIO)
                    sAct = true;
                else if (scope >= 0 && scope < WALL) {
                    dAct = true;
                    dMask |= (1u << scope);
                }
            }
            if (!moved && !st.targetHover && !st.targetPress && !st.hasVal &&
                (frameNo - st.seenFrame) > 240)
                it = ctrls.erase(it);
            else
                ++it;
        }

        // 2. Sidebar sliding highlight
        if (navElapsed < NAV_DUR) {
            navElapsed = std::min(NAV_DUR, navElapsed + dt);
            navY = lerp(navFromY, navTargetY, easeOut(navElapsed / NAV_DUR));
            sAct = true;
        } else {
            navY = navTargetY;
        }

        // 3. Page transition
        float pageTotal = PAGE_DUR + STAGGER_STEP * 5.f;
        if (pageElapsed < pageTotal) {
            pageElapsed = std::min(pageTotal, pageElapsed + dt);
            sAct = true;
        }

        // 4. Hero crossfade
        if (heroElapsed < HERO_DUR) {
            heroElapsed = std::min(HERO_DUR, heroElapsed + dt);
            sAct = true;
        }

        // 5. Toast slide + fade
        float toastTarget = toastWanted ? 1.f : 0.f;
        float nt = damp(toastT, toastTarget, toastWanted ? 16.f : 20.f, dt);
        if (nt != toastT) {
            toastT = nt;
            sAct = true;
        }
        toastVisible = toastT > 0.01f;

        // 6. Smooth tweened numbers
        if (numsInit) {
            float nc = damp(dispCpu, float(targetCpu), 9.f, dt, 0.05f);
            float nm = damp(dispMem, float(targetMem), 9.f, dt, 0.05f);
            float no = damp(dispOurs, targetOurs, 8.f, dt, 0.02f);
            float npr = damp(dispPriv, targetPriv, 8.f, dt, 0.02f);
            float nvl = damp(dispVol, float(targetVol), 16.f, dt, 0.1f);
            if (nc != dispCpu || nm != dispMem || no != dispOurs || npr != dispPriv) {
                dispCpu = nc;
                dispMem = nm;
                dispOurs = no;
                dispPriv = npr;
                sAct = true;
                dMask |= (1u << SYSTEMINFO) | (1u << BARR); // SYSTEMINFO | BARR
            }
            if (nvl != dispVol) {
                dispVol = nvl;
                dMask |= (1u << ISLAND) | (1u << BARR); // ISLAND | BARR
            }
        }

        // 7. Dynamic Island morph & sliding tab pill
        float isDur = islandTarget > islandFrom ? ISLAND_OPEN_DUR : ISLAND_CLOSE_DUR;
        if (islandElapsed < isDur) {
            islandElapsed = std::min(isDur, islandElapsed + dt);
            islandT = lerp(islandFrom, islandTarget, easeOut(islandElapsed / isDur));
            dAct = true;
            dMask |= (1u << ISLAND); // ISLAND
        } else {
            islandT = islandTarget;
        }
        if (islandTabInit) {
            float ntx = damp(islandTabX, islandTabTarget, 22.f, dt, 0.1f);
            if (ntx != islandTabX) {
                islandTabX = ntx;
                dAct = true;
                dMask |= (1u << ISLAND);
            }
        }
        float waveTarget = (mediaPlaying && !isPaused) ? 1.f : 0.f;
        if (std::exchange(musicDirty, false)) {
            dAct = sAct = true;
            dMask |= (1u << ISLAND) | (1u << MUSIC);
        }
        if (likeElapsed < LIKE_DURATION) {
            stepLike(dt);
            dAct = sAct = true;
            dMask |= (1u << ISLAND) | (1u << MUSIC);
        }
        float nw = damp(waveAmp, waveTarget, 9.f, dt, 0.002f);
        if (nw != waveAmp) {
            waveAmp = nw;
            dAct = true;
            dMask |= (1u << ISLAND) | (1u << MUSIC); // ISLAND | MUSIC
        }

        // 8. Visualizer widget sliding tab
        if (faceTabInit) {
            float nfx = damp(faceTabX, faceTabTarget, 22.f, dt, 0.1f);
            if (nfx != faceTabX) {
                faceTabX = nfx;
                dAct = true;
                dMask |= (1u << FACE); // FACE
            }
        }

        // 9. Fluid 60fps Dock magnification, cursor smoothing, tooltip & autohide
        float nFocus = damp(dockFocus, dockHovered ? 1.f : 0.f, 16.f, dt);
        if (nFocus != dockFocus) {
            dockFocus = nFocus;
            dAct = true;
            dMask |= (1u << DOCK); // DOCK
        }
        if (dockHovered) {
            float ncx = dockCursorInit ? damp(dockCursorX, dockRawCursorX, 26.f, dt, .15f) : dockRawCursorX;
            dockCursorInit = true;
            if (ncx != dockCursorX) {
                dockCursorX = ncx;
                dAct = true;
                dMask |= (1u << DOCK);
            }
        }
        if (volumeTime > 0) {
            volumeTime = std::max(0.f, volumeTime - dt);
            dAct = true;
            dMask |= 1u << DOCK;
        }
        if (rail.elapsed < DockLayout::DURATION) {
            rail.elapsed = std::min(DockLayout::DURATION, rail.elapsed + dt);
            float f = easeOut(rail.elapsed / DockLayout::DURATION);
            rail.width = lerp(rail.from, rail.to, f);
            for (int i = 0; i < rail.count; ++i) {
                auto &slot = rail.slots[i];
                slot.x = lerp(slot.from, slot.to, f);
                slot.opacity = lerp(slot.fromOpacity, 1.f, f);
            }
            dAct = true;
            dMask |= 1u << DOCK;
        }
        for (int i = 0; i < rail.count; ++i) {
            auto &slot = rail.slots[i];
            float z = 0.f;
            if (!dockReordering && dockZoomEnabled && dockFocus > .001f) {
                float dx = (dockCursorX - slot.x) / 56.f;
                z = expf(-.5f * dx * dx) * dockFocus;
                if (z < .01f) z = 0.f;
            }
            float targetOff = 0.f;
            if (dockReordering && dockDragFromSlot >= 0 && dockDragToSlot >= 0 && i != dockDragFromSlot) {
                if (dockDragFromSlot < dockDragToSlot && i > dockDragFromSlot && i <= dockDragToSlot && i > 0)
                    targetOff = rail.slots[i - 1].x - slot.x;
                else if (dockDragFromSlot > dockDragToSlot && i >= dockDragToSlot && i < dockDragFromSlot &&
                         i + 1 < rail.count)
                    targetOff = rail.slots[i + 1].x - slot.x;
            }
            float ns = damp(slot.zoom, z, 22.f, dt);
            float nl = damp(slot.lift, z * 14.f, 22.f, dt, .02f);
            float nh = damp(slot.hover, (!dockReordering && i == dockHotIdx) ? 1.f : 0.f, 20.f, dt);
            float noff = damp(slot.reorderOffset, targetOff, 22.f, dt, .1f);
            if (ns != slot.zoom || nl != slot.lift || nh != slot.hover || noff != slot.reorderOffset) {
                slot.zoom = ns;
                slot.lift = nl;
                slot.hover = nh;
                slot.reorderOffset = noff;
                dAct = true;
                dMask |= 1u << DOCK;
            }
        }
        float nDragLift = damp(dockDragLiftT, dockReordering ? 1.f : 0.f, 24.f, dt);
        if (nDragLift != dockDragLiftT) {
            dockDragLiftT = nDragLift;
            dAct = true;
            dMask |= 1u << DOCK;
        }
        if (dockReordering) {
            float prevX = dockDragX;
            dockDragX = damp(dockDragX, dockDragTargetX, 42.f, dt, .08f);
            dockDragVelX = (dockDragX - prevX) / std::max(dt, 0.004f);
            float targetTilt = std::clamp(dockDragVelX * 0.015f, -10.f, 10.f);
            dockDragTilt = damp(dockDragTilt, targetTilt, 18.f, dt, .02f);
            dockDragPulse += dt * 4.4f;
            if (dockDragToSlot >= 0 && dockDragToSlot < rail.count) {
                dockDragDropX = damp(dockDragDropX, rail.slots[dockDragToSlot].x, 26.f, dt, .12f);
            }
            dAct = true;
            dMask |= 1u << DOCK;
        }
        if (dockDropping()) {
            dockDropElapsed = std::min(DROP_SETTLE_DUR, dockDropElapsed + dt);
            dockLandGlowElapsed = std::min(LAND_GLOW_DUR, dockLandGlowElapsed + dt);
            dAct = true;
            dMask |= 1u << DOCK;
            if (dockDropElapsed >= DROP_SETTLE_DUR && dockLandGlowElapsed >= LAND_GLOW_DUR) {
                dockDropKey.clear();
            }
        }
        float nHide = damp(dockHideT, dockHiddenTarget ? 1.f : 0.f, 15.f, dt);
        if (nHide != dockHideT) {
            dockHideT = nHide;
            dAct = true;
            dMask |= (1u << DOCK);
        }
        float tipTarget = (dockHotIdx >= 0 && !dockTipText.empty()) ? 1.f : 0.f;
        float nTipT = damp(dockTipT, tipTarget, 22.f, dt);
        if (nTipT != dockTipT) {
            dockTipT = nTipT;
            dAct = true;
            dMask |= (1u << DOCK);
        }
        if (dockHotIdx >= 0) {
            float targetTX = rail.slots[dockHotIdx].x;
            float nTipX = damp(dockTipX, targetTX, 22.f, dt, 0.15f);
            if (nTipX != dockTipX) {
                dockTipX = nTipX;
                dAct = true;
                dMask |= (1u << DOCK);
            }
        }

        // 10. Snow globe swirl decay & lighting transition
        if (!isPaused) {
            globeSwirlPhase += (0.55f + globeSwirlVel) * dt;
            if (globeSwirlVel > 0.01f) {
                globeSwirlVel *= expf(-1.35f * dt);
                if (globeSwirlVel < 0.01f) globeSwirlVel = 0.f;
                dAct = true;
                dMask |= (1u << GLOBE); // GLOBE
            }
        }
        float nLit = damp(globeLitT, globeLitTarget, 12.f, dt);
        if (nLit != globeLitT) {
            globeLitT = nLit;
            dAct = true;
            dMask |= (1u << GLOBE);
        }

        studioActive = sAct;
        desktopActive = dAct;
        dirtyTiles = dMask;
        return dt;
    }

    bool hasStudioAnimation() const { return studioActive; }
    bool hasDesktopAnimation() const { return desktopActive; }
    bool hasActiveAnimation() const { return studioActive || desktopActive; }
    bool tileDirty(int kind) const { return kind >= 0 && kind < WALL && (dirtyTiles & (1u << kind)) != 0; }
};

inline MotionEngine motion;
