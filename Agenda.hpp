#pragma once
namespace notesAnim {
inline int expandedIdx = -1;
inline int renderIdx = -1;
inline int copiedIdx = -1;
inline float expandT = 0.f;
inline int targetExpandedH = 252;
inline Ticks lastStepMs = 0;
inline Ticks copiedUntil = 0;
inline bool copiedInIsland = false;
inline wstring lastCopiedText;

inline float easeOutCubic(float t) {
    float u = 1.f - clamp(t, 0.f, 1.f);
    return 1.f - u * u * u;
}

inline void open(int idx, int expandedH) {
    expandedIdx = idx;
    renderIdx = idx;
    targetExpandedH = clamp(expandedH, 228, 420);
    lastStepMs = now();
    if (motion.instant) expandT = 1.f;
}

inline void close() {
    expandedIdx = -1;
    lastStepMs = now();
    if (motion.instant) {
        expandT = 0.f;
        renderIdx = -1;
    }
}

inline void toggle(int idx, int expandedH) {
    if (expandedIdx == idx) close();
    else open(idx, expandedH);
}

inline void onCopied(int idx, const wstring &txt, bool inIsland) {
    copiedIdx = idx;
    copiedUntil = now() + 1350;
    copiedInIsland = inIsland;
    lastCopiedText = txt;
}

inline float copyPulse(int idx, Ticks n) {
    if (copiedIdx != idx || n >= copiedUntil) return 0.f;
    return clamp(float(copiedUntil - n) / 1350.f, 0.f, 1.f);
}

inline void onErase(int idx) {
    auto fixIdx = [idx](int &v) {
        if (v == idx) v = -1;
        else if (v > idx) --v;
    };
    fixIdx(expandedIdx);
    fixIdx(renderIdx);
    fixIdx(copiedIdx);
    if (expandedIdx < 0) {
        if (renderIdx < 0) expandT = 0.f;
    }
    if (copiedIdx < 0) copiedUntil = 0;
}

inline void validate(int count) {
    if (expandedIdx >= count) expandedIdx = -1;
    if (renderIdx >= count) {
        renderIdx = expandedIdx;
        if (renderIdx < 0) expandT = 0.f;
    }
    if (copiedIdx >= count) {
        copiedIdx = -1;
        copiedUntil = 0;
    }
}

inline bool activeHeight() {
    return expandedIdx >= 0 || expandT > 0.002f;
}

inline int canvasHeight(int baseH) {
    return activeHeight() ? max(baseH, targetExpandedH) : baseH;
}

inline float visualHeight(int baseH) {
    float hi = float(max(baseH, targetExpandedH));
    return float(baseH) + (hi - float(baseH)) * easeOutCubic(expandT);
}

inline bool step(Ticks n) {
    float target = expandedIdx >= 0 ? 1.f : 0.f;
    bool moving = false;
    if (motion.instant) {
        expandT = target;
        if (expandedIdx < 0) renderIdx = -1;
    } else if (fabsf(expandT - target) > 0.002f) {
        moving = true; // Always repaint the final settle frame so HWND shrinks cleanly
        float dt = lastStepMs ? clamp(float(n - lastStepMs) / 1000.f, 0.001f, 0.05f) : 0.016f;
        float speed = target > expandT ? 14.5f : 16.5f;
        expandT += (target - expandT) * (1.f - expf(-dt * speed));
        if (fabsf(expandT - target) <= 0.003f) {
            expandT = target;
            if (expandedIdx < 0) renderIdx = -1;
        }
    } else if (expandedIdx < 0) {
        expandT = 0.f;
        renderIdx = -1;
    }
    lastStepMs = n;
    bool copyActive = copiedIdx >= 0 && n < copiedUntil;
    if (copiedIdx >= 0 && n >= copiedUntil) {
        copiedIdx = -1;
        copiedInIsland = false;
        moving = true; // Final clean repaint to settle icon back to copy glyph
    }
    return moving || copyActive;
}
} // namespace notesAnim

