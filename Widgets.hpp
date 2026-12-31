#pragma once
#include "System.hpp"

// Familiar 2.0 calibrated desktop dimensions (strict 4px grid).
constexpr int ISLAND_EXP_W = 424;
constexpr int ISLAND_EXP_H = 284; // 232 top-fused notch + 12 transparent gap + 36 floating pill + 4 pad

const int widths[NWIN] = {160, 320, 336, 240, 212, 320, 256, 160, 240, 276, 0, 216, 200, 292, 0, 0};
const int heights[NWIN] = {160, 160, 220, 124, 124, 120, 256, 160, 132, 176, 144, 34, 36, 36, 0, 0};
const wchar_t wgIcons[COUNT] = {0xe917, 0xe8d6, 0xe9d9, 0xe9d2, 0xe706,
                                0xe774, 0xe787, 0xe945, 0xe916, 0xe9d5};

struct Tile {
    HWND handle = nullptr;
    int kind = -1, x = 0, y = 0, w = 0, h = 0;
    float z = 1;
    bool visible = false;
    Buttons b;
    Surface s;
    Ticks last = 0;
};
Tile tiles[NWIN];
Buttons studioButtons, screenButtons;

// The glass and the magnetic guides use the same inset in physical pixels.
inline int widgetInset(float z) { return max(1, int(lroundf(z))); }

// Airy smoked obsidian glass card with crisp 1px specular rim so live video breathes behind widgets.
void glassRect(C &c, float x, float y, float w, float h, float r = 16, bool flat = false) {
    int a = clamp(int(p.opacity * 2.28f), 110, 234);
    U topC = op(0xff14161c, min(a + 10, 240));
    U botC = op(0xff0b0c10, a);
    c.fade(x + 1, y + 1, w - 2, h - 2, r, flat ? botC : topC, botC, true);
    c.box(x + 1, y + 1, w - 2, h - 2, r, 0, 0x2cffffff, 1);
    c.hairlineTop(x + 1, y + 1, w - 2, r, 0x28ffffff);
}
void glass(C &c, int w, int h, float r = 16, bool flat = false) {
    glassRect(c, 0, 0, float(w), float(h), r, flat);
}

void clockFace(C &c, float x, float y, float r, SYSTEMTIME tm, bool small = false) {
    // Continuous 60fps millisecond sweep for the analog second hand.
    float sec = (tm.wSecond + tm.wMilliseconds / 1000.f) / 60.f;
    float m = (tm.wMinute + sec) / 60.f;
    float hh = ((tm.wHour % 12) + m) / 12.f;
    c.circle(x, y, r, 0xc208090c, 0x24ffffff, 1.f);
    for (int i = 0; i < 60; i++) {
        float a = TAU * i / 60.f, co = sinf(a), si = -cosf(a);
        bool major = (i % 5 == 0);
        bool cardinal = (i % 15 == 0);
        if (small && !major) continue;
        float len = cardinal ? 6.f : major ? 4.5f : 2.2f;
        U col = (i == 0) ? ac : cardinal ? fg : major ? muted : 0x36ffffff;
        float lw = (i == 0) ? 1.8f : cardinal ? 1.5f : major ? 1.2f : 1.f;
        c.line(x + co * (r - len - 3), y + si * (r - len - 3), x + co * (r - 3), y + si * (r - 3), col, lw);
    }
    if (!small) {
        const wchar_t *cardinals[] = {L"12", L"3", L"6", L"9"};
        for (int i = 0; i < 4; i++) {
            float a = TAU * i / 4.f;
            c.mono(cardinals[i], x + (r - 18.f) * sinf(a) - 12, y - (r - 18.f) * cosf(a) - 8, 24, 16, 11,
                   i == 0 ? fg : dim, 1);
        }
        c.mono(L"04", x - 12, y + r * 0.28f, 24, 14, 10, dim, 1);
    }
    auto hand = [&](float v, float len, float tail, U col, float lw) {
        float u = TAU * v;
        c.line(x - sinf(u) * tail, y + cosf(u) * tail, x + r * len * sinf(u), y - r * len * cosf(u), col, lw);
    };
    hand(hh, .48f, 4.f, fg, small ? 2.2f : 2.6f);
    hand(m, .74f, 5.f, fg, small ? 1.6f : 1.9f);
    if (!small) hand(sec, .82f, 10.f, ac, 1.2f);
    c.circle(x, y, small ? 2.2f : 3.2f, fg);
    c.circle(x, y, small ? 1.1f : 1.5f, ac);
}

void album(C &c, float x, float y, float sz, float r = 10) {
    if (cover) {
        c.img(cover.get(), x, y, sz, sz, r);
        c.box(x, y, sz, sz, r, 0, 0x24ffffff);
    } else {
        c.box(x, y, sz, sz, r, 0xff0d0e12, 0x22ffffff);
        float cx = x + sz * .5f, cy = y + sz * .5f;
        c.circle(cx, cy, sz * .36f, 0, 0x18ffffff, 1.f);
        c.circle(cx, cy, sz * .21f, 0, 0x12ffffff, 1.f);
        c.ic(0xe8d6, cx, cy, max(13.f, sz * .30f), muted);
        c.circle(x + sz - 8.f, y + 8.f, 2.2f, ac);
    }
}

void eeg(C &c, float x, float y, float w, float h, int n) {
    float step = w / n;
    for (int i = 0; i < n; i++) {
        float q = sound.band[i * 48 / n];
        float ch = 2.4f + h * (sound.energy > .004f ? q : .09f * (1 + cosf(i * 1.45f)));
        U col = (sound.energy > .004f && q > 0.35f) ? ac : mix(dim, fg, 0.25f + q * 0.55f);
        c.box(x + i * step, y - ch * .5f, max(1.6f, step * .52f), ch, 1.5f, col);
    }
}

// 4-bar crimson equalizer: 4 crisp dots when paused (frame_07), dancing crimson bars when playing (frame_08).
void eqBars4(C &c, float x, float cy, bool active, float maxH = 16.f) {
    float ph = phase() * 5.8f;
    for (int i = 0; i < 4; i++) {
        float bx = x + i * 7.f;
        if (!active) {
            c.circle(bx + 1.8f, cy, 2.1f, ac);
        } else {
            float b = sound.energy > 0.004f
                          ? sound.band[min(47, 4 + i * 9)]
                          : (0.35f + 0.65f * fabsf(sinf(ph + i * 1.15f)));
            float bh = clamp(5.f + b * (maxH - 4.f), 5.f, maxH);
            c.radialGlow(bx + 1.8f, cy, 5.5f, op(ac, 70));
            c.box(bx, cy - bh * 0.5f, 3.4f, bh, 1.7f, ac);
        }
    }
}

// Recessed pitch-black circular OLED dot-matrix face (frame_04.png).
bool faceBlink=false;
bool blinkNow(){return fmodf(phase(),5.3f)<.18f;}
void face(C &c, float x, float y, float r) {
    c.circle(x, y, r, 0xff050507, 0x26ffffff, 1.2f);
    float u = r / 13.f;
    int mouth = 1 + int(sound.energy * 3.8f);
    bool blink = blinkNow();
    if(c.scope==FACE)faceBlink=blink;
    for (int j = -10; j <= 10; j++)
        for (int i = -11; i <= 11; i++) {
            if (i * i + j * j > 125) continue;
            int a = abs(i);
            U col = 0x16ffffff;
            bool isCheek = (a >= 7 && a <= 8 && j == 2);
            bool isEye = false;
            if (a >= 3 && a <= 7) {
                int v = abs(a - 5);
                if (blink ? (j == -2) : (j >= -5 + v * v / 3 && j <= -2 + (v == 2))) isEye = true;
            }
            bool isMouthTop = (a <= 1 && j == 3);
            bool isMouthMid = (a <= 1 && j >= 4 && j < 4 + mouth);
            if (isEye)
                col = 0xfff4f4f6;
            else if (isCheek)
                col = ac;
            else if (isMouthTop)
                col = 0xfff4f4f6;
            else if (isMouthMid)
                col = (j == 3 + mouth) ? 0x99d4d4dc : 0xfff4f4f6;
            float px = x + i * u, py = y + j * u;
            if (isCheek) c.radialGlow(px, py, u * 1.3f, op(ac, 85));
            c.circle(px, py, (isCheek || isEye || isMouthTop) ? .42f * u : .33f * u, col);
        }
}

int computeExpandedNoteHeight(const wstring &txt, int cardW = widths[NOTES]) {
    initFonts();
    Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Graphics g(&scratch);
    g.SetPageUnit(UnitPixel);
    Font f(FONT_UI, 13.5f, FontStyleRegular, UnitPixel);
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(StringFormatFlagsNoFitBlackBox);
    sf.SetTrimming(StringTrimmingNone);
    RectF bounds;
    float wrapW = max(120.f, float(cardW - 52));
    if (!txt.empty())
        g.MeasureString(txt.c_str(), int(txt.size()), &f, RectF(0, 0, wrapW, 2000.f), &sf, &bounds);
    float textH = max(22.f, bounds.Height);
    return clamp(178 + int(ceilf(textH * 1.12f)), 228, 420);
}

int notesCanvasHeight() {
    return notesAnim::canvasHeight(heights[NOTES]);
}

int calCanvasHeight() {
    return calAnim::canvasHeight(heights[CALENDAR]);
}

void tasks(C &c, int x, int y, int w, int rows, bool allowExpand = false, bool registerHits = true) {
    if (p.tasks.empty()) {
        c.tx(tr(L"Список задач пуст", L"No tasks yet"), x, y, w, 24, 13, muted, 1);
        c.tx(tr(L"Нажмите + чтобы добавить", L"Click + to add one"), x, y + 22, w, 20, 12, dim);
    }
    Ticks nowMs = now();
    auto sorted = agenda::order(p);
    int first = agenda::firstTask < int(sorted.size()) ? agenda::firstTask : 0;
    float ctrlSpan = allowExpand ? 86.f : 65.f;
    for (int n = 0; n < min(rows, int(sorted.size()) - first); ++n) {
        int i = sorted[first + n];
        float yy = y + 28.f * n + 14.f;
        bool done = (p.done & (1 << i)) != 0, daily = (p.daily & (1 << i)) != 0;
        float cp = notesAnim::copyPulse(i, nowMs);

        if (registerHits) {
            if (allowExpand) {
                c.hit(A_TODO + i, x - 3.f, yy - 13.f, 24.f, 26.f);
                c.hit(A_EXPAND_TASK + i, x + 21.f, yy - 13.f, max(20.f, float(w) - ctrlSpan - 20.f), 26.f);
            } else {
                c.hit(A_TODO + i, x - 3.f, yy - 13.f, max(20.f, float(w) - ctrlSpan + 2.f), 26.f);
            }
        }
        float hv = max(c.hoverT(A_TODO + i), allowExpand ? c.hoverT(A_EXPAND_TASK + i) : 0.f);
        if (cp > 0.01f) {
            c.box(x - 4.f, yy - 13.f, float(w) + 8.f, 26.f, 7.f, op(0xff3ee08e, int(34 * cp)),
                  op(0xff3ee08e, int(90 * cp)), 1.f);
        } else if (hv > .01f) {
            c.box(x - 4.f, yy - 13.f, float(w) + 8.f, 26.f, 7.f, op(fg, int(18 * hv)));
        }
        c.circle(x + 8.f, yy, 7, done ? ac : 0, done ? ac : muted, 1.3f);
        if (done) c.ic(0xe73e, x + 8.f, yy, 9, 0xffffffff);
        float textW = max(24.f, float(w) - ctrlSpan - 24.f);
        c.tx(p.tasks[i], x + 23.f, yy - 12.f, textW, 24.f, 13.f, done ? dim : fg, done ? 0 : 1);
        if (done) c.line(x + 23.f, yy, x + 23.f + min(textW - 1.f, c.measureW(p.tasks[i], 13, FONT_UI_MED)), yy, dim);

        auto control = [&](int id, wchar_t icon, float at, U color, float pulse = 0.f) {
            if (registerHits) c.hit(id, at - 10.f, yy - 13.f, 20.f, 26.f);
            float hover = c.hoverT(id);
            if (pulse > 0.01f) {
                float ringR = 9.5f + 3.f * (1.f - pulse);
                c.circle(at, yy, ringR, op(0xff3ee08e, int(46 * pulse)), op(0xff3ee08e, int(130 * pulse)), 1.f);
            } else if (hover > .01f) {
                c.circle(at, yy, 10.f, op(color, int(34 * hover)));
            }
            c.ic(icon, at, yy, 11.5f, pulse > 0.01f ? 0xff46e897 : mix(color, fg, hover * .45f));
        };
        if (allowExpand) control(A_EXPAND_TASK + i, 0xe70d, x + float(w) - 70.f, muted);
        control(A_COPY_TASK + i, cp > 0.01f ? 0xe73e : 0xe8c8, x + float(w) - 49.f, cp > 0.01f ? 0xff46e897 : muted, cp);
        control(A_REPEAT_TASK + i, 0xe8ee, x + float(w) - 28.f, daily ? ac : dim);
        control(A_DELETE_TASK + i, 0xe711, x + float(w) - 7.f, done ? 0xffff5369 : muted);
    }
}

void globeSnow(C &c,bool demo){
        // A self-contained snow globe. Only its own tap impulse changes its speed.
        float snowT = demo ? float(now()%600000)/1000.f : motion.globeSwirlPhase;
        for(int j=0;j<68;++j){
            float b=seed(j+7), q=fract(seed(j+103)+snowT*.92f*(.032f+.066f*b));
            float xx=116*fract(seed(j+19)+.044f*sinf(q*5+j)+.13f*q)-58, yy=116*(1.08f*q-.54f);
            if(xx*xx+yy*yy>54*54)continue;
            c.circle(80+xx,72+yy,.5f+1.22f*b,op(fg,int(55+114*sinf(PI*q))));
        }
}

