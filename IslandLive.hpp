#pragma once
// Dynamic Island 2.0: Live System OSD Pills (Volume, Keyboard RU/EN, Clipboard Copy, Focus)
// + In-Memory Clipboard History Manager (privacy-first, never persisted to disk).

namespace island2 {

enum OsdKind { OSD_NONE = 0, OSD_VOLUME, OSD_LANG, OSD_CLIP, OSD_FOCUS };

struct ClipEntry {
    wstring text;
    wstring preview;
    wstring timeLabel;
};

inline wstring sanitizePreview(const wstring &raw, size_t maxChars = 44) {
    wstring out;
    out.reserve(min(raw.size(), maxChars + 4));
    bool prevSpace = true;
    for (wchar_t ch : raw) {
        if (ch == L'\r' || ch == L'\n' || ch == L'\t' || ch == L' ') {
            if (!prevSpace) {
                out.push_back(L' ');
                prevSpace = true;
            }
        } else if (ch >= 0x20) {
            out.push_back(ch);
            prevSpace = false;
            if (out.size() >= maxChars + 1) break;
        }
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    if (out.size() > maxChars) {
        out.resize(maxChars - 1);
        out.push_back(L'…');
    }
    return out;
}

struct State {
    // Live System OSD pill
    OsdKind kind = OSD_NONE;
    wstring title;
    wstring detail;
    float value = 0.f;
    bool muted = false;
    Ticks startAt = 0;
    Ticks endAt = 0;

    // Smooth collapsed Island pill width morphing (216 normal <-> 268 OSD <-> 344 live lyrics)
    float pillW = 216.f;
    float pillTargetW = 216.f;
    Ticks lastStepAt = 0;

    // Trackers for live OS changes (initialized on first tick after startup grace)
    bool trackersInit = false;
    int lastVol = -1;
    bool lastMuted = false;
    wstring lastLang;

    // In-memory clipboard history (never written to disk)
    static constexpr size_t MAX_CLIPS = 8;
    vector<ClipEntry> clips;
    bool selfCopyGuard = false;
    Ticks selfCopyUntil = 0;
    int copiedFlashIdx = -1;
    Ticks copiedFlashUntil = 0;

    bool osdActive(Ticks n) const {
        return kind != OSD_NONE && n < endAt + 260;
    }

    float osdAlpha(Ticks n) const {
        if (kind == OSD_NONE || n >= endAt + 260) return 0.f;
        if (motion.instant) return 1.f;
        if (n < startAt + 140) return MotionEngine::easeOut(clamp(float(n - startAt) / 140.f, 0.f, 1.f));
        if (n >= endAt) return 1.f - MotionEngine::easeOut(clamp(float(n - endAt) / 260.f, 0.f, 1.f));
        return 1.f;
    }

    void triggerOsd(OsdKind k, const wstring &t, const wstring &d, float val, bool isMuted, int durMs) {
        Ticks n = now();
        if (kind == k && n < endAt) {
            // Smooth in-place update without re-triggering fade-in flicker (e.g. holding volume key)
            title = t;
            detail = d;
            value = val;
            muted = isMuted;
            endAt = n + Ticks(durMs);
            return;
        }
        kind = k;
        title = t;
        detail = d;
        value = val;
        muted = isMuted;
        startAt = n;
        endAt = n + Ticks(durMs);
    }

    void showVolume(int level, bool isMuted) {
        triggerOsd(OSD_VOLUME, isMuted ? tr(L"Без звука", L"Muted") : fmt(L"%d%%", clamp(level, 0, 100)), L"",
                   clamp(level / 100.f, 0.f, 1.f), isMuted, 1650);
    }

    void showLang(const wstring &lang) {
        if (lang.empty()) return;
        triggerOsd(OSD_LANG, lang, tr(L"Раскладка", L"Layout"), 0.f, false, 1250);
    }

    void showClip(const wstring &preview) {
        triggerOsd(OSD_CLIP, tr(L"Скопировано", L"Copied"), preview, 0.f, false, 1350);
    }

    void showFocus(const wstring &msg) {
        triggerOsd(OSD_FOCUS, msg, tr(L"Фокус", L"Focus"), 0.f, false, 2300);
    }

    // Push a text snippet into in-memory history (deduplicated, newest first)
    bool pushClipText(const wstring &raw, const wstring &timeLbl) {
        wstring prev = sanitizePreview(raw, 46);
        if (prev.empty()) return false;
        wstring stored = raw.size() > 4096 ? raw.substr(0, 4096) : raw;
        for (size_t i = 0; i < clips.size(); ++i) {
            if (clips[i].text == stored) {
                if (i == 0) {
                    clips[0].timeLabel = timeLbl;
                    return false;
                }
                ClipEntry e = std::move(clips[i]);
                e.timeLabel = timeLbl;
                clips.erase(clips.begin() + ptrdiff_t(i));
                clips.insert(clips.begin(), std::move(e));
                return true;
            }
        }
        clips.insert(clips.begin(), {std::move(stored), std::move(prev), timeLbl});
        if (clips.size() > MAX_CLIPS) clips.resize(MAX_CLIPS);
        return true;
    }

    // Called from mainWnd on WM_CLIPBOARDUPDATE
    bool onClipboardUpdate(bool allowOsd) {
        Ticks n = now();
        if (selfCopyGuard && n < selfCopyUntil) {
            selfCopyGuard = false;
            return false;
        }
        selfCopyGuard = false;
        if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return false;
        if (!OpenClipboard(mainWnd)) return false;
        static UINT excluded = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
        static UINT history = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
        static UINT cloud = RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
        auto optedOut = [](UINT format) {
            if (!format || !IsClipboardFormatAvailable(format)) return false;
            HANDLE data = GetClipboardData(format);
            if (!data || GlobalSize(data) < sizeof(DWORD)) return true;
            auto value = static_cast<const DWORD *>(GlobalLock(data));
            bool skip = !value || *value == 0;
            if (value) GlobalUnlock(data);
            return skip;
        };
        if ((excluded && IsClipboardFormatAvailable(excluded)) || optedOut(history) || optedOut(cloud)) {
            CloseClipboard();
            return false;
        }
        wstring text;
        if (HANDLE hg = GetClipboardData(CF_UNICODETEXT)) {
            if (const wchar_t *ptr = (const wchar_t *)GlobalLock(hg)) {
                size_t len = wcsnlen(ptr, 4096);
                text.assign(ptr, len);
                GlobalUnlock(hg);
            }
        }
        CloseClipboard();
        if (text.size() >= 48 && text.find_first_of(L" \t\r\n") == wstring::npos) return false;
        wstring preview = sanitizePreview(text, 28);
        if (preview.empty()) return false;
        pushClipText(text, hourStr(today()));
        if (allowOsd && p.osd) showClip(preview);
        return true;
    }

    bool copyText(const wstring &txt) {
        if (txt.empty()) return false;
        if (!OpenClipboard(mainWnd)) return false;
        bool ok = false;
        if (EmptyClipboard()) {
            size_t bytes = (txt.size() + 1) * sizeof(wchar_t);
            if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
                if (void *dst = GlobalLock(hg)) {
                    memcpy(dst, txt.c_str(), bytes);
                    GlobalUnlock(hg);
                    selfCopyGuard = true;
                    selfCopyUntil = now() + 500;
                    if (SetClipboardData(CF_UNICODETEXT, hg)) {
                        ok = true;
                    } else {
                        GlobalFree(hg);
                        selfCopyGuard = false;
                    }
                } else {
                    GlobalFree(hg);
                }
            }
        }
        CloseClipboard();
        return ok;
    }

    bool copyClipBack(size_t idx) {
        if (idx >= clips.size()) return false;
        bool ok = copyText(clips[idx].text);
        if (ok) {
            copiedFlashIdx = int(idx);
            copiedFlashUntil = now() + 1100;
        }
        return ok;
    }

    void clearClips() {
        clips.clear();
        copiedFlashIdx = -1;
        copiedFlashUntil = 0;
    }

    // Returns true if Island needs repainting due to OSD/width morph/lyric stretch
    bool step(Ticks n, bool quietEnv, bool hasActiveLyric) {
        // Expire OSD after fade-out
        if (kind != OSD_NONE && n >= endAt + 260) {
            kind = OSD_NONE;
        }

        // Observe live Volume/Mute and Keyboard Layout changes (after 2s startup grace)
        if (!testing && deskOn() && p.island && p.osd && !quietEnv && sound.volumeReady) {
            if (!trackersInit) {
                if (n > epoch + 2200) {
                    lastVol = sound.level;
                    lastMuted = sound.muted;
                    lastLang = keyboardLang();
                    trackersInit = true;
                }
            } else {
                if (sound.level != lastVol || sound.muted != lastMuted) {
                    lastVol = sound.level;
                    lastMuted = sound.muted;
                    showVolume(sound.level, sound.muted);
                }
                wstring curLang = keyboardLang();
                if (!curLang.empty() && curLang != lastLang) {
                    lastLang = curLang;
                    if (kind != OSD_VOLUME || n >= endAt) showLang(curLang);
                }
            }
        }

        // Target collapsed notch width: 216 normal, 268 volume/clip OSD, 236 lang OSD, 344 synced lyrics
        if (osdActive(n)) {
            pillTargetW = (kind == OSD_LANG) ? 236.f : 276.f;
        } else if (hasActiveLyric) {
            pillTargetW = 344.f;
        } else {
            pillTargetW = 216.f;
        }

        float dt = lastStepAt ? clamp(float(n - lastStepAt) / 1000.f, 0.001f, 0.05f) : 0.016f;
        lastStepAt = n;
        bool movedW = false;
        if (motion.instant) {
            pillW = pillTargetW;
        } else {
            float nextW = MotionEngine::damp(pillW, pillTargetW, 14.f, dt, 0.4f);
            if (fabsf(nextW - pillW) > 0.05f) {
                pillW = nextW;
                movedW = true;
            }
        }
        bool flashActive = (copiedFlashIdx >= 0 && n < copiedFlashUntil);
        if (copiedFlashIdx >= 0 && n >= copiedFlashUntil) copiedFlashIdx = -1;
        return osdActive(n) || movedW || flashActive;
    }

    int collapsedCanvasW(Ticks n, bool hasActiveLyric) const {
        if (osdActive(n) || hasActiveLyric || pillW > 218.f) return 356;
        return 216;
    }
};

inline State state;

} // namespace island2