namespace calAnim {
inline int activeDay = 0;      // 1..31 when day notes drawer is open, 0 = month grid
inline int renderDay = 0;      // preserved during smooth close animation
inline SYSTEMTIME activeDate{};
inline int pageFirst = 0;      // 0 or 4 for pagination (up to 8 notes/day)
inline int expandedIdx = -1;   // 0..7 when viewing a single note fully expanded
inline int renderNoteIdx = -1; // preserved during smooth single-note collapse
inline int copiedIdx = -1;
inline float drawerT = 0.f;    // 0 = month grid, 1 = day drawer
inline float noteT = 0.f;      // 0 = day list, 1 = expanded full note card
inline int targetH = 256;
inline Ticks lastStepMs = 0;
inline Ticks copiedUntil = 0;
inline wstring lastCopiedText;

inline float easeOutCubic(float t) {
    float u = 1.f - clamp(t, 0.f, 1.f);
    return 1.f - u * u * u;
}

inline void openDay(SYSTEMTIME dt) {
    activeDay = dt.wDay;
    renderDay = dt.wDay;
    activeDate = dt;
    pageFirst = 0;
    expandedIdx = -1;
    renderNoteIdx = -1;
    noteT = 0.f;
    targetH = 256;
    lastStepMs = now();
    if (motion.instant) drawerT = 1.f;
}

inline void closeDay() {
    activeDay = 0;
    expandedIdx = -1;
    lastStepMs = now();
    if (motion.instant) {
        drawerT = 0.f;
        noteT = 0.f;
        renderDay = 0;
        renderNoteIdx = -1;
        targetH = 256;
    }
}

inline void openNote(int idx, int expandedH) {
    expandedIdx = idx;
    renderNoteIdx = idx;
    targetH = clamp(expandedH, 256, 420);
    lastStepMs = now();
    if (motion.instant) noteT = 1.f;
}

inline void closeNote() {
    expandedIdx = -1;
    lastStepMs = now();
    if (motion.instant) {
        noteT = 0.f;
        renderNoteIdx = -1;
        targetH = 256;
    }
}

inline void onCopied(int idx, const wstring &txt) {
    copiedIdx = idx;
    copiedUntil = now() + 1350;
    lastCopiedText = txt;
}

inline float copyPulse(int idx, Ticks n) {
    if (copiedIdx != idx || n >= copiedUntil) return 0.f;
    return clamp(float(copiedUntil - n) / 1350.f, 0.f, 1.f);
}

inline void onEraseNote(int idx, int newCount) {
    if (expandedIdx == idx) closeNote();
    else if (expandedIdx > idx) --expandedIdx;
    if (renderNoteIdx == idx && expandedIdx < 0) {
        renderNoteIdx = -1;
        noteT = 0.f;
    } else if (renderNoteIdx > idx) --renderNoteIdx;
    if (copiedIdx == idx) {
        copiedIdx = -1;
        copiedUntil = 0;
    } else if (copiedIdx > idx) --copiedIdx;
    if (pageFirst >= newCount) pageFirst = 0;
}

inline bool activeHeight() {
    return expandedIdx >= 0 || noteT > 0.002f;
}

inline int canvasHeight(int baseH) {
    return activeHeight() ? max(baseH, targetH) : baseH;
}

inline float visualHeight(int baseH) {
    float hi = float(max(baseH, targetH));
    return float(baseH) + (hi - float(baseH)) * easeOutCubic(clamp(noteT, 0.f, 1.f));
}

inline bool step(Ticks n) {
    float targetD = activeDay > 0 ? 1.f : 0.f;
    float targetN = (activeDay > 0 && expandedIdx >= 0) ? 1.f : 0.f;
    bool moving = false;
    float dt = lastStepMs ? clamp(float(n - lastStepMs) / 1000.f, 0.001f, 0.05f) : 0.016f;
    if (motion.instant) {
        drawerT = targetD;
        noteT = targetN;
        if (activeDay <= 0) renderDay = 0;
        if (expandedIdx < 0) {
            renderNoteIdx = -1;
            targetH = 256;
        }
    } else {
        auto advance = [&](float &cur, float tgt, float spOpen, float spClose) {
            if (fabsf(cur - tgt) > 0.002f) {
                moving = true; // Always repaint the final settle frame so HWND shrinks cleanly
                float sp = tgt > cur ? spOpen : spClose;
                cur += (tgt - cur) * (1.f - expf(-dt * sp));
                if (fabsf(cur - tgt) <= 0.003f) cur = tgt;
            } else {
                cur = tgt;
            }
        };
        advance(drawerT, targetD, 15.f, 17.f);
        advance(noteT, targetN, 14.5f, 16.5f);
        if (activeDay <= 0 && drawerT <= 0.002f) renderDay = 0;
        if (expandedIdx < 0 && noteT <= 0.002f) {
            renderNoteIdx = -1;
            targetH = 256;
        }
    }
    lastStepMs = n;
    bool copyActive = copiedIdx >= 0 && n < copiedUntil;
    if (copiedIdx >= 0 && n >= copiedUntil) {
        copiedIdx = -1;
        moving = true;
    }
    return moving || copyActive;
}
} // namespace calAnim