void widget(C &c, int kind, bool demo = false, bool staticGlobe = false) {
    c.scope = kind;
    if (kind == NOTES) notesAnim::validate(int(p.tasks.size()));
    int w = widths[kind];
    int h = heights[kind];
    float cardH = (kind == NOTES)    ? notesAnim::visualHeight(heights[NOTES])
                : (kind == CALENDAR) ? calAnim::visualHeight(heights[CALENDAR])
                                     : float(h);
    if (demo) glass(c, float(w), cardH, kind == FACE ? 18 : 16);
    else {
        const float z=c.scale, pad=widgetInset(z)/z-1.f;
        glassRect(c,pad,pad,ceilf(w*z)/z-2*pad,ceilf(cardH*z)/z-2*pad,kind==FACE?18:16);
    }
    SYSTEMTIME tm = today();
    switch (kind) {
    case CLOCK:
        if (p.analog) {
            clockFace(c, 80, 80, 68, tm);
        } else {
            c.mono(L"04", 16, 14, 32, 16, 11, dim);
            c.circle(w - 20.f, 22.f, 2.5f, ac);
            c.mono(hourStr(tm), 8, 44, w - 16.f, 52, 40, fg, 1);
            c.tx(dateStr(tm), 12, 100, w - 24.f, 22, 13, muted, 0, 1);
            float secFrac = (tm.wSecond + tm.wMilliseconds / 1000.f) / 60.f;
            c.box(20, 134, w - 40.f, 3, 1.5f, 0x1effffff);
            c.box(20, 134, (w - 40.f) * secFrac, 3, 1.5f, ac);
        }
        break;
    case MUSIC: {
        bool liveStream = song.connected && song.playing && song.duration <= 0;
        album(c, 16, 16, 56, 10);
        c.tx(currentTitle(), 84, 16, w - 140.f, 28, 15, fg, 1);
        c.tx(currentBy(), 84, 44, w - 140.f, 20, 13, muted);
        likeButton(c, w - 32.f, 40);
        waveSeekbar(c, A_SEEK, 16, 92, w - 32.f, liveStream ? 1.f : fraction(), demo ? 0.9f : motion.waveAmp);
        c.mono(liveStream ? L"LIVE" : timeStr(int(song.elapsed())), 16, 106, 60, 36, 12, liveStream ? ac : muted);
        c.mono(liveStream ? song.source : (song.duration ? timeStr(int(song.duration)) : L"–:––"),
               w - 86.f, 106, 70, 36, 12, muted, 2);
        minimalTransport(c, w * .5f, 124, 44, false);
        break;
    }
    case FACE: {
        const wchar_t *labels[] = {tr(L"Лицо", L"Face"), tr(L"Пульс", L"Pulse"), tr(L"Волны", L"Waves"), tr(L"Ноты", L"Notes"), tr(L"Часы", L"Clock"), tr(L"Трек", L"Track")};
        // Leave the expand button its full 32px hit area and a 2px gap.
        constexpr float tabStart = 12.f;
        const float tabW = (w - tabStart - 36.f) / 6.f;
        float targetX = tabStart + p.signal * tabW;
        if (demo || motion.instant) {
            motion.faceTabX = motion.faceTabTarget = targetX;
            motion.faceTabInit = true;
        } else {
            motion.setFaceTab(p.signal, targetX);
        }
        // Crisp solid off-white sliding pill for active tab (frame_04.png)
        c.box(motion.faceTabX, 11.f, tabW, 20.f, 10.f, 0xfff0f0f2);
        for (int i = 0; i < 6; i++) {
            float txp = tabStart + i * tabW;
            c.hit(A_SIGNAL + i, txp, 9.f, tabW, 24.f);
            float hv = c.hoverT(A_SIGNAL + i);
            if (i != p.signal && hv > 0.01f) c.box(txp, 11.f, tabW, 20.f, 10.f, op(fg, int(18 * hv)));
            c.tx(labels[i], txp, 11.f, tabW, 20.f, 10.5f, i == p.signal ? 0xff0a0a0d : mix(0x88ffffff, fg, hv),
                 i == p.signal ? 1 : 0, 1);
        }
        miniBtn(c, A_FULL, w - 18.f, 21.f, 0xe740, false, 12);

        // Left recessed pitch-black circular OLED cavity
        const float u = 86.f, v = 108.f;
        if (p.signal != 0) c.circle(u, v, 60.f, 0xff050507, 0x26ffffff, 1.2f);
        c.hit(A_SIGNAL + (p.signal + 1) % 6, u - 56.f, v - 56.f, 112.f, 112.f);
        switch (p.signal) {
        case 0:
            face(c, u, v, 60.f);
            break;
        case 1:
            visual(c, 8, u - 60, v - 60, 120, 120, phase(), demo);
            break;
        case 2:
            for (int j = 0; j < 7; j++) {
                float q = fract(j / 7.f + phase() * .18f);
                c.circle(u, v, q * 55, 0, op(mix(fg, ac, q), int(210 * (1 - q))),
                         1.f + sound.band[j * 6] * 3.5f);
            }
            c.circle(u, v, 4.5f + sound.energy * 7, ac);
            break;
        case 3: {
            const wchar_t *notes[] = {tr(L"До", L"C"),  tr(L"До♯", L"C♯"),  tr(L"Ре", L"D"),    tr(L"Ре♯", L"D♯"), tr(L"Ми", L"E"),  tr(L"Фа", L"F"),
                                      tr(L"Фа♯", L"F♯"), tr(L"Соль", L"G"), tr(L"Соль♯", L"G♯"), tr(L"Ля", L"A"),  tr(L"Ля♯", L"A♯"), tr(L"Си", L"B")};
            const int keys[] = {0, 2, 4, 5, 7, 9, 11};
            int which = demo ? 9 : (sound.energy > .005f ? sound.note : -1);
            for (int j = 0; j < 7; j++) {
                float amp = keys[j] == which ? 1.0f : .12f * sound.energy;
                c.box(u - 41 + j * 12, v - 28, 10, 52, 3, mix(0xffdcdce0, ac, amp));
                if (j < 6 && j != 2)
                    c.box(u - 34 + j * 12, v - 29, 7, 30, 2, keys[j] + 1 == which ? ac : bgSidebar);
            }
            c.mono(which < 0 ? L"—" : notes[which], u - 40, v + 28, 80, 20, 12, which < 0 ? dim : fg, 1);
            break;
        }
        case 4:
            clockFace(c, u, v, 60.f, tm);
            break;
        case 5:
            album(c, u - 28, v - 40, 56, 10);
            c.tx(song.title.empty() ? tr(L"Нет трека", L"No track") : song.title, u - 46, v + 20, 92, 20, 11.5f, fg, 1, 1);
            c.arc(u, v, 56, -90, 360 * fraction(), ac, 2);
            break;
        }

        // Right Matte Side-A Cassette Deck / Visualizer Bay
        c.hit(A_TAPE, 162, 44, 158, 118);
        float tapeHv = c.hoverT(A_TAPE);
        c.box(162, 44, 158, 118, 12, 0xee07080b, mix(0x24ffffff, 0x42ffffff, tapeHv));
        if (p.tape) {
            // Crisp white Side-A badge + mono title
            c.box(172, 52, 16, 16, 3, 0xfff0f0f2);
            c.mono(L"A", 172, 51.5f, 16, 16, 10.5f, 0xff07080b, 1);
            c.mono(song.title.empty() ? L"Teto 04" : song.title, 194, 52, 118, 16, 10.5f, 0xc8ededed, 0);

            // Recessed metallic dual-reel window
            c.box(172, 74, 138, 44, 8, 0xff111216, 0x20ffffff);
            float a = float((song.playing && !paused ? fmod(song.elapsed(), 60.) : 0) * 3.14);
            for (int j = 0; j < 2; j++) {
                float rx = 200.f + j * 82.f;
                c.circle(rx, 96.f, 15.f, 0xff090a0d, 0x99d8d8e0, 1.6f);
                c.circle(rx, 96.f, 8.f, 0, j == 0 ? ac : 0xaaededed, 1.4f);
                for (int l = 0; l < 6; l++)
                    c.circle(rx + cosf(a + l * TAU / 6.f) * 5.2f, 96.f + sinf(a + l * TAU / 6.f) * 5.2f,
                             1.4f, fg);
            }
            // Center tape bridge window
            c.box(224, 90, 34, 12, 3, 0xff060709, 0x22ffffff);
            c.box(227, 95, 28 * clamp(fraction(), 0.2f, 1.f), 2, 1, ac);

            c.box(172, 124, 138, 2, 1, 0x1cffffff);
            c.box(172, 124, 138 * fraction(), 2, 1, ac);
            int sec = int(song.elapsed());
            c.mono(fmt(L"%02d:%02d", sec / 60, sec % 60), 172, 132, 48, 20, 11, muted);
            eeg(c, 224, 142, 84, 18, 14);
        } else {
            visual(c, p.mode, 166, 48, 150, 88, phase(), demo);
            c.tx(scene[p.mode], 166, 136, 150, 22, 11.5f, muted, 0, 1);
        }

        c.line(16.f, 171.f, w - 16.f, 171.f, 0x12ffffff, 1.f);
        c.tetoMark(16.f, 185.f, 16.f, ac);
        miniBtn(c, A_VISPREV, 274.f, 193.f, 0xe76b, false, 12);
        miniBtn(c, A_VISNEXT, 308.f, 193.f, 0xe76c, false, 12);
        break;
    }
    case SYSTEMINFO: {
        int cpuVal = motion.numsInit ? int(lroundf(motion.dispCpu)) : load.cpu;
        int memVal = motion.numsInit ? int(lroundf(motion.dispMem)) : load.mem;
        float appMb = motion.numsInit ? motion.dispOurs : load.ours;
        for (int i = 0; i < 2; i++) {
            int val = i ? memVal : cpuVal;
            float yy = 16.f + i * 38.f;
            c.tx(i ? tr(L"ОЗУ", L"RAM") : tr(L"ЦП", L"CPU"), 16, yy, 64, 20, 12.5f, muted, 1);
            c.mono(num(val) + L"%", w - 76.f, yy, 60, 20, 13, fg, 2);
            c.box(16, yy + 24, w - 32.f, 5, 2.5f, 0x1effffff);
            c.box(16, yy + 24, (w - 32.f) * clamp(val * .01f, 0.f, 1.f), 5, 2.5f, i ? muted : ac);
        }
        c.line(16, 92, w - 16.f, 92, edge);
        c.tx(tr(L"Память", L"Memory"), 16, 98, 96, 18, 11.5f, dim);
        c.mono(fmt(tr(L"%.1f МБ", L"%.1f MB"), appMb), w - 104.f, 98, 88, 18, 11.5f, muted, 2);
        break;
    }
    case WEATHER:
        c.hit(A_CITY, 0, 0, w, h);
        c.tx(p.city.empty() ? tr(L"Погода", L"Weather") : p.city, 16, 14, w - 52.f, 20, 13, muted, 1);
        c.ic(weather.code < 0     ? 0xe707
             : weather.code == 0  ? 0xe706
             : weather.code <= 3  ? 0xe753
             : weather.code <= 48 ? 0xe9d0
                                  : 0xe9c4,
             w - 28.f, 28.f, 22, weather.code < 0 ? dim : fg);
        c.mono(weather.temp, 16, 36, w - 32.f, 44, 34, fg);
        c.tx(weather.brief, 16, 84, w - 32.f, 18, 12.5f, muted);
        c.mono(L"Open-Meteo", 16, 102, w - 32.f, 14, 10, dim);
        break;
    case WORLD: {
        FILETIME utc;
        GetSystemTimeAsFileTime(&utc);
        ULARGE_INTEGER a;
        a.LowPart = utc.dwLowDateTime;
        a.HighPart = utc.dwHighDateTime;
        const wchar_t *cities[] = {tr(L"Местное", L"Local"), tr(L"Токио", L"Tokyo"), L"UTC"};
        for (int i = 0; i < 3; i++) {
            float x = 56.f + 104.f * i;
            SYSTEMTIME ct = tm;
            if (i) {
                ULARGE_INTEGER b;
                b.QuadPart = a.QuadPart + (i == 1 ? 324000000000ull : 0ull);
                FILETIME t{b.LowPart, b.HighPart};
                FileTimeToSystemTime(&t, &ct);
            }
            clockFace(c, x, 40, 26, ct, true);
            c.tx(cities[i], x - 44, 72, 88, 18, 12, muted, 0, 1);
            c.mono(hourStr(ct), x - 44, 90, 88, 20, 13, fg, 1);
        }
        break;
    }
    case CALENDAR: {
        auto current = tm;
        auto month = demo || !agenda::month.wYear ? agenda::offset(tm, 0) : agenda::month;
        float tDraw = demo ? 0.f : clamp(calAnim::drawerT, 0.f, 1.f);
        if (demo && calAnim::activeDay > 0) tDraw = clamp(calAnim::drawerT, 0.f, 1.f);
        float easeD = calAnim::easeOutCubic(tDraw);
        float gridAlpha = clamp(1.f - tDraw * 1.65f, 0.f, 1.f);
        float drawerAlpha = clamp((tDraw - 0.14f) / 0.86f, 0.f, 1.f);

        auto clipSt = c.g.Save();
        GraphicsPath clipCard;
        roundPath(clipCard, 1.f, 1.f, float(w) - 2.f, cardH - 2.f, 15.f);
        c.g.SetClip(&clipCard, CombineModeIntersect);

        // Layer 1: Month grid
        if (gridAlpha > 0.01f) {
            float prevA = c.alpha;
            c.alpha = prevA * gridAlpha;
            auto gSt = c.g.Save();
            c.g.TranslateTransform(-14.f * easeD, 0.f);
            bool gridHits = tDraw < 0.35f;
            if (gridHits) c.hit(A_TODAY, 10, 8, 168, 34);
            c.tx(dateStr(month, L"MMMM yyyy"), 16, 10, w - 90.f, 28, 15, fg, 1);
            if (gridHits) {
                miniBtn(c, A_MONTH_BACK, w - 56.f, 24, 0xe76b, false, 12);
                miniBtn(c, A_MONTH_NEXT, w - 22.f, 24, 0xe76c, false, 12);
            }
            c.line(16, 44, w - 16.f, 44, edge);
            int d = (month.wDayOfWeek + 6) % 7;
            const wchar_t *wd[] = {tr(L"Пн", L"Mo"), tr(L"Вт", L"Tu"), tr(L"Ср", L"We"), tr(L"Чт", L"Th"),
                                   tr(L"Пт", L"Fr"), tr(L"Сб", L"Sa"), tr(L"Вс", L"Su")};
            for (int i = 0; i < 7; i++)
                c.tx(wd[i], 16 + i * 32.f, 49, 32, 20, 11.5f, i >= 5 ? 0xffff99a8 : muted, 0, 1);
            for (int i = 1; i <= agenda::days(month); i++) {
                int cell = d + i - 1;
                float cx = 16.f + (cell % 7) * 32.f, cy = 76.f + (cell / 7) * 28.f;
                bool td = i == current.wDay && month.wYear == current.wYear && month.wMonth == current.wMonth;
                int id = A_DAY + i;
                if (gridHits) c.hit(id, cx, cy - 2, 32, 28);
                if (td) c.circle(cx + 16, cy + 10, 12, ac);
                else if (c.hoverT(id) > .01f) c.circle(cx + 16, cy + 10, 12, op(ac, int(c.hoverT(id) * 70)));
                c.mono(num(i), cx, cy - 2, 32, 24, 12, td ? 0xffffffff : cell % 7 >= 5 ? 0xffff99a8 : fg, 1);
                if (!demo || !agenda::notes[i].empty()) {
                    int cnt = int(agenda::dayList(i).size());
                    if (cnt == 1) {
                        c.circle(cx + 16.f, cy + 21.f, 2.1f, td ? fg : ac);
                    } else if (cnt == 2) {
                        c.circle(cx + 13.f, cy + 21.f, 1.9f, td ? fg : ac);
                        c.circle(cx + 19.f, cy + 21.f, 1.9f, td ? fg : ac);
                    } else if (cnt >= 3) {
                        c.circle(cx + 10.5f, cy + 21.f, 1.75f, td ? fg : ac);
                        c.circle(cx + 16.f, cy + 21.f, 1.75f, td ? fg : ac);
                        c.circle(cx + 21.5f, cy + 21.f, 1.75f, td ? fg : ac);
                    }
                }
            }
            c.g.Restore(gSt);
            c.alpha = prevA;
        }

        // Layer 2: Animated Day Notes Drawer (multi-note list + full single-note view)
        if (drawerAlpha > 0.01f && calAnim::renderDay >= 1 && calAnim::renderDay <= 31) {
            int day = calAnim::renderDay;
            auto list = agenda::dayList(day);
            int total = int(list.size());
            SYSTEMTIME dt = calAnim::activeDate.wYear ? calAnim::activeDate : month;
            dt.wDay = WORD(day);
            wstring dayTitle = dateStr(dt, L"d MMMM");

            float tNote = clamp(calAnim::noteT, 0.f, 1.f);
            float easeN = calAnim::easeOutCubic(tNote);
            bool hasSingle = calAnim::renderNoteIdx >= 0 && calAnim::renderNoteIdx < total;
            if (!hasSingle) tNote = easeN = 0.f;
            float listA = clamp(1.f - tNote * 1.7f, 0.f, 1.f);
            float singleA = hasSingle ? clamp((tNote - 0.14f) / 0.86f, 0.f, 1.f) : 0.f;

            float prevA = c.alpha;
            c.alpha = prevA * drawerAlpha;
            auto dSt = c.g.Save();
            c.g.TranslateTransform(14.f * (1.f - easeD), 0.f);
            bool drawerHits = tDraw >= 0.35f;
            Ticks nowMs = now();

            // Sub-view 2A: Day Notes List
            if (listA > 0.01f) {
                float pA = c.alpha;
                c.alpha = pA * listA;
                bool lh = drawerHits && tNote < 0.35f;
                if (lh) miniBtn(c, A_CAL_BACK, 24.f, 24.f, 0xe76b, false, 12);
                c.tx(dayTitle, 42.f, 10.f, 134.f, 28.f, 14.5f, fg, 1);
                if (total > 0) {
                    c.box(178.f, 15.f, 24.f, 18.f, 6.f, op(ac, 36), op(ac, 80));
                    c.mono(num(total), 178.f, 15.f, 24.f, 18.f, 11.f, fg, 1);
                }
                if (lh && total < agenda::MAX_DAY_NOTES)
                    miniBtn(c, A_CAL_ADD, w - 24.f, 24.f, 0xe710, false, 13);
                c.line(16.f, 44.f, w - 16.f, 44.f, edge);

                auto ls = c.g.Save();
                c.g.TranslateTransform(0.f, -8.f * easeN);
                if (total == 0) {
                    c.ic(0xe787, w * 0.5f, 100.f, 24.f, dim);
                    c.tx(tr(L"Нет заметок на эту дату", L"No notes for this date"),
                         16.f, 124.f, w - 32.f, 22.f, 12.5f, muted, 0, 1);
                    if (lh)
                        c.btn(A_CAL_ADD, 30.f, 158.f, w - 60.f, 34.f,
                              tr(L"Добавить заметку", L"Add note"), 0xe710, 1);
                } else {
                    int first = calAnim::pageFirst < total ? calAnim::pageFirst : 0;
                    for (int row = 0; row < min(4, total - first); ++row) {
                        int idx = first + row;
                        float ry = 52.f + row * 39.f;
                        float cp = calAnim::copyPulse(idx, nowMs);
                        if (lh) c.hit(A_CAL_EXPAND + idx, 12.f, ry, w - 88.f, 34.f);
                        float hv = c.hoverT(A_CAL_EXPAND + idx);
                        U rowBg = cp > 0.01f ? op(0xff3ee08e, int(36 * cp)) : op(surfRaised, int(190 + 35 * hv));
                        U rowBr = cp > 0.01f ? op(0xff46e897, int(130 * cp)) : (hv > 0.01f ? edgeHi : edge);
                        c.box(12.f, ry, w - 24.f, 34.f, 9.f, rowBg, rowBr, 1.f);
                        c.circle(23.f, ry + 17.f, 2.7f, cp > 0.01f ? 0xff46e897 : ac);
                        c.tx(list[idx], 32.f, ry, w - 108.f, 34.f, 12.5f, fg, 1);

                        auto ctrl = [&](int id, wchar_t ico, float cx0, U col, float pulse = 0.f) {
                            if (lh) c.hit(id, cx0 - 10.f, ry + 3.f, 20.f, 28.f);
                            float hvt = c.hoverT(id);
                            if (pulse > 0.01f) {
                                float rr = 9.f + 2.5f * (1.f - pulse);
                                c.circle(cx0, ry + 17.f, rr, op(0xff3ee08e, int(46 * pulse)),
                                         op(0xff3ee08e, int(130 * pulse)), 1.f);
                            } else if (hvt > 0.01f) {
                                c.circle(cx0, ry + 17.f, 9.5f, op(col, int(36 * hvt)));
                            }
                            c.ic(ico, cx0, ry + 17.f, 11.f, pulse > 0.01f ? 0xff46e897 : mix(col, fg, hvt * 0.45f));
                        };
                        ctrl(A_CAL_EXPAND + idx, 0xe70d, float(w) - 65.f, muted);
                        ctrl(A_CAL_COPY + idx, cp > 0.01f ? 0xe73e : 0xe8c8, float(w) - 44.f,
                             cp > 0.01f ? 0xff46e897 : muted, cp);
                        ctrl(A_CAL_DEL + idx, 0xe711, float(w) - 23.f, 0xffff5369);
                    }

                    // Bottom bar: Add note + pagination when >4 notes
                    float fy = float(h) - 38.f;
                    if (total < agenda::MAX_DAY_NOTES && lh) {
                        float addW = total > 4 ? float(w) - 116.f : float(w) - 28.f;
                        c.btn(A_CAL_ADD, 14.f, fy, addW, 26.f, tr(L"Добавить ещё", L"Add note"), 0xe710, 0);
                    } else if (total >= agenda::MAX_DAY_NOTES) {
                        c.tx(tr(L"Максимум 8 заметок", L"Max 8 notes"), 16.f, fy, 134.f, 26.f, 11.5f, dim);
                    }
                    if (total > 4 && lh) {
                        c.btn(A_CAL_PAGE, float(w) - 96.f, fy, 82.f, 26.f,
                              calAnim::pageFirst ? tr(L"Назад", L"Back") : tr(L"Ещё", L"More"), 0, 0);
                    }
                }
                c.g.Restore(ls);
                c.alpha = pA;
            }

            // Sub-view 2B: Full Expanded Single Calendar Note
            if (singleA > 0.01f && hasSingle) {
                int idx = calAnim::renderNoteIdx;
                float cp = calAnim::copyPulse(idx, nowMs);
                float slideY = 14.f * (1.f - easeN);
                float pA = c.alpha;
                c.alpha = pA * singleA;
                bool sh = drawerHits && tNote >= 0.35f;

                if (sh) miniBtn(c, A_CAL_NOTE_BACK, 24.f, 24.f, 0xe76b, false, 12);
                c.tx(dayTitle, 42.f, 10.f, 108.f, 28.f, 14.f, fg, 1);
                auto d2 = [](int v) { return (v < 10 ? L"0" : L"") + num(v); };
                c.mono(d2(idx + 1) + L"/" + d2(total), 146.f, 14.f, 44.f, 20.f, 11.f, dim);
                if (sh) {
                    miniBtn(c, A_CAL_EDIT + idx, float(w) - 52.f, 24.f, 0xe70f, false, 12);
                    miniBtn(c, A_CAL_DEL + idx, float(w) - 22.f, 24.f, 0xe711, false, 12);
                }

                float cx0 = 12.f, cy0 = 44.f + slideY, cw0 = float(w) - 24.f, ch0 = max(140.f, cardH - 56.f - slideY);
                U cardBorder = cp > 0.01f ? mix(edgeHi, 0xff46e897, cp * 0.85f) : edgeHi;
                c.box(cx0, cy0, cw0, ch0, 12.f, op(surfRaised, 224), cardBorder, cp > 0.01f ? 1.4f : 1.f);
                c.hairlineTop(cx0, cy0, cw0, 12.f, cp > 0.01f ? op(0xff46e897, int(145 * cp)) : op(ac, 120));

                // Full wrapped multi-line note text (zero ellipsis truncation)
                float textH = max(40.f, ch0 - 58.f);
                c.txWrap(list[idx], cx0 + 12.f, cy0 + 12.f, cw0 - 24.f, textH, 13.5f, fg, 0);

                // Bottom action bar: Copy + Back to day list
                float btnA = clamp((tNote - 0.25f) / 0.75f, 0.f, 1.f);
                if (btnA > 0.01f) {
                    float sa = c.alpha;
                    c.alpha = sa * btnA;
                    float by = cy0 + ch0 - 38.f;
                    float backW = 82.f;
                    float copyW = cw0 - backW - 26.f;
                    if (cp > 0.01f) {
                        if (sh) c.hit(A_CAL_COPY + idx, cx0 + 10.f, by, copyW, 28.f);
                        U fillCol = mix(0xff238e5c, 0xff34c77b, cp);
                        c.box(cx0 + 10.f, by, copyW, 28.f, 8.f, fillCol, op(0xff7ff5b5, int(140 * cp)), 1.f);
                        c.ic(0xe73e, cx0 + 25.f, by + 14.f, 12.f, 0xffffffff);
                        c.tx(tr(L"Скопировано", L"Copied"), cx0 + 36.f, by, copyW - 40.f, 28.f, 11.5f, 0xffffffff, 1);
                    } else if (sh) {
                        c.btn(A_CAL_COPY + idx, cx0 + 10.f, by, copyW, 28.f,
                              tr(L"Копировать", L"Copy"), 0xe8c8, 1);
                    }
                    if (sh)
                        c.btn(A_CAL_NOTE_BACK, cx0 + cw0 - backW - 10.f, by, backW, 28.f,
                              tr(L"Назад", L"Back"), 0xe70e, 0);
                    c.alpha = sa;
                }
                c.alpha = pA;
            }

            c.g.Restore(dSt);
            c.alpha = prevA;
        }

        c.g.Restore(clipSt);
        break;
    }
    case GLOBE: {
        c.hit(A_GLOBE, 0, 0, w, h);
        float lt = motion.instant ? (lit ? 1.f : 0.f) : motion.globeLitT;
        U domeBg = mix(0xd208090d, 0xd4171216, lt);
        c.circle(80, 72, 56, domeBg, 0x2cffffff, 1.2f);
        auto st = c.g.Save();
        GraphicsPath path;
        path.AddEllipse(24, 16, 112, 112);
        c.g.SetClip(&path, CombineModeIntersect);
        if (lt > 0.02f) halo(c, 80, 92, 48, ac, int(85 * lt));
        c.circle(102, 44, 9, mix(0x44ededed, 0xdce8e8ed, lt));
        c.circle(106, 42, 8, domeBg);
        struct Bldg { float x, w, h; };
        Bldg city[] = {{30, 14, 34}, {46, 12, 46}, {60, 16, 38}, {78, 10, 56}, {90, 18, 42}, {110, 16, 30}};
        for (auto &b : city) {
            c.box(b.x, 124 - b.h, b.w, b.h, 1.5f, 0xff0d0e12, 0x18ffffff, 0.8f);
            if (lt > 0.1f) {
                for (float wy = 124 - b.h + 6; wy < 118; wy += 7)
                    c.box(b.x + 3, wy, b.w - 6, 2, 1, op(b.h > 50 ? ac : fg, int(110 * lt)));
            }
        }
        c.circle(83, 66, 2.f, op(ac, int(120 + 135 * lt)));
        c.g.Restore(st);
        c.arc(80, 72, 50, 206, 46, 0x52ffffff, 2.f);
        c.box(40, 128, 80, 20, 6, surfRaised, edgeHi);
        c.mono(L"Teto 04", 40, 128, 80, 20, 11, muted, 1);
        if(!staticGlobe)globeSnow(c,demo);
        break;
    }
    case FOCUS: {
        int left = focusLeft();
        int total = max(60, p.focus * 60);
        float prog = 1.f - clamp(float(left) / float(total), 0.f, 1.f);
        c.tx(tr(L"Фокус", L"Focus"), 16, 14, 100, 18, 12.5f, muted, 1);
        c.mono(num(p.focus) + tr(L" мин", L" min"), w - 92.f, 14, 76, 18, 11.5f, dim, 2);
        c.mono(timeStr(left), 16, 34, w - 32.f, 38, 34, fg);
        c.box(16, 74, w - 32.f, 3, 1.5f, 0x1effffff);
        if (prog > 0.002f) c.box(16, 74, (w - 32.f) * prog, 3, 1.5f, ac);
        c.btn(A_FOCUS, 16, 86, 162, 32, focusEnd ? tr(L"Пауза", L"Pause") : tr(L"Старт", L"Start"), focusEnd ? 0xe769 : 0xe768, 1);
        c.btn(A_RESET_TIME, 186, 86, 38, 32, L"", 0xe72c, 0);
        break;
    }
    case NOTES: {
        float tExp = clamp(notesAnim::expandT, 0.f, 1.f);
        float ease = notesAnim::easeOutCubic(tExp);
        bool hasCard = notesAnim::renderIdx >= 0 && notesAnim::renderIdx < int(p.tasks.size());
        if (!hasCard) tExp = ease = 0.f;
        float listAlpha = clamp(1.f - tExp * 1.7f, 0.f, 1.f);
        float cardAlpha = hasCard ? clamp((tExp - 0.12f) / 0.88f, 0.f, 1.f) : 0.f;

        auto clipSt = c.g.Save();
        GraphicsPath clipCard;
        roundPath(clipCard, 1.f, 1.f, float(w) - 2.f, cardH - 2.f, 15.f);
        c.g.SetClip(&clipCard, CombineModeIntersect);

        // Header smoothly crossfades between compact Tasks bar and expanded Note bar
        if (listAlpha > 0.01f) {
            float prevA = c.alpha;
            c.alpha = prevA * listAlpha;
            c.tx(tr(L"Задачи", L"Tasks"), 16, 12, 96, 26, 15, fg, 1);
            if (tExp < 0.35f) {
                c.btn(A_NEW_DAILY, w - 158.f, 12, 114, 26, tr(L"Ежедневно", L"Daily"), 0xe8ee, 0);
                miniBtn(c, A_NEW_TASK, w - 24.f, 25.f, 0xe710, false, 14);
            }
            auto listSt = c.g.Save();
            c.g.TranslateTransform(0.f, -10.f * ease);
            tasks(c, 16, 44, w - 32, 4, true, tExp < 0.35f);
            c.tx(tr(L"Повтор по дням", L"Repeat daily"), 35, float(h) - 23.f, 134, 17, 11, muted);
            c.ic(0xe8ee, 22, float(h) - 14.f, 11, ac);
            if (p.tasks.size() > 4 && tExp < 0.35f)
                c.btn(A_TASK_PAGE, w - 92.f, float(h) - 26.f, 80, 23,
                      agenda::firstTask ? tr(L"Назад", L"Back") : tr(L"Ещё", L"More"), 0, 0);
            c.g.Restore(listSt);
            c.alpha = prevA;
        }

        if (cardAlpha > 0.01f && hasCard) {
            int idx = notesAnim::renderIdx;
            bool done = (p.done & (1 << idx)) != 0;
            bool daily = (p.daily & (1 << idx)) != 0;
            float cp = notesAnim::copyPulse(idx, now());
            float slideY = 14.f * (1.f - ease);
            float prevA = c.alpha;
            c.alpha = prevA * cardAlpha;

            // Expanded header with note counter & collapse button
            c.tx(tr(L"Заметка", L"Note"), 16, 12, 92, 26, 15, fg, 1);
            auto d2 = [](int v) { return (v < 10 ? L"0" : L"") + num(v); };
            c.mono(d2(idx + 1) + L" / " + d2(int(p.tasks.size())), 96, 15, 64, 20, 11.5f, dim);
            if (tExp >= 0.35f) {
                miniBtn(c, A_COLLAPSE_TASK, w - 24.f, 25.f, 0xe70e, false, 12);
            }

            // Elevated inner full-note card
            float cx = 14.f, cy = 44.f + slideY, cw = float(w) - 28.f, ch = max(120.f, cardH - 58.f - slideY);
            U cardBorder = cp > 0.01f ? mix(edgeHi, 0xff46e897, cp * 0.85f) : edgeHi;
            c.box(cx, cy, cw, ch, 12.f, op(surfRaised, 224), cardBorder, cp > 0.01f ? 1.4f : 1.f);
            c.hairlineTop(cx, cy, cw, 12.f, cp > 0.01f ? op(0xff46e897, int(145 * cp)) : op(ac, 120));

            // Status + Daily pills + quick delete inside card top
            bool hitsOn = tExp >= 0.35f;
            float py = cy + 10.f;
            float stW = 92.f;
            if (hitsOn) c.hit(A_TODO + idx, cx + 10.f, py, stW, 24.f);
            float stHv = c.hoverT(A_TODO + idx);
            U stCol = done ? 0xff46e897 : ac;
            c.box(cx + 10.f, py, stW, 24.f, 8.f, op(stCol, int(26 + 22 * stHv)), op(stCol, int(72 + 40 * stHv)));
            c.circle(cx + 21.f, py + 12.f, 3.2f, stCol);
            c.tx(done ? tr(L"Готово", L"Done") : tr(L"Активна", L"Active"), cx + 29.f, py, stW - 34.f, 24.f, 11.5f, fg, 1);

            float dyW = 96.f;
            if (hitsOn) c.hit(A_REPEAT_TASK + idx, cx + 108.f, py, dyW, 24.f);
            float dyHv = c.hoverT(A_REPEAT_TASK + idx);
            c.box(cx + 108.f, py, dyW, 24.f, 8.f,
                  daily ? op(ac, int(28 + 20 * dyHv)) : op(fg, int(10 + 14 * dyHv)),
                  daily ? op(ac, 90) : edge);
            c.ic(0xe8ee, cx + 121.f, py + 12.f, 10.5f, daily ? ac : muted);
            c.tx(tr(L"Ежедневно", L"Daily"), cx + 131.f, py, dyW - 26.f, 24.f, 11.f, daily ? fg : muted, daily ? 1 : 0);

            if (hitsOn) {
                float delX = cx + cw - 18.f, delY = py + 12.f;
                c.hit(A_DELETE_TASK + idx, delX - 12.f, py, 24.f, 24.f);
                float dhv = c.hoverT(A_DELETE_TASK + idx);
                if (dhv > 0.01f) c.circle(delX, delY, 10.f, op(0xffff5369, int(40 * dhv)));
                c.ic(0xe711, delX, delY, 11.f, mix(muted, 0xffff5369, dhv));
            }

            c.line(cx + 12.f, py + 32.f, cx + cw - 12.f, py + 32.f, edge);

            // Full wrapped note text (zero ellipsis truncation)
            float textY = py + 40.f;
            float textH = max(24.f, (cy + ch - 46.f) - textY);
            c.txWrap(p.tasks[idx], cx + 12.f, textY, cw - 24.f, textH, 13.5f, done ? muted : fg, 0);

            // Bottom action bar with staggered entrance
            float btnAlpha = clamp((tExp - 0.28f) / 0.72f, 0.f, 1.f);
            if (btnAlpha > 0.01f) {
                float saveA = c.alpha;
                c.alpha = saveA * btnAlpha;
                float by = cy + ch - 38.f;
                float lessW = 96.f;
                float copyW = cw - lessW - 26.f;
                if (cp > 0.01f) {
                    if (hitsOn) c.hit(A_COPY_TASK + idx, cx + 10.f, by, copyW, 28.f);
                    U fillCol = mix(0xff238e5c, 0xff34c77b, cp);
                    c.box(cx + 10.f, by, copyW, 28.f, 8.f, fillCol, op(0xff7ff5b5, int(140 * cp)), 1.f);
                    c.ic(0xe73e, cx + 25.f, by + 14.f, 12.f, 0xffffffff);
                    c.tx(tr(L"Скопировано", L"Copied"), cx + 36.f, by, copyW - 40.f, 28.f, 12.f, 0xffffffff, 1);
                } else {
                    if (hitsOn)
                        c.btn(A_COPY_TASK + idx, cx + 10.f, by, copyW, 28.f,
                              tr(L"Копировать", L"Copy"), 0xe8c8, 1);
                    else {
                        c.box(cx + 10.f, by, copyW, 28.f, 8.f, fg, 0);
                        c.tx(tr(L"Копировать", L"Copy"), cx + 10.f, by, copyW, 28.f, 12.f, 0xff0d0e13, 1, 1);
                    }
                }
                if (hitsOn)
                    c.btn(A_COLLAPSE_TASK, cx + cw - lessW - 10.f, by, lessW, 28.f,
                          tr(L"Свернуть", L"Less"), 0xe70e, 0);
                c.alpha = saveA;
            }
            c.alpha = prevA;
        }

        c.g.Restore(clipSt);
        break;
    }
    }
}

wstring foreName = tr(L"Рабочий стол", L"Desktop");
vector<DockApp> dockOverflow;
vector<wstring> openAppOrder;
struct LeavingIcon {
    float offset;
    std::shared_ptr<const DockIcon> icon;
};
vector<LeavingIcon> leavingIcons;

const DockApp *dockApp(int id) {
    if (id >= A_PIN && id < A_PIN + int(pins.size())) return &pins[id - A_PIN];
    if (id >= A_RUN && id < A_RUN + DOCK_SLOTS && id < A_RUN + int(openApps.size()))
        return &openApps[id - A_RUN];
    return nullptr;
}

DockLayout makeDockLayout(const vector<DockApp> &fixed, const vector<DockApp> &running,
                          vector<DockApp> &overflow, float available, bool barMode = false) {
    using L = DockLayout;
    L result;
    overflow.clear();
    bool compactRight = barMode && available > 920.f;
    float effAvailable = compactRight ? (available - 624.f) : available;
    int service = compactRight ? 3 : 7;
    // Reserve space for service buttons and up to four separators (plus wings in full-width bar mode).
    int capacity = clamp(int((effAvailable - 32 - 2 * L::PAD - 4 * L::GAP) / L::STEP), service + 1, DOCK_SLOTS);
    struct Entry {
        const DockApp *app;
        int action;
    };
    vector<Entry> apps;
    std::unordered_set<wstring> keys;
    auto append = [&](const vector<DockApp> &items, int base) {
        for (int i = 0; i < int(items.size()); ++i)
            if (keys.insert(items[i].key).second) apps.push_back({&items[i], base + i});
    };
    append(fixed, A_PIN);
    vector<int> runOrder(running.size());
    for (int i = 0; i < int(running.size()); ++i) runOrder[i] = i;
    if (!openAppOrder.empty()) {
        auto rankOf = [&](const wstring &k) -> int {
            for (int r = 0; r < int(openAppOrder.size()); ++r)
                if (openAppOrder[r] == k) return r;
            return int(openAppOrder.size());
        };
        std::stable_sort(runOrder.begin(), runOrder.end(), [&](int a, int b) {
            return rankOf(running[a].key) < rankOf(running[b].key);
        });
    }
    for (int idx : runOrder)
        if (keys.insert(running[idx].key).second) apps.push_back({&running[idx], A_RUN + idx});
    int visible = int(apps.size());
    if (visible > capacity - service) visible = max(0, capacity - service - 1);
    result.add(A_OPEN, L":studio");
    result.add(A_OPEN_START, L":start");
    bool hadOpen = false;
    for (int i = 0; i < int(apps.size()); ++i) {
        const auto &app = *apps[i].app;
        if (i >= visible) {
            overflow.push_back(app);
            continue;
        }
        int action = apps[i].action;
        bool pinned = action < A_RUN;
        result.add(action, app.key, !i || (!pinned && !hadOpen));
        if (!pinned) hadOpen = true;
    }
    if (!overflow.empty()) result.add(A_OVERFLOW, L":more", !hadOpen);
    result.add(A_TRASH, L":trash", true);
    if (!compactRight) {
        result.add(A_MIXER,L":volume",true);
        result.add(A_NETWORK,L":network");
        result.add(A_SYSTRAY, L":tray");
        result.add(A_SHOW_DESKTOP, L":desktop");
    }
    result.finish();
    return result;
}