namespace agenda {
constexpr wchar_t NOTE_SEP = L'\x001E';
constexpr int MAX_DAY_NOTES = 8;

inline vector<wstring> splitNotes(const wstring &raw) {
    vector<wstring> out;
    if (raw.empty()) return out;
    size_t start = 0;
    while (start <= raw.size() && int(out.size()) < MAX_DAY_NOTES) {
        size_t sep = raw.find(NOTE_SEP, start);
        wstring part = (sep == wstring::npos) ? raw.substr(start) : raw.substr(start, sep - start);
        // Trim whitespace-only entries
        size_t a = part.find_first_not_of(L" \t\r\n");
        if (a != wstring::npos) {
            size_t b = part.find_last_not_of(L" \t\r\n");
            out.push_back(part.substr(a, b - a + 1));
        }
        if (sep == wstring::npos) break;
        start = sep + 1;
    }
    return out;
}

inline wstring joinNotes(const vector<wstring> &list) {
    wstring out;
    int added = 0;
    for (const auto &raw : list) {
        if (added >= MAX_DAY_NOTES) break;
        wstring clean;
        clean.reserve(raw.size());
        for (wchar_t ch : raw) {
            if (ch != NOTE_SEP && ch != L'\r' && ch != L'\n') clean.push_back(ch);
        }
        size_t a = clean.find_first_not_of(L" \t");
        if (a == wstring::npos) continue;
        size_t b = clean.find_last_not_of(L" \t");
        if (added > 0) out.push_back(NOTE_SEP);
        out += clean.substr(a, b - a + 1);
        ++added;
    }
    return out;
}

inline int dateKey(SYSTEMTIME dt) { return dt.wYear*10000 + dt.wMonth*100 + dt.wDay; }
inline bool newDay(Pref &cfg, int todayKey) {
    if (cfg.taskDay == todayKey) return false;
    if (cfg.taskDay) cfg.done &= ~cfg.daily;
    cfg.taskDay = todayKey;
    return true;
}
inline void erase(Pref &cfg, int i) {
    if (i<0 || i>=int(cfg.tasks.size())) return;
    cfg.tasks.erase(cfg.tasks.begin()+i);
    auto shift=[i](int v){return (v&((1<<i)-1)) | ((v>>(i+1))<<i);};
    cfg.daily=shift(cfg.daily);
    cfg.done=shift(cfg.done);
    notesAnim::onErase(i);
}
inline int firstTask=0;
inline vector<int> order(const Pref &cfg) {
    vector<int> v;
    for(int state=0;state<2;state++)
        for(int i=0;i<int(cfg.tasks.size());i++)
            if(((cfg.done>>i)&1)==state)v.push_back(i);
    return v;
}
inline SYSTEMTIME month{};
inline wstring notes[32];
inline bool followToday=true;
inline int days(SYSTEMTIME dt) {
    constexpr int n[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
    int y=dt.wYear;
    return n[dt.wMonth]+(dt.wMonth==2 && !(y%4) && (y%100 || !(y%400)));
}
inline SYSTEMTIME offset(SYSTEMTIME dt,int add) {
    int m=clamp(int(dt.wYear)*12+dt.wMonth-1+add,1601*12,9999*12+11);
    SYSTEMTIME result{};
    result.wYear=WORD(m/12);
    result.wMonth=WORD(m%12+1);
    result.wDay=1;
    FILETIME ft{};
    if(SystemTimeToFileTime(&result,&ft)) FileTimeToSystemTime(&ft,&result);
    return result;
}
// ASCII-safe storage keeps UTF-16, punctuation and quoted text intact on any system locale.
inline wstring pack(const wstring &s) {
    wstring out;
    for(unsigned ch:s)
        for(int n=12;n>=0;n-=4)out+=L"0123456789ABCDEF"[(ch>>n)&15];
    return out;
}
inline wstring unpack(const wstring &s) {
    wstring out;
    if(s.size()%4)return {};
    int v=0;
    for(size_t j=0;j<s.size();++j){
        auto ch=s[j];
        int n=(ch>=L'0' && ch<=L'9')?ch-L'0':(ch>=L'A' && ch<=L'F')?ch-L'A'+10:-1;
        if(n<0)return {};
        v=v*16+n;
        if(j%4==3){out+=wchar_t(v);v=0;}
    }
    return out;
}
inline wstring noteFile(){return folder+L"\\agenda.ini";}
inline wstring group(SYSTEMTIME dt){return num(dt.wYear*100+dt.wMonth);}
inline bool write(const wstring &file,SYSTEMTIME dt,const wstring &value){
    if (value.empty()) {
        if (!PathFileExistsW(file.c_str())) return true;
        WritePrivateProfileStringW(group(dt).c_str(), num(dt.wDay).c_str(), nullptr, file.c_str());
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, file.c_str());
        wchar_t verify[8]{};
        return GetPrivateProfileStringW(group(dt).c_str(), num(dt.wDay).c_str(), L"", verify, 8, file.c_str()) == 0;
    }
    if (!folder.empty()) CreateDirectoryW(folder.c_str(), nullptr);
    bool ok = WritePrivateProfileStringW(group(dt).c_str(), num(dt.wDay).c_str(), pack(value).c_str(), file.c_str()) != 0;
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, file.c_str());
    return ok;
}
inline wstring read(const wstring &file,SYSTEMTIME dt){
    vector<wchar_t> buf(16384, 0);
    DWORD len = GetPrivateProfileStringW(group(dt).c_str(), num(dt.wDay).c_str(), L"", buf.data(), DWORD(buf.size()), file.c_str());
    return len ? unpack(wstring(buf.data(), len)) : wstring{};
}
inline vector<wstring> dayList(int day) {
    if (day < 1 || day > 31) return {};
    return splitNotes(notes[day]);
}
inline bool saveDayList(SYSTEMTIME dt, const vector<wstring> &list) {
    wstring packed = joinNotes(list);
    if (!testing && !write(noteFile(), dt, packed)) return false;
    if (group(month) == group(dt) && dt.wDay >= 1 && dt.wDay <= 31) notes[dt.wDay] = packed;
    return true;
}
inline void loadMonth(SYSTEMTIME dt,int delta=0) {
    month=offset(dt,delta);
    auto nowDate=today();
    followToday=group(month)==group(nowDate);
    auto file=noteFile();
    bool available=!testing && !folder.empty() && PathFileExistsW(file.c_str());
    for(int i=1;i<=31;i++){
        auto day=month;day.wDay=WORD(i);
        notes[i]=available ? read(file,day):L"";
    }
}
}
inline int gridPosition(int v,int lo,int hi,float scale,bool on) {
    int step=max(1,int(lroundf(12.f*scale)));
    if(on) v=lo+int(lroundf(float(v-lo)/step))*step;
    return clamp(v,lo,max(lo,hi));
}
inline int islandY(int top) {return top+(p.floating?int(lroundf(12.f*ds)):0);}