bool dockBarFill = false;
float trayBarBtnX = 0.f, trayBarBtnTopY = 0.f;
float trayRailBtnX = 0.f, trayRailBtnTopY = 0.f;
float overflowBtnX = 0.f, overflowBtnTopY = 0.f;

void layoutDock(const vector<DockApp> *oldPins = nullptr, const vector<DockApp> *oldOpen = nullptr,
                bool forceBarLayout = false) {
    float z = max(.1f, ds * p.size[DOCK] * .01f);
    bool barMode = forceBarLayout || (dockBarFill && !testing);
    float available = (barMode && sw > 0 ? float(sw) : float(area.right - area.left)) / z;
    auto next = makeDockLayout(pins, openApps, dockOverflow, available, barMode);
    vector<LeavingIcon> outgoing;
    if (oldPins && oldOpen && !motion.instant) {
        for (auto *group : {oldPins, oldOpen})
            for (auto &app : *group) {
                auto *slot = motion.rail.find(app.key);
                if (slot && app.icon && !next.find(app.key)) outgoing.push_back({slot->x, app.icon});
            }
    }
    motion.dockZoomEnabled = p.zoom != 0;
    if (motion.installDock(std::move(next))) {
        leavingIcons = std::move(outgoing);
        auto &b = tiles[DOCK].b;
        b.hot = -1;
        b.hits.clear();
    }
}

int dockWidth() {
    int base = motion.rail.canvas();
    if (!dockBarFill || testing) return base;
    float z = max(0.25f, ds * p.size[DOCK] * .01f);
    return max(base, int(ceilf(float(sw) / z)));
}

const wstring &dockLabel(int id) {
    static const wstring labels[2][6] = {
        {L"Teto Desk", L"Пуск", L"Настроить док", L"Корзина", L"Свернуть все окна", L"Другие приложения"},
        {L"TetoDesk", L"Start", L"Dock settings", L"Recycle Bin", L"Minimize all windows", L"More apps"}};
    const auto &[studio,start,config,trash,desk,more]=labels[english?1:0];
    static const wstring none;
    static wstring trayTip;
    static const wstring soundTips[]={L"Микшер громкости",L"Volume mixer"};
    static const wstring networkTips[]={L"Сеть и Интернет",L"Network and Internet"};
    static const wstring kbdTips[]={L"Сменить раскладку",L"Switch keyboard layout"};
    if(id==A_MIXER)return soundTips[english?1:0];
    if(id==A_NETWORK)return networkTips[english?1:0];
    if(id==A_SWITCH_KBD)return kbdTips[english?1:0];
    if (auto *app = dockApp(id)) return app->name;
    if (id == A_SYSTRAY || id == A_SYSTRAY_BAR) {
        trayTip = systray::buttonTooltip();
        return trayTip;
    }
    return id == A_OPEN ? studio : id == A_OPEN_START ? start : id == A_LIST ? config
           : id == A_TRASH ? trash : id == A_SHOW_DESKTOP ? desk : id == A_OVERFLOW ? more : none;
}

void updateDockPointer(float mx, int hitId, bool inside) {
    int idx = inside && hitId >= 0 ? motion.rail.index(hitId) : -1;
    motion.setDockInput(mx - dockWidth() * .5f, idx, p.zoom != 0, dockLabel(hitId));
}

void drawAppIcon(C &c, const DockIcon *icon, float x, float y, float size, float color) {
    if (!icon || !icon->img) {
        c.ic(0xe8a5, x, y, size * .6f, muted);
        return;
    }
    if (!p.pixel || !icon->dots) color = 1;
    float l = x - size * .5f, t = y - size * .5f;
    if (color < .97f)
        c.img(icon->dots.get(), l, t, size, size, 0, .5f, .5f, 1.f - color, false);
    if (color > .03f)
        c.img(icon->img.get(), l, t, size, size, 0, .5f, .5f, color, false);
}

inline wstring ruWindowCount(int n) {
    int m100 = abs(n) % 100;
    int m10 = m100 % 10;
    const wchar_t *unit = tr(L"окон", L"windows");
    if (m100 < 11 || m100 > 14) {
        if (m10 == 1) unit = tr(L"окно", L"window");
        else if (m10 >= 2 && m10 <= 4) unit = tr(L"окна", L"windows");
    }
    return num(n) + L" " + unit;
}

struct WinPeekMetrics {
    static constexpr int W = 316;
    static constexpr int PAD = 12;
    static constexpr int HEADER_H = 44;
    static constexpr int ROW_H = 38;
    static constexpr int ROW_GAP = 5;
    static constexpr int FOOTER_H = 28;
    static constexpr int MAX_ROWS = 7;

    static int height(int winCount) {
        int shown = clamp(winCount, 1, MAX_ROWS);
        bool extra = winCount > MAX_ROWS;
        int bodyH = shown * ROW_H + (shown - 1) * ROW_GAP + (extra ? 22 : 0) + 14;
        return HEADER_H + bodyH + FOOTER_H + 6;
    }
};

inline void paintWinPeek(C &c, const DockApp &app, int w, int h, int hotId, float anim = 1.f) {
    float prevA = c.alpha;
    c.alpha = clamp(anim, 0.f, 1.f);

    int a = clamp(int(p.opacity * 2.48f), 222, 250);
    U topC = op(0xff15171e, min(a + 6, 252));
    U botC = op(0xff0b0c10, a);
    c.fade(1.f, 1.f, float(w - 2), float(h - 2), 16.f, topC, botC, true);
    c.box(1.f, 1.f, float(w - 2), float(h - 2), 16.f, 0, 0x34ffffff, 1.f);
    c.hairlineTop(1.f, 1.f, float(w - 2), 16.f, 0x2effffff);

    // Header: app icon + name + crimson window count badge + New Window (+) + Pin toggle
    if (app.icon && app.icon->img)
        c.img(app.icon->img.get(), 14.f, 12.f, 20.f, 20.f);
    else
        c.ic(0xe8a5, 24.f, 22.f, 15.f, muted);

    float pinX = float(w - 38);
    c.hit(A_PEEK_PIN, pinX, 9.f, 26.f, 26.f);
    bool pinHot = (hotId == A_PEEK_PIN);
    bool isPinned = (app.pin >= 0);
    if (pinHot || isPinned)
        c.box(pinX, 9.f, 26.f, 26.f, 7.f, isPinned ? op(ac, pinHot ? 58 : 34) : op(fg, 22),
              isPinned ? op(ac, 140) : edgeHi);
    c.ic(0xe718, pinX + 13.f, 22.f, 12.f, isPinned ? ac : (pinHot ? fg : muted));

    float newX = pinX - 30.f;
    if (!app.path.empty()) {
        c.hit(A_PEEK_NEW, newX, 9.f, 26.f, 26.f);
        bool newHot = (hotId == A_PEEK_NEW);
        if (newHot) c.box(newX, 9.f, 26.f, 26.f, 7.f, op(fg, 22), edgeHi);
        c.ic(0xe710, newX + 13.f, 22.f, 12.f, newHot ? fg : muted);
    }

    int winCount = int(app.windows.size());
    wstring cntLbl = ruWindowCount(winCount);
    float cw = max(56.f, ceilf(c.measureW(cntLbl, 10.5f, FONT_UI_MED)) + 16.f);
    float badgeX = (app.path.empty() ? pinX : newX) - cw - 8.f;
    c.box(badgeX, 12.f, cw, 20.f, 7.f, op(ac, 36), op(ac, 140));
    c.tx(cntLbl, badgeX, 12.f, cw, 20.f, 10.5f, fg, 1, 1);

    float nameW = max(48.f, badgeX - 46.f);
    c.tx(app.name.empty() ? tr(L"Приложение", L"Application") : app.name, 42.f, 10.f, nameW, 24.f, 13.f, fg, 1);

    c.line(14.f, float(WinPeekMetrics::HEADER_H), float(w - 14), float(WinPeekMetrics::HEADER_H), 0x18ffffff, 1.f);

    // Body: clickable window rows with foreground indicator and hover close button
    int shown = min(winCount, WinPeekMetrics::MAX_ROWS);
    float y = float(WinPeekMetrics::HEADER_H + 8);
    float rw = float(w - WinPeekMetrics::PAD * 2);
    for (int i = 0; i < shown; ++i) {
        const auto &win = app.windows[i];
        int rowId = A_PEEK_WIN + i;
        int closeId = A_PEEK_CLOSE + i;
        float rx = float(WinPeekMetrics::PAD);
        float rh = float(WinPeekMetrics::ROW_H);
        float closeX = rx + rw - 30.f;
        float closeY = y + (rh - 24.f) * .5f;
        c.hit(rowId, rx, y, rw - 32.f, rh);
        c.hit(closeId, closeX, closeY, 24.f, 24.f);

        bool isFg = (win.handle && win.handle == app.foreground);
        bool rowHot = (hotId == rowId || hotId == closeId);
        bool closeHot = (hotId == closeId);
        bool isMin = (win.handle && IsWindow(win.handle) && IsIconic(win.handle));

        if (rowHot) c.radialGlow(rx + rw * .5f, y + rh * .5f, rw * .42f, op(ac, 26));
        U fill = rowHot ? 0x24ffffff : (isFg ? 0x16ffffff : 0x0bffffff);
        U border = rowHot ? 0x3cffffff : (isFg ? op(ac, 125) : 0x12ffffff);
        c.box(rx, y, rw, rh, 10.f, fill, border);
        if (isFg) c.box(rx + 4.f, y + 9.f, 3.f, rh - 18.f, 1.5f, ac);

        float dotX = rx + 16.f;
        c.circle(dotX, y + rh * .5f, isFg ? 3.f : 2.3f, isFg ? ac : (isMin ? dim : 0x98ffffff));

        wstring title = win.title.empty() ? app.name : win.title;
        if (isMin && title.size() < 42) title += tr(L" · свёрнуто", L" · minimized");
        c.tx(title, rx + 26.f, y, rw - 62.f, rh, 12.f,
             rowHot || isFg ? fg : (isMin ? muted : 0xe0ededed), isFg ? 1 : 0);

        if (rowHot || closeHot) {
            if (closeHot) c.box(closeX, closeY, 24.f, 24.f, 7.f, op(ac, 68), op(ac, 170));
            else c.box(closeX, closeY, 24.f, 24.f, 7.f, 0x18ffffff, 0);
            c.ic(0xe8bb, closeX + 12.f, closeY + 12.f, 9.5f, closeHot ? fg : muted);
        }
        y += rh + float(WinPeekMetrics::ROW_GAP);
    }
    if (winCount > WinPeekMetrics::MAX_ROWS) {
        c.mono(fmt(tr(L"+ ещё %d", L"+ %d more"), winCount - WinPeekMetrics::MAX_ROWS), float(WinPeekMetrics::PAD + 6), y,
               rw - 12.f, 18.f, 10.5f, dim);
    }

    // Footer: contextual action hint
    float footY = float(h - WinPeekMetrics::FOOTER_H - 2);
    c.line(14.f, footY, float(w - 14), footY, 0x16ffffff, 1.f);
    wstring hint = tr(L"ЛКМ — выбрать окно · × — закрыть", L"Click to select · × to close");
    if (hotId == A_PEEK_NEW) hint = tr(L"Открыть новое окно", L"Open new window");
    else if (hotId == A_PEEK_PIN) hint = isPinned ? tr(L"Открепить из дока", L"Unpin from dock") : tr(L"Закрепить в доке", L"Pin to dock");
    else if (hotId >= A_PEEK_CLOSE && hotId < A_PEEK_CLOSE + shown) hint = tr(L"Закрыть это окно", L"Close this window");
    c.tx(hint, 14.f, footY, float(w - 28), float(WinPeekMetrics::FOOTER_H), 11.f, dim);
    c.alpha = prevA;
}

struct WinPeekWindow {
    static constexpr float OPEN_DUR_MS = 130.f;
    HWND hwnd = nullptr;
    Surface surf;
    Buttons btns;
    DockApp app;
    wstring appKey;
    bool visible = false;
    bool animating = false;
    Ticks openAt = 0;
    int anchorX = 0, anchorTopY = 0;
    RECT screenRect{}, iconRect{};
    int lw = 0, lh = 0;
    float z = 1.f;

    float popT() const {
        if (!animating || motion.instant) return 1.f;
        return MotionEngine::easeOut(clamp(float(now() - openAt) / OPEN_DUR_MS, 0.f, 1.f));
    }

    void paint() {
        if (!hwnd || !visible || app.windows.empty()) return;
        z = max(0.75f, ds);
        lw = WinPeekMetrics::W;
        lh = WinPeekMetrics::height(int(app.windows.size()));
        int pw = int(ceilf(lw * z)), ph = int(ceilf(lh * z));
        HMONITOR mon = MonitorFromPoint(POINT{anchorX, anchorTopY}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        RECT bounds{0, 0, sw > 0 ? sw : GetSystemMetrics(SM_CXSCREEN), sh > 0 ? sh : GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(mon, &mi)) bounds = mi.rcMonitor;
        POINT pos = systray::clampPopupPos(anchorX, anchorTopY, pw, ph, bounds, 8);
        screenRect = {pos.x, pos.y, pos.x + pw, pos.y + ph};
        float t = popT();
        int riseY = int(roundf((1.f - t) * 7.f * z));
        surf.reset(pw, ph);
        if (!surf.bitmap) return;
        {
            C c(surf.bitmap.get(), z, &btns, 0, DOCK);
            paintWinPeek(c, app, lw, lh, btns.hot, t);
        }
        surf.present(hwnd, pos.x, pos.y + riseY, -1);
        SetWindowPos(hwnd, HWND_TOPMOST, pos.x, pos.y + riseY, pw, ph, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        if (animating && t >= 0.998f) {
            animating = false;
            KillTimer(hwnd, 1);
        }
    }

    void show(const DockApp &target, int ax, int ay, RECT iconRc) {
        if (testing || closing || target.windows.empty()) return;
        bool switching = visible && appKey != target.key;
        app = target;
        appKey = target.key;
        anchorX = ax;
        anchorTopY = ay;
        iconRect = iconRc;
        if (!hwnd) {
            // Strictly WDA_NONE (never SetWindowDisplayAffinity) so NVIDIA Instant Replay stays unbroken.
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                   L"TetoDesk.WinPeek.1", L"Teto Desk Windows", WS_POPUP,
                                   0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
        }
        if (!hwnd) return;
        if (!visible || switching) {
            btns = Buttons{};
            openAt = now();
            animating = !motion.instant && !switching;
        }
        visible = true;
        paint();
        if (animating) SetTimer(hwnd, 1, 16, nullptr);
        motion.dockNeedsPaint = true;
    }

    void syncIfOpen(const DockApp &updated) {
        if (!visible || btns.down>=0 || appKey != updated.key) return;
        if (updated.windows.empty()) {
            hide();
            return;
        }
        bool changed = (app.pin != updated.pin || app.foreground != updated.foreground ||
                        app.windows.size() != updated.windows.size());
        for (size_t i = 0; !changed && i < updated.windows.size(); ++i)
            changed = (app.windows[i].handle != updated.windows[i].handle ||
                       app.windows[i].ownerPid != updated.windows[i].ownerPid ||
                       app.windows[i].pid != updated.windows[i].pid ||
                       app.windows[i].core != updated.windows[i].core ||
                       app.windows[i].title != updated.windows[i].title);
        if (changed) {
            app = updated;
            paint();
        }
    }

    void hide() {
        if (!visible) return;
        visible = false;
        animating = false;
        appKey.clear();
        app = {};
        btns = Buttons{};
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 1);
            ShowWindow(hwnd, SW_HIDE);
        }
        surf.reset();
        motion.dockNeedsPaint = true;
    }

    void destroy() {
        visible = false;
        animating = false;
        appKey.clear();
        btns = Buttons{};
        surf.reset();
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
        }
        hwnd = nullptr;
    }
};

inline WinPeekWindow winPeek;

// Custom Smoked-Obsidian / Frosted-Paper Dock Overflow HUD (`...` button replacement).
struct DockOverflowMetrics {
    static constexpr int W = 310;
    static constexpr int HEADER_H = 44;
    static constexpr int ROW_H = 44;
    static constexpr int ROW_GAP = 4;
    static constexpr int FOOTER_H = 28;
    static constexpr int PAD = 10;
    static constexpr int MAX_VISIBLE = 7;

    static int height(int count) {
        int shown = max(1, min(count, MAX_VISIBLE));
        return HEADER_H + 8 + shown * ROW_H + max(0, shown - 1) * ROW_GAP + 8 + FOOTER_H;
    }
};

inline void paintDockOverflow(C &c, const vector<DockApp> &apps, int scroll, int w, int h, int hotId, float anim = 1.f) {
    const bool light = p.light != 0;
    float prevA = c.alpha;
    c.alpha = clamp(anim, 0.f, 1.f);
    c.day = light;

    // Explicit obsidian dark / frosted paper background (bypasses c.day inversion)
    {
        bool prevDay = c.day;
        c.day = false;
        int a = clamp(int(p.opacity * 2.48f), 228, 252);
        U topC = light ? op(0xfffdfdfe, min(a + 4, 253)) : op(0xff161820, min(a + 6, 252));
        U botC = light ? op(0xfff1f3f8, a) : op(0xff0b0c10, a);
        U borderC = light ? 0x24000000 : 0x34ffffff;
        c.fade(1.f, 1.f, float(w - 2), float(h - 2), 16.f, topC, botC, true);
        c.box(1.f, 1.f, float(w - 2), float(h - 2), 16.f, 0, borderC, 1.f);
        c.hairlineTop(1.f, 1.f, float(w - 2), 16.f, light ? 0xb8ffffff : 0x2effffff);
        c.day = prevDay;
    }

    // Header: crimson `...` icon badge + title + app count pill
    c.box(12.f, 10.f, 24.f, 24.f, 7.f, op(ac, light ? 26 : 36), op(ac, light ? 64 : 110));
    c.ic(0xe712, 24.f, 22.f, 13.f, ac);
    c.tx(tr(L"Ещё приложения", L"More apps"), 44.f, 10.f, float(w - 94), 24.f, 13.5f, fg, 1);

    int total = int(apps.size());
    wstring badgeTxt = num(total);
    float bw = max(28.f, ceilf(c.measureW(badgeTxt, 11.f, FONT_MONO)) + 14.f);
    c.box(float(w) - bw - 12.f, 12.f, bw, 20.f, 7.f, op(ac, light ? 26 : 36), op(ac, light ? 72 : 120));
    c.mono(badgeTxt, float(w) - bw - 12.f, 12.f, bw, 20.f, 11.f, fg, 1);

    {
        bool prevDay = c.day;
        c.day = false;
        c.line(12.f, float(DockOverflowMetrics::HEADER_H), float(w - 12), float(DockOverflowMetrics::HEADER_H),
               light ? 0x1c000000 : 0x18ffffff, 1.f);
        c.day = prevDay;
    }

    // Body: scrollable rows with real 24x24 app icons, status subtitles, and hover close button
    int maxStart = max(0, total - DockOverflowMetrics::MAX_VISIBLE);
    int first = clamp(scroll, 0, maxStart);
    int shown = min(total - first, DockOverflowMetrics::MAX_VISIBLE);
    bool hasScroll = total > DockOverflowMetrics::MAX_VISIBLE;
    float rw = float(w - DockOverflowMetrics::PAD * 2 - (hasScroll ? 8 : 0));
    float y = float(DockOverflowMetrics::HEADER_H + 8);

    for (int r = 0; r < shown; ++r) {
        int idx = first + r;
        if (idx >= total) break;
        const auto &app = apps[idx];
        int rowId = A_OV_APP + r;
        int closeId = A_OV_CLOSE + r;
        float rx = float(DockOverflowMetrics::PAD);
        float rh = float(DockOverflowMetrics::ROW_H);
        bool running = !app.windows.empty();
        bool isFg = app.foreground != nullptr;
        bool isPin = app.pin >= 0;

        float closeX = rx + rw - 30.f;
        float closeY = y + (rh - 24.f) * .5f;
        c.hit(rowId, rx, y, running ? (rw - 34.f) : rw, rh);
        if (running) c.hit(closeId, closeX, closeY, 24.f, 24.f);

        bool rowHot = (hotId == rowId || hotId == closeId);
        bool closeHot = (hotId == closeId);

        if (rowHot) c.radialGlow(rx + rw * .45f, y + rh * .5f, rw * .42f, op(ac, light ? 20 : 28));
        {
            bool prevDay = c.day;
            c.day = false;
            U fill = light ? (rowHot ? 0xffebedf4 : (isFg ? 0xfff5f0f2 : 0xfff7f8fb))
                           : (rowHot ? 0x24ffffff : (isFg ? 0x16ffffff : 0x0bffffff));
            U border = light ? (rowHot ? 0x30000000 : (isFg ? op(ac, 110) : 0x14000000))
                             : (rowHot ? 0x3cffffff : (isFg ? op(ac, 125) : 0x12ffffff));
            c.box(rx, y, rw, rh, 10.f, fill, border);
            if (running) c.box(rx + 4.f, y + 11.f, 3.f, rh - 22.f, 1.5f, isFg ? ac : (light ? 0x60000000 : 0x70ffffff));
            // Soft rounded icon well
            U wellFill = light ? 0xffffffff : 0x16ffffff;
            U wellBorder = light ? 0x18000000 : 0x1effffff;
            c.box(rx + 12.f, y + 6.f, 32.f, 32.f, 9.f, wellFill, wellBorder);
            c.day = prevDay;
        }

        if (app.icon && app.icon->img)
            c.img(app.icon->img.get(), rx + 16.f, y + 10.f, 24.f, 24.f);
        else
            c.ic(0xe8a5, rx + 28.f, y + 22.f, 16.f, muted);

        float textX = rx + 52.f;
        float textW = rw - (running ? 88.f : 62.f);
        wstring title = app.name.empty() ? tr(L"Приложение", L"Application") : app.name;
        c.tx(title, textX, y + 5.f, textW, 18.f, 12.5f, fg, 1);

        wstring sub;
        if (running) {
            int wn = int(app.windows.size());
            sub = wn > 1 ? ruWindowCount(wn) : (isFg ? tr(L"Активное окно", L"Active window") : tr(L"Запущено", L"Running"));
            if (isPin) sub += tr(L" · закреплено", L" · pinned");
        } else {
            sub = tr(L"Закреплено в доке", L"Pinned shortcut");
        }
        c.tx(sub, textX, y + 23.f, textW, 15.f, 10.5f, isFg ? ac : muted);

        if (running && (rowHot || closeHot)) {
            if (closeHot) c.box(closeX, closeY, 24.f, 24.f, 7.f, op(ac, 68), op(ac, 170));
            else c.box(closeX, closeY, 24.f, 24.f, 7.f, light ? 0x14000000 : 0x18ffffff, 0);
            c.ic(0xe8bb, closeX + 12.f, closeY + 12.f, 9.5f, closeHot ? fg : muted);
        } else if (isPin && !running) {
            c.ic(0xe718, rx + rw - 18.f, y + rh * .5f, 11.f, dim);
        }
        y += rh + float(DockOverflowMetrics::ROW_GAP);
    }

    if (hasScroll) {
        bool prevDay = c.day;
        c.day = false;
        float trackX = float(w - 11);
        float trackY = float(DockOverflowMetrics::HEADER_H + 10);
        float trackH = float(DockOverflowMetrics::MAX_VISIBLE * DockOverflowMetrics::ROW_H +
                             (DockOverflowMetrics::MAX_VISIBLE - 1) * DockOverflowMetrics::ROW_GAP - 4);
        c.box(trackX, trackY, 3.5f, trackH, 2.f, light ? 0x20000000 : 0x18ffffff);
        float thumbH = max(24.f, trackH * float(DockOverflowMetrics::MAX_VISIBLE) / float(total));
        float thumbY = trackY + (trackH - thumbH) * (float(first) / float(max(1, maxStart)));
        c.box(trackX, thumbY, 3.5f, thumbH, 2.f, op(ac, 195));
        c.day = prevDay;
    }

    // Footer contextual hint
    float footY = float(h - DockOverflowMetrics::FOOTER_H - 1);
    {
        bool prevDay = c.day;
        c.day = false;
        c.line(12.f, footY, float(w - 12), footY, light ? 0x1a000000 : 0x16ffffff, 1.f);
        c.day = prevDay;
    }
    wstring hint = tr(L"ЛКМ — открыть · ПКМ — меню · СКМ — новое", L"Click open · Right-click menu · Middle new");
    if (hotId >= A_OV_CLOSE && hotId < A_OV_CLOSE + DockOverflowMetrics::MAX_VISIBLE)
        hint = tr(L"Закрыть окно приложения", L"Close app window");
    c.tx(hint, 12.f, footY, float(w - 24), float(DockOverflowMetrics::FOOTER_H), 10.5f, dim);
    c.alpha = prevA;
}

struct DockOverflowWindow {
    static constexpr float OPEN_DUR_MS = 140.f;
    HWND hwnd = nullptr;
    Surface surf;
    Buttons btns;
    vector<DockApp> items;
    int scroll = 0;
    bool visible = false;
    bool animating = false;
    Ticks openAt = 0;
    Ticks lastHiddenAt = 0;
    int anchorX = 0, anchorTopY = 0;
    int lw = 0, lh = 0;
    float z = 1.f;

    float popT() const {
        if (!animating || motion.instant) return 1.f;
        return MotionEngine::easeOut(clamp(float(now() - openAt) / OPEN_DUR_MS, 0.f, 1.f));
    }

    void paint() {
        if (!hwnd || !visible || items.empty()) return;
        z = max(0.75f, ds);
        lw = DockOverflowMetrics::W;
        lh = DockOverflowMetrics::height(int(items.size()));
        int pw = int(ceilf(lw * z)), ph = int(ceilf(lh * z));
        HMONITOR mon = MonitorFromPoint(POINT{anchorX, anchorTopY}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        RECT bounds{0, 0, sw > 0 ? sw : GetSystemMetrics(SM_CXSCREEN), sh > 0 ? sh : GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(mon, &mi)) bounds = mi.rcMonitor;
        POINT pos = systray::clampPopupPos(anchorX, anchorTopY, pw, ph, bounds, 8);
        float t = popT();
        int riseY = int(roundf((1.f - t) * 8.f * z));
        surf.reset(pw, ph);
        if (!surf.bitmap) return;
        {
            C c(surf.bitmap.get(), z, &btns, 0, DOCK);
            paintDockOverflow(c, items, scroll, lw, lh, btns.hot, t);
        }
        surf.present(hwnd, pos.x, pos.y + riseY, -1);
        SetWindowPos(hwnd, HWND_TOPMOST, pos.x, pos.y + riseY, pw, ph, SWP_SHOWWINDOW | SWP_NOACTIVATE);
        if (animating && t >= 0.999f) {
            animating = false;
            KillTimer(hwnd, 1);
        }
    }

    void show(const vector<DockApp> &apps, int ax, int ay) {
        if (apps.empty()) {
            hide();
            return;
        }
        items = apps;
        scroll = 0;
        anchorX = ax;
        anchorTopY = ay;
        btns.hot = btns.down = -1;
        if (!hwnd) {
            // WDA_NONE preserved for NVIDIA Instant Replay / ShadowPlay compatibility.
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                   L"TetoDesk.DockOverflow.1", L"", WS_POPUP, 0, 0, 10, 10,
                                   nullptr, nullptr, inst, nullptr);
        }
        if (!hwnd) return;
        visible = true;
        animating = !motion.instant;
        openAt = now();
        paint();
        if (animating) SetTimer(hwnd, 1, 16, nullptr);
        if (!testing) SetForegroundWindow(hwnd);
        motion.dockNeedsPaint = true;
    }

    void scrollBy(int deltaRows) {
        if (!visible || items.size() <= DockOverflowMetrics::MAX_VISIBLE) return;
        int maxStart = int(items.size()) - DockOverflowMetrics::MAX_VISIBLE;
        int next = clamp(scroll + deltaRows, 0, maxStart);
        if (next != scroll) {
            scroll = next;
            paint();
        }
    }

    void sync(const vector<DockApp> &apps) {
        if (!visible || btns.down >= 0) return;
        if (apps.empty()) {
            hide();
            return;
        }
        items = apps;
        int maxStart = max(0, int(items.size()) - DockOverflowMetrics::MAX_VISIBLE);
        scroll = clamp(scroll, 0, maxStart);
        paint();
    }

    void hide() {
        bool was = visible;
        visible = false;
        animating = false;
        scroll = 0;
        btns.hot = btns.down = -1;
        if (hwnd) {
            KillTimer(hwnd, 1);
            ShowWindow(hwnd, SW_HIDE);
        }
        surf.reset();
        items.clear();
        if (was) {
            lastHiddenAt = now();
            motion.dockNeedsPaint = true;
        }
    }

    void destroy() {
        hide();
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }
};

inline DockOverflowWindow dockOverflowMenu;

void dock(C &c, int w, int h, bool demo = false, bool forceBar = false) {
    c.scope = DOCK;
    bool barMode = forceBar || (dockBarFill && !demo && !testing);
    auto &rail = motion.rail;
    float centre = w * .5f;
    float capsuleW = rail.width;
    float left = centre - capsuleW * .5f;
    float hideOff = (demo || motion.instant) ? 0.f : motion.dockHideT * 96.f;
    float zScale = max(0.25f, c.scale);
    float rawBar = (sh > area.bottom && sh - area.bottom >= 24) ? float(sh - area.bottom) / zScale : 38.f;
    float barH = barMode ? clamp(rawBar, 36.f, 48.f) : 60.f;
    float capH = barH;
    float canvasH = (barMode && tiles[DOCK].h > 0) ? max(float(h), float(tiles[DOCK].h) / zScale) : float(h);
    float canvasW = (barMode && tiles[DOCK].w > 0) ? max(float(w), float(tiles[DOCK].w) / zScale) : float(w);
    float capTop = barMode ? (canvasH - barH + hideOff) : (float(h) - 64.f + hideOff);
    float baseY = barMode ? (capTop + barH * .5f - 1.5f) : (capTop + 28.f);

    auto st = c.g.Save();
    if (barMode) {
        // Full-width Neutral Graphite obsidian taskbar bar flush to every physical monitor edge (zero 1px DPI gap!).
        c.fade(-1.f, capTop, canvasW + 2.f, barH + 3.f, 0.f, 0xf6131316, 0xff0a0a0c, true);
        c.line(0.f, capTop + 0.5f, canvasW, capTop + 0.5f, 0x22ffffff, 1.f);
        if (p.audio && sound.energy > .004f) {
            float glowW = min(capsuleW, float(w) * 0.5f);
            c.fade(centre - glowW * .5f, capTop, glowW, 1.5f, 0.f, op(ac, 0), op(ac, 140), false);
        }
        // Left wing: Teto mark + active window + compact telemetry (only if room beside centered icons)
        if (left > 196.f) {
            float lw = min(left - 24.f, 240.f);
            c.hit(A_OPEN, 10.f, capTop + 3.f, lw, barH - 6.f);
            float lhv = c.hoverT(A_OPEN);
            if (lhv > 0.02f) c.box(10.f, capTop + 4.f, lw, barH - 8.f, 8.f, op(fg, int(18 * lhv)));
            c.tetoMark(18.f, capTop + (barH - 16.f) * .5f, 16.f, ac);
            wstring activeLbl = foreName.empty() ? L"Teto Desk" : foreName;
            c.tx(activeLbl, 42.f, capTop, lw - 108.f, barH, 12.f, fg, 1);
            int cpuV = motion.numsInit ? int(lroundf(motion.dispCpu)) : load.cpu;
            int memV = motion.numsInit ? int(lroundf(motion.dispMem)) : load.mem;
            c.mono(fmt(L"%d%%·%d%%", cpuV, memV), lw - 62.f, capTop, 68.f, barH, 10.5f, dim, 2);
        }
        // Right wing: live Volume, RU/EN keyboard layout, Clock + Date, Show Desktop edge sliver
        float rightSpace = float(w) - (left + capsuleW);
        if (rightSpace > 216.f) {
            float rx = float(w) - 10.f;
            // Far right edge: Show Desktop sliver button (identical muscle memory to Windows 11 corner!)
            c.hit(A_SHOW_DESKTOP, float(w) - 18.f, capTop, 18.f, barH);
            float sdhv = c.hoverT(A_SHOW_DESKTOP);
            c.line(float(w) - 16.f, capTop + 8.f, float(w) - 16.f, capTop + barH - 8.f,
                   sdhv > 0.05f ? ac : 0x26ffffff, sdhv > 0.05f ? 2.f : 1.f);
            if (sdhv > 0.02f) c.box(float(w) - 14.f, capTop + 2.f, 12.f, barH - 4.f, 4.f, op(ac, int(48 * sdhv)));
            rx -= 22.f;

            // Clock + Date
            auto tm = today();
            rx -= 78.f;
            c.hit(A_TAB + 6, rx, capTop + 3.f, 76.f, barH - 6.f);
            float clkhv = c.hoverT(A_TAB + 6);
            if (clkhv > 0.02f) c.box(rx, capTop + 4.f, 76.f, barH - 8.f, 7.f, op(fg, int(18 * clkhv)));
            c.mono(hourStr(tm), rx, capTop + 3.f, 74.f, barH * .5f, 11.5f, fg, 2);
            c.tx(dateStr(tm, L"d MMM"), rx, capTop + barH * .46f, 74.f, barH * .48f, 10.f, muted, 0, 2);

            // Live Keyboard Layout pill (RU / EN) — click to cycle installed Windows layouts
            rx -= 36.f;
            c.hit(A_SWITCH_KBD, rx - 2.f, capTop + 3.f, 34.f, barH - 6.f);
            float khv = c.hoverT(A_SWITCH_KBD);
            float kpr = c.pressT(A_SWITCH_KBD);
            wstring lang = demo ? L"RU" : keyboardLang();
            float kpy = capTop + (barH - 22.f) * .5f + kpr * 0.8f;
            c.box(rx, kpy, 30.f, 22.f, 6.f,
                  mix(surfRaised, surfRaisedHi, khv),
                  mix(edge, op(ac, 185), khv));
            c.mono(lang, rx, capTop + kpr * 0.8f, 30.f, barH, 10.5f, mix(fg, 0xffffffff, khv), 1);

            // Volume + mute toggle
            rx -= 58.f;
            c.hit(A_MUTE, rx, capTop + 3.f, 24.f, barH - 6.f);
            c.hit(A_MIXER, rx+24.f, capTop+3.f, 32.f, barH-6.f);
            float vhv = max(c.hoverT(A_MUTE),c.hoverT(A_MIXER));
            if (vhv > 0.02f) c.box(rx, capTop + 4.f, 52.f, barH - 8.f, 7.f, op(fg, int(18 * vhv)));
            c.ic(sound.muted ? 0xe74f : 0xe767, rx + 14.f, baseY, 13.f, sound.muted ? ac : muted);
            int volV = motion.numsInit ? int(lroundf(motion.dispVol)) : sound.level;
            c.mono(num(volV) + L"%", rx + 24.f, capTop, 28.f, barH, 10.5f, fg);

            // System Tray chevron button (right beside Volume — identical muscle memory to Windows 11!)
            if(rightSpace>240.f){
                rx-=34;
                c.hit(A_NETWORK,rx,capTop+3,32,barH-6);
                c.ic(0xe774,rx+16,baseY,15,mix(muted,fg,c.hoverT(A_NETWORK)));
            }
            if (rightSpace > 280.f) {
                rx -= 38.f;
                bool trayOpen = systray::isAnyOpen();
                trayBarBtnX = rx + 16.f;
                trayBarBtnTopY = capTop;
                c.hit(A_SYSTRAY_BAR, rx, capTop + 3.f, 32.f, barH - 6.f);
                float thv = c.hoverT(A_SYSTRAY_BAR);
                if (thv > 0.02f || trayOpen) {
                    c.box(rx, capTop + 4.f, 32.f, barH - 8.f, 7.f,
                          trayOpen ? op(ac, 44) : op(fg, int(20 * thv)),
                          trayOpen ? op(ac, 145) : 0);
                }
                c.ic(trayOpen ? 0xe70d : 0xe70e, rx + 16.f, baseY, 12.f,
                     trayOpen ? ac : mix(muted, fg, thv));
                int trayN = demo ? 20 : systray::cachedCount();
                if (trayN > 0 && !trayOpen) {
                    c.circle(rx + 16.f, capTop + barH - 5.f, 1.8f, op(ac, 200));
                }
                if (thv > 0.05f && !trayOpen && !demo) {
                    wstring tip = systray::buttonTooltip();
                    float tw = clamp(ceilf(c.measureW(tip, 11.5f, FONT_UI_MED)) + 22.f, 72.f, 224.f);
                    float txp = clamp(rx + 16.f - tw * .5f, 4.f, float(w) - tw - 4.f);
                    float typ = capTop - 32.f;
                    float prevA = c.alpha;
                    c.alpha = thv;
                    c.box(txp, typ, tw, 24.f, 12.f, 0xe80a0b0f, 0x34ffffff);
                    c.hairlineTop(txp, typ, tw, 12.f, 0x26ffffff);
                    c.tx(tip, txp + 6.f, typ, tw - 12.f, 24.f, 11.5f, fg, 1, 1);
                    c.alpha = prevA;
                }
            }
        }
    } else {
        // Floating desktop Familiar 2.0 Dock rail + subtle reactive crimson audio wave
        if ((p.audio && sound.energy > .003f) || demo) {
            PointF wave[97];
            for (int i = 0; i < 97; ++i) {
                float q = i / 96.f, a = demo ? .42f + .26f * sinf(i * .55f) : sound.band[min(47, i / 2)];
                wave[i] = PointF(left + 20.f + (capsuleW - 40.f) * q,
                                 capTop - 3.f - (2.f + a * 10.f) * sinf(q * PI) *
                                                    (.6f + .35f * sinf(29 * q + phase() * 3)));
            }
            pathLine(c, wave, 97, op(ac, 40), 4.5f);
            pathLine(c, wave, 97, ac, 1.5f);
        }
        c.fade(left, capTop, capsuleW, capH, 16, 0xde19191b, 0xee0f0f10, true);
        c.box(left, capTop, capsuleW, capH, 16, 0, edge);
        c.hairlineTop(left, capTop, capsuleW, 16, specular);
    }

    float tipAlpha = motion.instant ? 0.f : motion.dockTipT;
    float showTipX = centre + motion.dockTipX;
    wstring showTip = motion.dockTipText;
    if (!leavingIcons.empty()) {
        if (rail.elapsed >= DockLayout::DURATION) leavingIcons.clear();
        else {
            float fade = 1.f - MotionEngine::easeOut(rail.elapsed / DockLayout::DURATION);
            c.alpha = fade;
            for (auto &item : leavingIcons)
                drawAppIcon(c, item.icon.get(), centre + item.offset, baseY + 8 * (1 - fade), 36 * fade, 0);
            c.alpha = 1;
        }
    }
    bool reordering = motion.dockReordering && motion.dockDragFromSlot >= 0 &&
                      motion.dockDragFromSlot < rail.count;
    int dropSlotIdx = -1;
    if (!reordering && motion.dockDropping()) {
        for (int i = 0; i < rail.count; ++i) {
            if (rail.slots[i].key == motion.dockDropKey) {
                dropSlotIdx = i;
                break;
            }
        }
    }
    if (reordering && motion.dockDragToSlot >= 0 && motion.dockDragToSlot < rail.count) {
        float dropX = centre + motion.dockDragDropX;
        float liftA = max(0.30f, motion.dockDragLiftT);
        float pulse = 0.5f + 0.5f * sinf(motion.dockDragPulse);
        float dropS = barMode ? min(barH - 10.f, 30.f) : 44.f;
        float dropR = barMode ? 8.f : 13.f;
        float sockY = barMode ? (baseY - 1.5f) : baseY;
        float sx = dropX - dropS * .5f, sy = sockY - dropS * .5f;
        // 1. Soft crimson radial aura behind destination socket
        c.radialGlow(dropX, sockY, dropS * (0.85f + 0.10f * pulse), op(ac, int((66 + 26 * pulse) * liftA)));
        // 2. Recessed dark obsidian destination socket tinted with crimson
        c.box(sx, sy, dropS, dropS, dropR,
              op(mix(0xff08080c, ac, 0.15f + 0.07f * pulse), int(214 * liftA)));
        // 3. Pulsing 1.6px crimson dashed outline
        {
            GraphicsPath sp;
            roundPath(sp, sx + 0.5f, sy + 0.5f, dropS - 1.f, dropS - 1.f, dropR);
            Pen dp(Color(c.ca(op(ac, int((170 + 75 * pulse) * liftA)))), 1.6f);
            REAL dash[2] = {4.5f, 3.0f};
            dp.SetDashPattern(dash, 2);
            dp.SetDashCap(DashCapRound);
            dp.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
            c.g.DrawPath(&dp, &sp);
        }
        // 4. Ghost preview of the dragged app icon centered inside destination socket
        if (auto *dragApp = dockApp(rail.slots[motion.dockDragFromSlot].action)) {
            float prevA = c.alpha;
            c.alpha = prevA * (0.30f + 0.08f * pulse) * liftA;
            drawAppIcon(c, dragApp->icon.get(), dropX, sockY, barMode ? 20.f : 30.f, 1.f);
            c.alpha = prevA;
        }
        // 5. Unmistakable crimson arrival beacon: top edge accent dash + downward chevron + wide glowing bottom underline
        c.box(dropX - 10.f, capTop - 0.5f, 20.f, 2.5f, 1.25f, op(ac, int((200 + 50 * pulse) * liftA)));
        {
            float chevY = capTop - (barMode ? 6.5f : 7.5f) - 1.6f * pulse;
            PointF tri[3] = {{dropX - 4.5f, chevY - 4.5f}, {dropX + 4.5f, chevY - 4.5f}, {dropX, chevY + 0.5f}};
            SolidBrush cb(Color(c.ca(op(ac, int((220 + 35 * pulse) * liftA)))));
            c.g.FillPolygon(&cb, tri, 3);
        }
        float barW = barMode ? 22.f : 26.f;
        float barY = capTop + capH - (barMode ? 3.5f : 6.5f);
        c.radialGlow(dropX, barY + 1.5f, 16.f, op(ac, int((88 + 36 * pulse) * liftA)));
        c.box(dropX - barW * .5f, barY, barW, 3.f, 1.5f, op(ac, int((225 + 30 * pulse) * liftA)));
    }
    for (int i = 0; i < rail.count; ++i) {
        auto &slot = rail.slots[i];
        float x = centre + slot.x + slot.reorderOffset;
        int id = slot.action;
        if (slot.divider && i > 0) {
            float split = centre + (rail.slots[i - 1].x + slot.x) * .5f;
            float divPad = barMode ? 8.f : 12.f;
            c.line(split, capTop + divPad, split, capTop + capH - divPad, 0x2effffff);
        }
        if (reordering && i == motion.dockDragFromSlot) continue;
        if (slot.opacity >= .25f)
            c.hit(id, x - DockLayout::STEP * .5f, barMode ? capTop : (capTop - 16.f), DockLayout::STEP,
                  barMode ? capH : (capH + 20.f));
        if (i == dropSlotIdx) continue;
        float z = slot.zoom, lift = slot.lift, hv = slot.hover;
        if (!reordering && (demo || motion.instant)) {
            float mx = demo ? rail.slots[2].x : c.b ? c.b->mx - centre : -10000.f;
            float dx = (mx - slot.x) / 56.f;
            z = p.zoom ? expf(-.5f * dx * dx) : 0;
            lift = z * 14;
            hv = demo && i == 2 ? 1.f : 0.f;
            if (hv > 0) {
                showTip = dockLabel(id);
                showTipX = x;
                tipAlpha = 1;
            }
        }
        c.alpha = slot.opacity;
        float baseIcon = barMode ? 26.f : 36.f;
        float zoomBoost = barMode ? 14.f : 20.f;
        float size = (baseIcon + z * zoomBoost) * (.72f + .28f * slot.opacity);
        float cy = baseY - (barMode ? z * 10.f : lift) + (1.f - slot.opacity) * 8;
        if (hv > .02f) c.circle(x, cy, size * .62f, op(fg, int(24 * hv)));
        if (id == A_OPEN) {
            c.box(x - size * .5f, cy - size * .5f, size, size, size * .26f, ac);
            c.tetoMark(x - size * .30f, cy - size * .30f, size * .60f, fg);
            c.circle(x, capTop + capH - (barMode ? 4.5f : 6.f), barMode ? 1.8f : 2.f, ac);
        } else if (id == A_OPEN_START) {
            float d = size * .36f;
            for (int v : {-1, 1})
                for (int g : {-1, 1})
                    c.box(x + v * size * .22f - d * .5f, cy + g * size * .22f - d * .5f, d, d, 3,
                          (v == 1 && g == 1) ? ac : fg);
        } else if(id==A_MIXER || id==A_NETWORK){
            c.ic(id==A_NETWORK?0xe774:sound.muted?0xe74f:0xe767,x,cy,size*.57f,
                 id==A_MIXER && sound.muted?ac:mix(muted,fg,max(hv,z)));
        } else if (id == A_SYSTRAY) {
            bool trayOpen = systray::isAnyOpen();
            trayRailBtnX = x;
            trayRailBtnTopY = capTop;
            if (trayOpen) {
                float bgS = barMode ? 30.f : 42.f;
                c.box(x - bgS * .5f, cy - bgS * .5f, bgS, bgS, barMode ? 8.f : 12.f, op(ac, 44), op(ac, 145));
            }
            c.ic(trayOpen ? 0xe70d : 0xe70e, x, cy, size * .48f, trayOpen ? ac : mix(muted, fg, max(hv, z)));
            int trayN = demo ? 20 : systray::cachedCount();
            if (trayOpen)
                c.box(x - 6, capTop + capH - (barMode ? 4.5f : 8.f), 12, barMode ? 3.f : 4.f, 1.5f, ac);
            else if (trayN > 0)
                c.circle(x, capTop + capH - (barMode ? 3.5f : 6.f), barMode ? 1.8f : 2.f, op(ac, 210));
        } else if (id == A_OVERFLOW || id == A_TRASH || id == A_SHOW_DESKTOP) {
            bool ovOpen = (id == A_OVERFLOW && dockOverflowMenu.visible);
            if (id == A_OVERFLOW) {
                overflowBtnX = x;
                overflowBtnTopY = capTop;
                if (ovOpen) {
                    float bgS = barMode ? 30.f : 42.f;
                    c.box(x - bgS * .5f, cy - bgS * .5f, bgS, bgS, barMode ? 8.f : 12.f, op(ac, 44), op(ac, 145));
                }
            }
            wchar_t glyph = id == A_TRASH ? 0xe74d : id == A_SHOW_DESKTOP ? 0xe7fb : 0xe712;
            U col = ovOpen ? ac : (id == A_SHOW_DESKTOP ? mix(muted, ac, max(hv, z)) : mix(muted, fg, max(hv, z)));
            c.ic(glyph, x, cy, size * .56f, col);
            if (id == A_OVERFLOW) {
                if (ovOpen)
                    c.box(x - 6, capTop + capH - (barMode ? 4.5f : 8.f), 12, barMode ? 3.f : 4.f, 1.5f, ac);
                else if (!dockOverflow.empty())
                    c.circle(x, capTop + capH - (barMode ? 3.5f : 6.f), barMode ? 1.8f : 2.f, op(ac, 210));
            }
        } else if (auto *app = dockApp(id)) {
            if (app->foreground) {
                float bgS = barMode ? 30.f : 44.f;
                c.box(x - bgS * .5f, cy - bgS * .5f, bgS, bgS, barMode ? 8.f : 12.f, 0x22ffffff, edge);
            }
            bool volume = motion.volumeTime > 0 && motion.volumeKey == slot.key;
            float fade = volume ? MotionEngine::easeOut(min(1.f, motion.volumeTime / .32f)) : 0;
            float radius = size * .5f + 7.f;
            float iconSize = min(size, (radius - 2.f) * 1.4142f);
            drawAppIcon(c, app->icon.get(), x, cy, MotionEngine::lerp(size, iconSize, fade),
                        clamp(max(hv, z * 1.45f), 0.f, 1.f));
            int winN = int(app->windows.size());
            float indY = capTop + capH - (barMode ? 4.5f : 6.f);
            if (app->foreground) {
                c.box(x - 6, capTop + capH - (barMode ? 5.5f : 8.f), 12, barMode ? 3.f : 4.f, 1.5f, ac);
                if (winN >= 2) c.circle(x + 9.5f, indY, 1.6f, 0xd0ffffff);
                if (winN >= 3) c.circle(x - 9.5f, indY, 1.6f, 0xd0ffffff);
            } else if (winN == 1) {
                c.circle(x, indY, barMode ? 1.8f : 2.f, fg);
            } else if (winN >= 2) {
                int pips = min(winN, 3);
                float sp = 5.4f;
                float sx = x - (pips - 1) * sp * .5f;
                for (int k = 0; k < pips; ++k)
                    c.circle(sx + k * sp, indY, barMode ? 1.65f : 1.85f, k == 0 ? fg : 0xa8ffffff);
            }
            if (volume) {
                c.circle(x, cy, radius, 0, op(bgSidebar, int(218 * fade)), 4.f);
                c.circle(x, cy, radius, 0, op(fg, int(52 * fade)), 1.5f);
                if (motion.volumePercent)
                    c.arc(x, cy, radius, -90, 3.6f * motion.volumePercent, op(accents[0], int(255 * fade)), 2);
                showTip = num(motion.volumePercent) + L"%";
                tipAlpha = fade;
                showTipX = x;
            }
        }
        c.alpha = 1;
    }
    if (dropSlotIdx >= 0) {
        auto &slot = rail.slots[dropSlotIdx];
        if (auto *app = dockApp(slot.action)) {
            float settleT =
                MotionEngine::easeOut(clamp(motion.dockDropElapsed / MotionEngine::DROP_SETTLE_DUR, 0.f, 1.f));
            float rem = 1.f - settleT;
            float landT = clamp(motion.dockLandGlowElapsed / MotionEngine::LAND_GLOW_DUR, 0.f, 1.f);
            float landBloom = sinf(landT * PI);
            float restX = centre + slot.x;
            float curX = centre + MotionEngine::lerp(motion.dockDropFromX, slot.x, settleT);
            float curLift = MotionEngine::lerp(motion.dockDropFromLift, 0.f, settleT);
            float curScale = MotionEngine::lerp(motion.dockDropFromScale, 1.f, settleT);
            float curTilt = MotionEngine::lerp(motion.dockDropFromTilt, 0.f, settleT);
            float baseIcon = barMode ? 26.f : 36.f;
            float curSize = baseIcon * curScale;
            float curY = baseY - curLift;
            float haloS = curSize + (barMode ? 14.f : 16.f);
            float cardR = barMode ? 11.f : 14.f;
            if (landBloom > 0.02f) {
                float glowR = (barMode ? 22.f : 30.f) * (0.85f + 0.35f * landT);
                c.radialGlow(restX, baseY, glowR, op(ac, int(92 * landBloom)));
                float ringS = (barMode ? 32.f : 44.f) + 6.f * landT;
                c.box(restX - ringS * .5f, baseY - ringS * .5f, ringS, ringS, barMode ? 9.f : 13.f, 0,
                      op(ac, int(170 * landBloom)), 1.4f);
            }
            if (rem > 0.02f) {
                auto shSt = c.g.Save();
                c.g.TranslateTransform(curX, baseY + (barMode ? 6.f : 10.f));
                c.g.ScaleTransform(1.f, 0.36f);
                c.radialGlow(0.f, 0.f, haloS * 0.68f, op(0xff000000, int(160 * rem)));
                c.g.Restore(shSt);
            }
            if (app->foreground && settleT > 0.35f) {
                float fgA = clamp((settleT - 0.35f) / 0.65f, 0.f, 1.f);
                float bgS = barMode ? 30.f : 44.f;
                c.box(restX - bgS * .5f, baseY - bgS * .5f, bgS, bgS, barMode ? 8.f : 12.f,
                      op(0xffffffff, int(0x22 * fgA)), scaleAlpha(edge, fgA));
            }
            {
                auto cardSt = c.g.Save();
                c.g.TranslateTransform(curX, curY);
                if (fabsf(curTilt) > 0.05f) c.g.RotateTransform(curTilt);
                if (rem > 0.02f) {
                    float hx = -haloS * 0.5f, hy = -haloS * 0.5f;
                    c.fade(hx, hy, haloS, haloS, cardR, op(0xff202129, int(235 * rem)),
                           op(0xff101116, int(242 * rem)), true);
                    c.box(hx, hy, haloS, haloS, cardR, 0, op(ac, int(225 * rem)), 1.5f);
                    c.hairlineTop(hx + 1.f, hy + 0.5f, haloS - 2.f, cardR, op(0xffffffff, int(76 * rem)));
                }
                float colorMix = clamp(max(rem, max(slot.hover, slot.zoom * 1.45f)), 0.f, 1.f);
                drawAppIcon(c, app->icon.get(), 0.f, 0.f, curSize, colorMix);
                c.g.Restore(cardSt);
            }
            if (settleT > 0.45f) {
                float dotA = clamp((settleT - 0.45f) / 0.55f, 0.f, 1.f);
                if (app->foreground)
                    c.box(restX - 6, capTop + capH - (barMode ? 4.5f : 8.f), 12, barMode ? 3.f : 4.f, 1.5f,
                          scaleAlpha(ac, dotA));
                else if (!app->windows.empty())
                    c.circle(restX, capTop + capH - (barMode ? 3.5f : 6.f), barMode ? 1.8f : 2.f,
                             scaleAlpha(fg, dotA));
            }
        }
    }
    bool dragTipActive = false;
    float dragTipY = 0.f;
    if (reordering) {
        auto &dragSlot = rail.slots[motion.dockDragFromSlot];
        if (auto *app = dockApp(dragSlot.action)) {
            float liftT = max(0.25f, motion.dockDragLiftT);
            float minClamp = left + 24.f;
            float maxClamp = left + capsuleW - 24.f;
            if (motion.dockDragMinSlot >= 0 && motion.dockDragMinSlot < rail.count &&
                motion.dockDragMaxSlot >= motion.dockDragMinSlot && motion.dockDragMaxSlot < rail.count) {
                minClamp = max(minClamp, centre + rail.slots[motion.dockDragMinSlot].x - 18.f);
                maxClamp = min(maxClamp, centre + rail.slots[motion.dockDragMaxSlot].x + 18.f);
            }
            float dx = clamp(centre + motion.dockDragX, minClamp, maxClamp);
            float baseIcon = barMode ? 26.f : 36.f;
            float dragScale = 1.f + 0.18f * liftT;
            float dragSize = baseIcon * dragScale;
            float liftPx = 18.f * liftT;
            float dy = baseY - liftPx;
            float haloS = dragSize + (barMode ? 14.f : 16.f);
            float cardR = barMode ? 11.f : 14.f;
            // Soft dark elliptical drop shadow cast onto the bar beneath the lifted card
            {
                auto shSt = c.g.Save();
                c.g.TranslateTransform(dx, baseY + (barMode ? 6.f : 10.f));
                c.g.ScaleTransform(1.f, 0.36f);
                c.radialGlow(0.f, 0.f, haloS * 0.68f, op(0xff000000, int(180 * liftT)));
                c.g.Restore(shSt);
            }
            // Outer crimson ambient halo behind the lifted card
            c.radialGlow(dx, dy, haloS * 0.92f, op(ac, int(76 * liftT)));
            {
                auto cardSt = c.g.Save();
                c.g.TranslateTransform(dx, dy);
                if (fabsf(motion.dockDragTilt) > 0.05f) c.g.RotateTransform(motion.dockDragTilt);
                float hx = -haloS * 0.5f, hy = -haloS * 0.5f;
                c.fade(hx, hy, haloS, haloS, cardR, op(0xff21222b, int(244 * liftT)),
                       op(0xff101116, int(248 * liftT)), true);
                c.box(hx, hy, haloS, haloS, cardR, 0, op(ac, int(235 * liftT)), 1.5f);
                c.hairlineTop(hx + 1.f, hy + 0.5f, haloS - 2.f, cardR, op(0xffffffff, int(86 * liftT)));
                drawAppIcon(c, app->icon.get(), 0.f, 0.f, dragSize, 1.f);
                c.g.Restore(cardSt);
            }
            showTip = motion.dockDragTip.empty() ? app->name : motion.dockDragTip;
            showTipX = dx;
            tipAlpha = liftT;
            dragTipActive = true;
            dragTipY = max(6.f, dy - haloS * 0.5f - 34.f);
        }
    }
    if (tipAlpha > 0.02f && !showTip.empty() && (dragTipActive || !winPeek.visible)) {
        float prevA = c.alpha;
        c.alpha = tipAlpha;
        bool pinBadge = dragTipActive && motion.dockDragPinAction;
        float maxTw = dragTipActive ? 232.f : 196.f;
        float tw = clamp(ceilf(c.measureW(showTip, 12.f, FONT_UI_MED)) + (pinBadge ? 34.f : 24.f), 56.f, maxTw);
        float txp = clamp(showTipX - tw * .5f, 4.f, w - tw - 4.f);
        float typ = dragTipActive ? dragTipY : (capTop - 52.f + (1.f - tipAlpha) * 8.f);
        U pillBorder = pinBadge ? op(ac, 165) : (dragTipActive ? 0x42ffffff : 0x34ffffff);
        c.box(txp, typ, tw, 26.f, 13.f, dragTipActive ? 0xf20a0b0f : 0xe80a0b0f, pillBorder);
        c.hairlineTop(txp, typ, tw, 13.f, pinBadge ? op(ac, 90) : 0x26ffffff);
        if (pinBadge) {
            c.circle(txp + 12.f, typ + 13.f, 3.2f, ac);
            c.tx(showTip, txp + 20.f, typ, tw - 28.f, 26.f, 12, fg, 1, 0);
        } else {
            c.tx(showTip, txp + 6.f, typ, tw - 12.f, 26.f, 12, fg, 1, 1);
        }
        c.alpha = prevA;
    }
    c.g.Restore(st);
}

// Familiar 2.0 Dynamic Island + Island 2.0 Live System OSD, Synced Lyrics, and Clipboard Tab:
// Fused flush to y = 0 (flat top bezel edge, deep 24px bottom corners) + 12px transparent gap + floating tab pill.
void island(C &c, float t, int canvasW, bool demo = false) {
    c.scope = ISLAND;
    t = clamp(t, 0.f, 1.f);
    Ticks n = now();

    wstring curLyric, nextLyric;
    float lyricFade = 1.f;
    bool hasLyric = false;
    if (demo && p.lyrics && song.playing) {
        curLyric = tr(L"Кружится мир в неоновых огнях…", L"City lights spin in the dark…");
        nextLyric = tr(L"И ветер уносит голоса в ночь", L"Voices drift away at night");
        hasLyric = true;
    } else if (!demo && p.lyrics && song.playing && !paused) {
        hasLyric = lyrics::engine.activeLine(song.elapsed(), curLyric, nextLyric, lyricFade);
    }

    float baseCollapsedW = demo ? float(widths[ISLAND]) : island2::state.pillW;
    float curW = MotionEngine::lerp(baseCollapsedW, float(ISLAND_EXP_W), t);
    float curH = MotionEngine::lerp(float(heights[ISLAND]), 232.f, t);
    float curR = MotionEngine::lerp(14.f, 24.f, t);
    float ox = (canvasW - curW) * .5f;
    auto tm = today();

    // Main top-fused smoked obsidian notch card (or full floating rounded pill when p.floating == 1)
    if(p.floating) {
        curR=MotionEngine::lerp(17.f,24.f,t);
        c.fade(ox,0,curW,curH,curR,0xf008090c,0xf20d0a0c,true);
    } else c.notchFade(ox, 0.f, curW, curH, curR, 0xf008090c, 0xf20d0a0c, true);
    auto clipSt = c.g.Save();
    GraphicsPath clipPath;
    if(p.floating)roundPath(clipPath,ox,0,curW,curH,curR);
    else notchPath(clipPath, ox, 0.f, curW, curH, curR);
    c.g.SetClip(&clipPath, CombineModeIntersect);

    // Subtle crimson/ambient bottom warm glow inside expanded notch (frame_07 / frame_08)
    if (t > 0.05f) {
        c.radialGlow(ox + curW * 0.5f, curH + 28.f, curW * 0.62f, op(ac, int(58 * t)));
    }

    // Collapsed top-bezel notch content (216 normal <-> 276 OSD <-> 344 synced lyrics)
    float pillA = clamp(1.f - t * 3.4f, 0.f, 1.f);
    if (pillA > 0.01f) {
        float prevA = c.alpha;
        c.alpha = pillA;
        if (t < 0.1f) c.hit(A_COLLAPSE, ox, 0, curW, curH);

        float osdA = demo ? 0.f : island2::state.osdAlpha(n);
        if (osdA > 0.02f) {
            // Live System OSD Pill (Volume / Keyboard RU-EN / Clipboard Copy / Focus)
            c.alpha = pillA * osdA;
            auto &o = island2::state;
            if (o.kind == island2::OSD_VOLUME) {
                c.ic(o.muted ? 0xe74f : 0xe767, ox + 22.f, 17.f, 14.f, o.muted ? ac : fg);
                float titleW = o.muted ? 78.f : 48.f;
                float bx = ox + 40.f, bw = max(32.f, curW - titleW - 60.f);
                c.box(bx, 14.f, bw, 6.f, 3.f, 0x28ffffff);
                float fillW = o.muted ? 0.f : bw * clamp(o.value, 0.f, 1.f);
                if (fillW > 2.f) c.box(bx, 14.f, fillW, 6.f, 3.f, ac);
                c.mono(o.title, ox + curW - titleW - 12.f, 0.f, titleW, 34.f, 11.5f, o.muted ? ac : fg, 2);
            } else if (o.kind == island2::OSD_LANG) {
                c.ic(0xe774, ox + 22.f, 17.f, 13.5f, ac);
                c.tx(o.detail, ox + 38.f, 0.f, curW - 96.f, 34.f, 12.f, muted);
                c.box(ox + curW - 50.f, 6.f, 36.f, 22.f, 7.f, op(ac, 48), op(ac, 165));
                c.mono(o.title, ox + curW - 50.f, 6.f, 36.f, 22.f, 11.5f, fg, 1);
            } else if (o.kind == island2::OSD_CLIP) {
                c.ic(0xe77f, ox + 22.f, 17.f, 13.5f, positive);
                c.tx(o.detail.empty() ? o.title : o.detail, ox + 38.f, 0.f, curW - 54.f, 34.f, 12.f, fg);
            } else {
                c.ic(0xe916, ox + 22.f, 17.f, 13.5f, ac);
                c.tx(o.title, ox + 38.f, 0.f, curW - 54.f, 34.f, 12.f, fg, 1);
            }
        } else if (hasLyric && curW > 235.f) {
            // Live Synced Lyrics Pill inside collapsed notch
            if (cover)
                c.img(cover.get(), ox + 14.f, 7.f, 20.f, 20.f, 5);
            else
                c.tetoMark(ox + 14.f, 9.f, 16.f, ac);
            c.alpha = pillA * lyricFade;
            c.tx(L"♪ " + curLyric, ox + 40.f, 0.f, curW - 88.f, 34.f, 12.f, fg, 1, 1);
            c.alpha = pillA;
            eqBars4(c, ox + curW - 40.f, 17.f, song.playing && !paused, 12.f);
        } else {
            if (cover)
                c.img(cover.get(), ox + 14.f, 7.f, 20.f, 20.f, 5);
            else
                c.tetoMark(ox + 14.f, 9.f, 16.f, ac);
            c.mono(focusEnd ? timeStr(focusLeft()) : hourStr(tm), ox + 44.f, 0.f, curW - 96.f, 34.f, 13, fg, 1);
            eqBars4(c, ox + curW - 44.f, 17.f, song.playing && !paused, 12.f);
        }
        c.alpha = prevA;
    }

    // Expanded notch interior (424x232)
    float expA = clamp((t - 0.22f) / 0.78f, 0.f, 1.f);
    if (expA > 0.01f) {
        float prevA = c.alpha;
        c.alpha = expA;
        float rise = (1.f - expA) * 10.f;
        float x0 = ox;
        auto innerSt = c.g.Save();
        c.g.TranslateTransform(0.f, rise);

        if (isTab == 0) {
            // Player Tab + Live Synchronized Lyrics strip
            album(c, x0 + 20.f, 16.f, 60.f, 12);
            c.tx(currentTitle(), x0 + 94.f, 20.f, 198.f, 26.f, 15.5f, 0xffffffff, 1);
            c.tx(currentBy(), x0 + 94.f, 46.f, 198.f, 20.f, 12.5f, 0xff8e8e95);
            miniBtn(c, A_LYRICS, x0 + 308.f, 40.f, 0xed1e, p.lyrics != 0, 13.f);
            likeButton(c, x0 + 340.f, 40.f);
            // 4 crimson equalizer dots (paused) / dancing bars (playing) top-right
            eqBars4(c, x0 + 372.f, 40.f, (song.playing && !paused) || (motion.instant && t > 0.9f), 16.f);

            // Live Synced Lyrics ribbon (subtle, zero clutter when unavailable)
            if (hasLyric) {
                float lyA = c.alpha;
                c.alpha = lyA * lyricFade;
                c.tx(L"♪ " + curLyric, x0 + 20.f, 80.f, 384.f, 20.f, 12.f, mix(fg, ac, 0.16f), 1, 1);
                c.alpha = lyA;
            }

            // Living crimson sine-wave progress bar (frame_07 flat <-> frame_08 wave)
            bool liveStream = song.connected && song.playing && song.duration <= 0;
            float wAmp = motion.instant ? 1.f : motion.waveAmp;
            waveSeekbar(c, A_SEEK, x0 + 20.f, 112.f, 384.f, liveStream ? 1.f : fraction(), wAmp);
            c.mono(liveStream ? L"LIVE" : timeStr(int(song.elapsed())), x0 + 20.f, 120.f, 76.f, 18.f, 11,
                   liveStream ? ac : 0xff8e8e95);
            wstring remStr = liveStream ? song.source
                             : song.duration > 0 ? L"-" + timeStr(max(0, int(ceil(song.duration - song.elapsed()))))
                                                 : L"–:––";
            c.mono(remStr, x0 + 296.f, 120.f, 108.f, 18.f, 11, 0xff8e8e95, 2);

            // Minimal crisp transport icons with radial glass hover halo
            minimalTransport(c, x0 + 212.f, 160.f, 54.f, true);

            // Bottom audio output & sleek volume slider
            miniBtn(c, A_MUTE, x0 + 28.f, 204.f, sound.muted ? 0xe74f : 0xe767, false, 13);
            c.hit(A_POSITION, x0 + 44.f, 190.f, 224.f, 28.f);
            c.tx(sound.label, x0 + 46.f, 192.f, 220.f, 24.f, 11.5f, 0xff8e8e95);
            seekbar(c, A_VOLUME, x0 + 292.f, 204.f, 108.f, sound.muted ? 0.f : sound.level / 100.f);
        } else if (isTab == 1) {
            // 3x2 compact gallery for all 6 built-in scenes inside the Dynamic Island
            for (int j = 0; j < BUILTIN_BG; j++) {
                float sx = x0 + 20.f + 132.f * (j % 3);
                float sy = 14.f + 78.f * (j / 3);
                c.hit(A_SELECT + j, sx, sy, 120.f, 70.f);
                float hv = c.hoverT(A_SELECT + j);
                c.img(preview(j), sx, sy, 120.f, 52.f, 8);
                c.box(sx, sy, 120.f, 52.f, 8, 0, p.bg == j ? ac : mix(0x22ffffff, 0x44ffffff, hv),
                      p.bg == j ? 1.8f : 1.f);
                c.tx(tit[j], sx, sy + 53.f, 120.f, 17.f, 11, p.bg == j ? fg : muted, p.bg == j ? 1 : 0, 1);
            }
            c.btn(A_PAUSE, x0 + 20.f, 178.f, 184.f, 36.f, paused ? tr(L"Продолжить", L"Resume") : tr(L"Пауза", L"Pause"),
                  paused ? 0xe768 : 0xe769, 0);
            c.btn(A_FULL, x0 + 220.f, 178.f, 184.f, 36.f, tr(L"На весь экран", L"Fullscreen"), 0xe740, 1);
        } else if (isTab == 2) {
            int left = focusLeft();
            int total = max(60, p.focus * 60);
            float prog = 1.f - clamp(float(left) / float(total), 0.f, 1.f);
            float rcx = x0 + 84.f, rcy = 90.f;
            c.circle(rcx, rcy, 44.f, 0xff0b0c10, 0x22ffffff, 3.f);
            c.arc(rcx, rcy, 44.f, -90.f, 360.f * max(0.02f, prog), ac, 3.f);
            c.mono(num(p.focus) + tr(L"м", L"m"), rcx - 28.f, rcy - 12.f, 56.f, 24.f, 13, muted, 1);
            c.tx(tr(L"Сеанс фокуса", L"Focus session"), x0 + 156.f, 44.f, 232.f, 20.f, 13, muted);
            c.mono(timeStr(left), x0 + 154.f, 66.f, 240.f, 58.f, 46, fg);
            c.btn(A_FOCUS, x0 + 20.f, 174.f, 204.f, 38.f, focusEnd ? tr(L"Пауза", L"Pause") : tr(L"Старт", L"Start"),
                  focusEnd ? 0xe769 : 0xe768, 1);
            c.btn(A_RESET_TIME, x0 + 234.f, 174.f, 44.f, 38.f, L"", 0xe72c, 0);
            c.btn(A_FOCUS_LEN, x0 + 288.f, 174.f, 116.f, 38.f, num(p.focus) + tr(L" мин", L" min"), 0, 0);
        } else if (isTab == 3) {
            tasks(c, int(x0 + 20), 14, 384, 4, false, true);
            c.btn(A_NEW_DAILY,x0+20,134,186,32,tr(L"Ежедневно",L"Daily"),0xe8ee,0);
            if(p.tasks.size()>4)c.btn(A_TASK_PAGE,x0+218,134,186,32,agenda::firstTask?tr(L"Назад",L"Back"):tr(L"Ещё",L"More"),0,0);
            c.btn(A_NEW_TASK, x0 + 20.f, 178.f, 186.f, 34.f, tr(L"Добавить", L"Add"), 0xe710, 1);
            c.btn(A_CLEAR_TASK, x0 + 218.f, 178.f, 186.f, 34.f, tr(L"Убрать разовые ✓", L"Clear done once"), 0, 0);
        } else {
            // Tab 4: In-Memory Clipboard History («Буфер обмена»)
            auto &clips = island2::state.clips;
            c.ic(0xe77f, x0 + 28.f, 27.f, 14.f, ac);
            c.tx(tr(L"Буфер обмена", L"Clipboard"), x0 + 44.f, 16.f, 160.f, 22.f, 14.f, fg, 1);
            c.mono(fmt(L"%d / %d", int(clips.size()), int(island2::State::MAX_CLIPS)), x0 + 188.f, 16.f, 64.f, 22.f,
                   11.5f, dim);
            if (!clips.empty()) {
                c.btn(A_CLIP_CLEAR, x0 + 312.f, 14.f, 92.f, 26.f, tr(L"Очистить", L"Clear"), 0, 0);
            }
            if (clips.empty()) {
                c.tx(tr(L"Копируйте текст (Ctrl+C) — история появится здесь", L"Copy text (Ctrl+C) to see it here"), x0 + 20.f, 88.f, 384.f, 24.f, 12.5f, muted,
                     0, 1);
                c.tx(tr(L"Хранится только в памяти, на диск не пишется", L"In memory only. Nothing written to disk."), x0 + 20.f, 114.f, 384.f, 20.f, 11.5f, dim, 0, 1);
            } else {
                int showN = min(5, int(clips.size()));
                for (int i = 0; i < showN; ++i) {
                    float ry = 48.f + i * 33.f;
                    int cid = A_CLIP_COPY + i;
                    c.hit(cid, x0 + 18.f, ry, 388.f, 30.f);
                    float hv = c.hoverT(cid);
                    bool flashed = (island2::state.copiedFlashIdx == i && n < island2::state.copiedFlashUntil);
                    c.box(x0 + 18.f, ry, 388.f, 30.f, 8.f,
                          flashed ? op(positive, 34) : op(fg, int(10 + 18 * hv)),
                          flashed ? op(positive, 120) : (hv > 0.05f ? edgeHi : 0));
                    c.tx(clips[i].preview, x0 + 28.f, ry, 304.f, 30.f, 12.f, fg);
                    c.mono(flashed ? L"✓ OK" : clips[i].timeLabel, x0 + 338.f, ry, 60.f, 30.f, 10.5f,
                           flashed ? positive : dim, 2);
                }
            }
        }

        c.g.Restore(innerSt);
        c.alpha = prevA;
    }

    c.g.Restore(clipSt);
    // Crisp outer specular rim (top edge flush to screen bezel when docked, clean rounded pill rim when floating)
    if (!p.floating) {
        GraphicsPath rim;
        float rBot = min({curR, curW * .5f, curH});
        float d = rBot * 2.f;
        rim.AddLine(ox + 0.5f, 0.f, ox + 0.5f, curH - rBot);
        rim.AddArc(ox + 0.5f, curH - d - 0.5f, d, d, 180.f, -90.f);
        rim.AddLine(ox + rBot, curH - 0.5f, ox + curW - rBot, curH - 0.5f);
        rim.AddArc(ox + curW - d - 0.5f, curH - d - 0.5f, d, d, 90.f, -90.f);
        rim.AddLine(ox + curW - 0.5f, curH - rBot, ox + curW - 0.5f, 0.f);
        Pen rimPen(Color(c.ca(0x2cffffff)), 1.f);
        c.g.DrawPath(&rimPen, &rim);
    } else {
        c.box(ox + 0.5f, 0.5f, curW - 1.f, curH - 1.f, curR, 0, 0x33ffffff, 1.f);
        c.hairlineTop(ox + 1.f, 0.5f, curW - 2.f, curR, 0x26ffffff);
    }

    // Detached floating dark glass pill tab bar (282x36, 5 tabs + Pin + Collapse)
    float pillT = MotionEngine::easeOut(clamp((t - 0.30f) / 0.70f, 0.f, 1.f));
    if (pillT > 0.01f) {
        float prevA = c.alpha;
        c.alpha = pillT;
        float pillW = 282.f, pillH = 36.f;
        float pillX = (canvasW - pillW) * 0.5f;
        float pillY = curH + 12.f - (1.f - pillT) * 10.f;

        c.fade(pillX, pillY, pillW, pillH, 18.f, 0xf2111216, 0xf407080b, true);
        c.box(pillX, pillY, pillW, pillH, 18.f, 0, 0x30ffffff, 1.f);
        c.hairlineTop(pillX, pillY, pillW, 18.f, 0x24ffffff);

        const wchar_t tabIc[] = {0xe8d6, 0xe91b, 0xe708, 0xe9d5, 0xe77f};
        float itemStart = pillX + 12.f;
        float itemStep = 38.f;
        int curTab = clamp(isTab, 0, 4);
        float tabTargetX = itemStart + curTab * itemStep;
        if (motion.instant) {
            motion.islandTabX = motion.islandTabTarget = tabTargetX;
            motion.islandTabInit = true;
        } else {
            motion.setIslandTab(curTab, tabTargetX);
        }
        // Smooth sliding translucent highlight pill behind active icon
        c.box(motion.islandTabX, pillY + 4.f, 34.f, 28.f, 14.f, 0x28ffffff, 0x24ffffff);

        for (int i = 0; i < 5; i++) {
            float ix = itemStart + i * itemStep;
            c.hit(A_ITAB + i, ix, pillY + 2.f, 34.f, 32.f);
            float hv = c.hoverT(A_ITAB + i);
            if (i != curTab && hv > 0.01f)
                c.box(ix, pillY + 4.f, 34.f, 28.f, 14.f, op(fg, int(18 * hv)));
            c.ic(tabIc[i], ix + 17.f, pillY + 18.f, 14, i == curTab ? 0xffffffff : mix(0x90ffffff, fg, hv));
        }

        // Subtle divider + Pin + Collapse chevron inside floating pill
        float sepX = itemStart + 5 * itemStep + 2.f;
        c.line(sepX, pillY + 10.f, sepX, pillY + 26.f, 0x24ffffff, 1.f);

        auto pillAct = [&](int id, float cx, wchar_t ico, bool active) {
            c.hit(id, cx - 15.f, pillY + 2.f, 30.f, 32.f);
            float hv = c.hoverT(id);
            if (hv > 0.01f || active)
                c.circle(cx, pillY + 18.f, 13.f, active ? op(ac, 48) : op(fg, int(20 * hv)));
            c.ic(ico, cx, pillY + 18.f, 12.5f, active ? ac : mix(0x99ffffff, fg, hv));
        };
        pillAct(A_ISPIN, sepX + 22.f, 0xe718, pinnedIsland);
        pillAct(A_COLLAPSE, sepX + 54.f, 0xe70e, false);

        c.alpha = prevA;
    }
}

// Backward-compatible overload
void island(C &c, bool open) {
    island(c, open ? 1.f : 0.f, open ? ISLAND_EXP_W : widths[ISLAND], true);
}

void topBar(C &c, int id) {
    c.scope = id;
    int w = widths[id], h = heights[id];
    glass(c, w, h, 10, true);
    auto t = today();
    if (id == BARL) {
        c.hit(A_OPEN, 0, 0, w, h);
        c.tetoMark(12, 10, 16, ac);
        c.tx(foreName, 36, 0, w - 48.f, float(h), 13, fg, 1);
    } else {
        miniBtn(c, A_MUTE, 22, 18, sound.muted ? 0xe74f : 0xe767, false, 14);
        int vol = motion.numsInit ? int(lroundf(motion.dispVol)) : sound.level;
        c.mono(num(vol) + L"%", 40, 0, 38, float(h), 12, fg);
        c.hit(A_MIXER,38,0,42,float(h));
        c.hit(A_NETWORK,80,0,36,float(h));
        c.ic(0xe774,98,18,14,mix(muted,fg,c.hoverT(A_NETWORK)));
        c.hit(A_SWITCH_KBD, 116, 0, 38, float(h));
        float khv = c.hoverT(A_SWITCH_KBD);
        if (khv > 0.02f) c.box(117, 6, 33, float(h - 12), 6, op(fg, int(18 * khv)));
        c.mono(testing?L"RU":keyboardLang(),113,0,41,float(h),11,mix(muted,fg,khv),1);
        c.line(156, 10, 156, 26, edge, 1);
        c.tx(dateStr(t, L"ddd, d MMM"), 168, 0, w - 180.f, float(h), 12.5f, muted, 0, 1);
    }
}

#include "Updater.hpp"
