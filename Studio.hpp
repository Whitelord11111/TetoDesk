#pragma once
#include "Widgets.hpp"

// Strict 4px / 8px Studio geometry:
// Sidebar: 0..240 | Top Bar: 0..60 | Content: x = 268, w = 824 (right margin 28)
constexpr int SB_W = 240;
constexpr int CX = 268;
constexpr int CW = 824;
constexpr int TOP_H = 60;

wstring themeName(int i) {
    return i < 3 ? tit[i] : (p.custom.empty() ? L"Своя сцена" : baseName(p.custom));
}

struct StaggerScope {
    C &c;
    GraphicsState st;
    float prevAlpha;
    StaggerScope(C &canvas, int groupIdx) : c(canvas), st(canvas.g.Save()), prevAlpha(canvas.alpha) {
        float a = motion.pageAlpha(groupIdx);
        float dy = motion.pageRise(groupIdx);
        c.alpha = prevAlpha * a;
        if (dy > 0.05f) c.g.TranslateTransform(0.f, dy);
    }
    ~StaggerScope() {
        c.alpha = prevAlpha;
        c.g.Restore(st);
    }
};

void sectionLabel(C &c, float x, float y, const wstring &label) {
    c.tx(label, x, y, 400, 20, 13, muted, 1);
}

void row(C &c, int id, int x, int y, int w, const wstring &title, const wstring &sub, bool checked,
         wchar_t ic = 0, int h = 68) {
    float hv = c.hoverT(id);
    U fill = mix(panel, 0xff1e1e21, hv * 0.8f);
    c.box(float(x), float(y), float(w), float(h), 12, fill, mix(edge, edgeHi, hv * 0.5f));
    int offset = ic ? 60 : 16;
    if (ic) {
        c.box(float(x + 16), float(y + (h - 32) / 2), 32, 32, 8, surfRaised, edge);
        c.ic(ic, float(x + 32), float(y + h / 2), 16, checked ? fg : muted);
    }
    c.tx(title, float(x + offset), float(y + h / 2 - 20), float(w - offset - 68), 22, 14, fg, 1);
    c.tx(sub, float(x + offset), float(y + h / 2 + 1), float(w - offset - 68), 18, 12, dim);
    c.toggle(id, float(x + w - 54), float(y + (h - 22) / 2), checked);
}

void slider(C &c, int id, float x, float y, float w, const wstring &s, int value) {
    c.tx(s, x, y, w - 52, 20, 13.5f, fg, 1);
    c.mono(num(value) + L"%", x + w - 52, y, 52, 20, 12.5f, muted, 2);
    seekbar(c, id, x, y + 36, w, value * .01f);
}

void side(C &c) {
    c.box(0, 0, float(SB_W), float(DH), 0, bgSidebar);
    c.line(float(SB_W), 0, float(SB_W), float(DH), edge);

    // Brand header: flat geometric Teto mark + wordmark + quiet mono 04 channel badge
    c.tetoMark(20, 18, 22, ac);
    c.tx(L"Teto Desk", 52, 14, 136, 30, 16, fg, 1);
    c.box(196, 19, 28, 20, 4, panel, edge);
    c.mono(L"04", 196, 19, 28, 20, 11, dim, 1);
    c.line(0, float(TOP_H), float(SB_W), float(TOP_H), edge);

    // Navigation section label
    c.tx(L"Студия", 20, 84, 180, 20, 12, dim);

    // Sliding active highlight bar (180ms ease-out gliding between tabs)
    float activeY = motion.instant ? MotionEngine::navYForTab(page) : motion.navY;
    c.fade(12, activeY, 216, 36, 8, 0xff262629, 0xff1e1e21, true);
    c.box(12, activeY, 216, 36, 8, 0, 0x1cffffff);
    c.hairlineTop(12, activeY, 216, 8, specular);

    wchar_t icons[] = {0xe80f, 0xe91b, 0xe80a, 0xe8a9, 0xe8d6, 0xe7e8, 0xe713};
    for (int i = 0; i < 7; i++) {
        if (i == 5) {
            c.line(16, 320, 224, 320, 0x0effffff);
            c.tx(L"Система", 20, 332, 180, 20, 12, dim);
        }
        float y = MotionEngine::navYForTab(i);
        c.hit(A_TAB + i, 12, y, 216, 36);
        bool sel = (i == page);
        float hv = c.hoverT(A_TAB + i);
        if (!sel && hv > 0.01f) c.box(12, y, 216, 36, 8, op(fg, int(12 * hv)));
        // Strict single icon column at x=30, labels aligned at x=48
        c.ic(icons[i], 30, y + 18, 16, sel ? fg : mix(dim, muted, hv));
        c.tx(pages[i], 48, y, 148, 36, 13.5f, sel ? fg : mix(muted, fg, hv), sel ? 1 : 0);
        // Quiet right-aligned mono shortcut number
        if (sel || hv > 0.1f) {
            c.box(200, y + 9, 18, 18, 4, sel ? panel : op(panel, int(200 * hv)),
                  sel ? edgeHi : op(edge, int(255 * hv)));
            c.mono(num(i + 1), 200, y + 8.5f, 18, 18, 10.5f, sel ? muted : dim, 1);
        } else {
            c.mono(num(i + 1), 200, y + 8.5f, 18, 18, 10.5f, 0x557e7e86, 1);
        }
    }

    // Bottom compact live telemetry readout card
    c.box(12, 584, 216, 76, 12, panel, edge);
    c.tx(L"Память", 24, 596, 104, 18, 12, dim);
    c.circle(152, 605, 3, p.eco ? positive : dim);
    c.mono(p.eco ? L"Эко" : num(p.fps) + L" к/с", 160, 596, 56, 18, 11, muted, 2);
    float appMb = motion.numsInit ? motion.dispOurs : load.ours;
    int cpuVal = motion.numsInit ? int(lroundf(motion.dispCpu)) : load.cpu;
    c.mono(fmt(L"%.1f МБ", appMb), 24, 620, 128, 28, 19, fg);
    c.mono(fmt(L"ЦП %d%%", cpuVal), 152, 624, 64, 22, 11.5f, muted, 2);

    // Exit row aligned to exact nav column
    c.hit(A_EXIT, 12, 672, 216, 36);
    float exitHv = c.hoverT(A_EXIT);
    if (exitHv > 0.01f) c.box(12, 672, 216, 36, 8, op(negative, int(24 * exitHv)));
    c.ic(0xe7e8, 30, 690, 16, mix(dim, negative, exitHv));
    c.tx(L"Выйти", 48, 672, 160, 36, 13.5f, mix(muted, negative, exitHv), 0);
}

void hero(C &c, int x, int y, int w, int h) {
    c.box(float(x), float(y), float(w), float(h), 12, bgSidebar);

    // Live video frame or smooth 320ms crossfade between wallpapers
    float cf = motion.heroCrossfade();
    auto heroFocusX = [](int idx) { return idx == 1 ? .74f : idx == 2 ? .52f : .48f; };
    auto heroFocusY = [](int idx) { return idx == 1 ? .34f : idx == 2 ? .42f : .44f; };
    if (cf < 0.995f && motion.heroFrom != choice) {
        c.img(livePreview(motion.heroFrom), float(x), float(y), float(w), float(h), 12,
              heroFocusX(motion.heroFrom), heroFocusY(motion.heroFrom), 1.f);
    }
    c.img(livePreview(choice), float(x), float(y), float(w), float(h), 12,
          heroFocusX(choice), heroFocusY(choice), cf);

    // Calm neutral dark scrim on left half so headline sits on quiet empty space
    auto mask = c.g.Save();
    GraphicsPath crop;
    roundPath(crop, float(x), float(y), float(w), float(h), 12);
    c.g.SetClip(&crop, CombineModeIntersect);
    c.fade(float(x), float(y), w * .62f, float(h), 0, 0xf2141415, 0x00141415, false);
    c.fade(float(x), float(y + h - 96), float(w), 96.f, 0, 0x00141415, 0xc8141415, true);
    c.g.Restore(mask);
    c.box(float(x), float(y), float(w), float(h), 12, 0, edgeHi);

    // Quiet mono index + subtle live indicator when MP4/GIF/WPE/converting is active
    int totalSlots = p.custom.empty() ? 3 : 4;
    bool isLive = videoBridge.hasVideo && videoBridge.hasVideo(choice);
    bool converting = videoBridge.isConverting && videoBridge.isConverting();
    c.mono(fmt(L"%02d / %02d", choice + 1, totalSlots), float(x + 28), float(y + 28), 76, 18, 12, muted);
    if (converting) {
        c.circle(float(x + 96), float(y + 37), 3.f, positive);
        c.tx(L"Конвертация видео…", float(x + 106), float(y + 28), 180, 18, 12, fg, 1);
    } else if (p.wpePass) {
        c.circle(float(x + 96), float(y + 37), 3.f, positive);
        c.tx(L"Wallpaper Engine", float(x + 106), float(y + 28), 160, 18, 12, fg, 1);
    } else if (isLive) {
        c.circle(float(x + 96), float(y + 37), 3.f, ac);
        c.tx(choice == 3 && isGifFile(p.custom) ? L"Живой GIF" : L"Живое видео", float(x + 106), float(y + 28), 120,
             18, 12, fg, 1);
    }

    // Scene headline (weight 400/500 display face — never heavy bold 700)
    c.tx(themeName(choice), float(x + 28), float(y + 56), 440, 44, 34, fg, 2);
    const wchar_t *desc[] = {L"Тёмный багрянец и фактурный графит",
                             L"Силуэт SynthV Тето в очках и белой шляпе",
                             L"Топография, алый взгляд и свет экрана",
                             isGifFile(p.custom)     ? L"Пользовательская анимация GIF"
                             : isVideoFile(p.custom) ? L"Пользовательское живое видео"
                                                     : L"Пользовательское изображение"};
    c.tx(desc[clamp(choice, 0, 3)], float(x + 28), float(y + 108), 400, 22, 14, muted);

    // One primary + one secondary action
    bool active = wallRenderActive() && p.bg == choice;
    if (active) {
        c.btn(A_APPLY, float(x + 28), float(y + h - 64), 176, 40, L"Активна на столе", 0, 4);
    } else {
        c.btn(A_APPLY, float(x + 28), float(y + h - 64), 176, 40, L"Применить тему", 0xe768, 1);
    }
    c.btn(A_TAB + 1, float(x + 216), float(y + h - 64), 124, 40, L"Эффекты", 0xe71d, 2);

    // Clean pager buttons at bottom-right
    c.btn(A_STEP_BACK, float(x + w - 104), float(y + h - 60), 36, 36, L"", 0xe76b, 2);
    c.btn(A_STEP, float(x + w - 60), float(y + h - 60), 36, 36, L"", 0xe76c, 2);
}

void studio(C &c) {
    {
        StaggerScope sg(c, 0);
        hero(c, CX, 84, CW, 296);
    }
    {
        StaggerScope sg(c, 1);
        sectionLabel(c, float(CX), 400, L"Сцены");
        // Quiet text link for adding custom wallpaper or live video (tight icon-to-label alignment)
        wstring impLbl = L"Свои обои или видео";
        float impTw = c.measureW(impLbl, 13.f, FONT_UI);
        float impW = ceilf(impTw) + 32.f;
        float impX = float(CX + CW) - impW;
        c.hit(A_IMPORT, impX, 396, impW, 28);
        float impHv = c.hoverT(A_IMPORT);
        if (impHv > 0.01f) c.box(impX, 396, impW, 28, 6, op(fg, int(12 * impHv)));
        c.ic(0xe710, impX + 12, 410, 12, mix(muted, fg, impHv));
        c.tx(impLbl, impX + 24, 396, impW - 28, 28, 13, mix(muted, fg, impHv), 0, 0);

        for (int i = 0; i < 3; i++) {
            float xx = float(CX + 280 * i), yy = 432.f;
            c.hit(A_SELECT + i, xx, yy, 264, 136);
            float hv = c.hoverT(A_SELECT + i);
            bool sel = (i == choice);
            c.img(preview(i), xx, yy, 264, 136, 12);
            c.fade(xx, yy + 52, 264, 84, 12, 0x00141415, 0xe8141415, true);
            c.box(xx, yy, 264, 136, 12, 0, sel ? ac : mix(edge, edgeHi, hv), sel ? 1.6f : 1.f);
            if (videoBridge.hasVideo && videoBridge.hasVideo(i)) {
                c.box(xx + 216, yy + 10, 38, 20, 4, 0xcc0f0f10, edge);
                c.mono(L"MP4", xx + 216, yy + 10, 38, 20, 10, fg, 1);
            }
            if (sel) c.circle(xx + 18, yy + 114, 3.f, ac);
            c.tx(tit[i], xx + (sel ? 28.f : 14.f), yy + 102, 188, 24, 14, fg, 1);
            c.mono(fmt(L"%02d", i + 1), xx + 220, yy + 104, 30, 20, 11.5f, sel ? fg : dim, 2);
        }
    }
    {
        StaggerScope sg(c, 2);
        sectionLabel(c, float(CX), 592, L"Рабочий стол");

        // Asymmetric rhythm: 1 wide widgets status card (404px) + 2 compact toggle cards (196px each)
        c.hit(A_TAB + 2, float(CX), 620, 404, 72);
        float wHv = c.hoverT(A_TAB + 2);
        c.box(float(CX), 620, 404, 72, 12, mix(panel, 0xff1e1e21, wHv), mix(edge, edgeHi, wHv));
        c.box(float(CX + 16), 640, 32, 32, 8, surfRaised, edge);
        c.ic(0xe80a, float(CX + 32), 656, 16, mix(muted, fg, wHv));
        int enabledCount = 0;
        for (int f = p.widgets; f; f >>= 1) enabledCount += f & 1;
        c.tx(L"Виджеты", float(CX + 60), 634, 140, 22, 14, fg, 1);
        c.mono(fmt(L"%d / %d активно", enabledCount, COUNT), float(CX + 60), 658, 140, 18, 12, dim);
        // Compact 10-dot status strip representing the 10 widgets
        for (int wi = 0; wi < COUNT; wi++) {
            bool on = (p.widgets & (1 << wi)) != 0;
            c.circle(float(CX + 246 + wi * 12), 656, 3.f, on ? ac : 0xff2c2c30);
        }
        c.ic(0xe76c, float(CX + 382), 656, 13, mix(dim, fg, wHv));

        // Compact Dock toggle card (196px)
        float dx = float(CX + 420);
        c.hit(A_DOCK, dx, 620, 196, 72);
        float dHv = c.hoverT(A_DOCK);
        c.box(dx, 620, 196, 72, 12, mix(panel, 0xff1e1e21, dHv), mix(edge, edgeHi, dHv));
        c.ic(0xe8a9, dx + 24, 656, 16, p.dock ? fg : dim);
        c.tx(L"Док", dx + 42, 634, 88, 22, 14, fg, 1);
        c.mono(fmt(L"%d ярл.", int(pins.size())), dx + 42, 658, 88, 18, 11.5f, dim);
        c.toggle(A_DOCK, dx + 142, 645, p.dock != 0);

        // Compact Island toggle card (196px)
        float ix = float(CX + 628);
        c.hit(A_ISLAND, ix, 620, 196, 72);
        float iHv = c.hoverT(A_ISLAND);
        c.box(ix, 620, 196, 72, 12, mix(panel, 0xff1e1e21, iHv), mix(edge, edgeHi, iHv));
        c.ic(0xe8d6, ix + 24, 656, 16, p.island ? fg : dim);
        c.tx(L"Остров", ix + 42, 634, 88, 22, 14, fg, 1);
        c.tx(p.top ? L"Поверх окон" : L"На столе", ix + 42, 658, 92, 18, 11.5f, dim);
        c.toggle(A_ISLAND, ix + 142, 645, p.island != 0);
    }
}

void wallPage(C &c) {
    {
        StaggerScope sg(c, 0);
        c.box(float(CX), 84, float(CW), 268, 12, bgSidebar);
        float wfx = choice == 1 ? .74f : choice == 2 ? .52f : .50f;
        float wfy = choice == 1 ? .34f : choice == 2 ? .42f : .44f;
        c.img(livePreview(choice), float(CX), 84, float(CW), 268, 12, wfx, wfy);
        auto st = c.g.Save();
        GraphicsPath path;
        roundPath(path, float(CX), 84, float(CW), 268, 12);
        c.g.SetClip(&path, CombineModeIntersect);
        ambient(c, p.effect, float(CX), 84, float(CW), 268, phase(), !p.audio);
        c.fade(float(CX), 256, float(CW), 96, 0, 0x00141415, 0xeb141415, true);
        c.g.Restore(st);
        c.box(float(CX), 84, float(CW), 268, 12, 0, edgeHi);

        c.btn(A_STEP_BACK, float(CX + 16), 198, 36, 36, L"", 0xe76b, 2);
        c.btn(A_STEP, float(CX + CW - 52), 198, 36, 36, L"", 0xe76c, 2);

        // Clean bottom bar inside preview
        bool isLive = videoBridge.hasVideo && videoBridge.hasVideo(choice);
        bool converting = videoBridge.isConverting && videoBridge.isConverting();
        wstring statusSub = converting ? (videoBridge.convertStatus ? videoBridge.convertStatus() : L"Конвертация видео…")
                            : p.wpePass ? L"Режим Wallpaper Engine активен"
                            : isLive    ? (choice == 3 && isGifFile(p.custom) ? L"Живая анимация GIF" : L"Живое видео")
                                        : L"Статичная сцена";
        c.tx(themeName(choice), float(CX + 20), 298, 280, 22, 15, fg, 1);
        c.mono(statusSub, float(CX + 20), 322, 300, 16, 11.5f, converting || p.wpePass ? positive : muted);

        c.btn(A_APPLY, float(CX + CW - 384), 298, 168, 38, L"На рабочий стол", 0xe73e, 1);
        c.btn(A_IMPORT, float(CX + CW - 204), 298, 140, 38, L"Видео / обои", 0xe838, 2);
        c.btn(A_FULL, float(CX + CW - 52), 298, 36, 38, L"", 0xe740, 2);
    }
    {
        StaggerScope sg(c, 1);
        sectionLabel(c, float(CX), 370, L"Эффект поверх обоев");
        c.tx(L"Анимация", float(CX + CW - 128), 368, 76, 24, 13, muted, 0, 2);
        c.toggle(A_PAUSE, float(CX + CW - 38), 369, !paused);

        int xx = CX;
        int widthsFx[] = {132, 112, 88, 96, 108, 116, 124}; // sum = 776 + 6*8 = 824 exact!
        for (int j = 0; j < 7; j++) {
            c.btn(A_EFFECT + j, float(xx), 400, float(widthsFx[j]), 36, modes[j], 0, j == p.effect ? 4 : 0);
            xx += widthsFx[j] + 8;
        }
    }
    {
        StaggerScope sg(c, 2);
        c.box(float(CX), 448, float(CW), 96, 12, panel, edge);
        slider(c, A_SPEED, float(CX + 24), 464, 240, L"Скорость", p.speed);
        slider(c, A_BRIGHT, float(CX + 292), 464, 240, L"Яркость", p.intensity);
        slider(c, A_DETAIL, float(CX + 560), 464, 240, L"Детализация", p.detail);
    }
    {
        StaggerScope sg(c, 3);
        row(c, A_WALL, CX, 556, 500, L"Фон Teto Desk",
            p.wpePass ? L"Скрыт — активен пропуск Wallpaper Engine" : L"Отключите, чтобы сохранить обои Windows",
            p.wall != 0 && !p.wpePass, 0xe91b, 62);
        c.box(float(CX + 516), 556, 308, 62, 12, panel, edge);
        c.tx(L"Акцент", float(CX + 536), 556, 96, 62, 14, fg, 1);
        for (int j = 0; j < 4; j++) {
            float sx = float(CX + 656 + j * 40);
            c.hit(A_COLOR + j, sx - 16, 571, 32, 32);
            float hv = c.hoverT(A_COLOR + j);
            if (j == p.accent || hv > 0.05f)
                c.circle(sx, 587, 14.f, 0, j == p.accent ? fg : op(fg, int(110 * hv)), 1.5f);
            c.circle(sx, 587, 10.f, accents[j]);
        }

        // Wallpaper Engine pass-through & Workshop import strip (Win10 + Win11)
        bool wpeRun = isWallpaperEngineRunning();
        row(c, A_WPE_PASS, CX, 630, 500, L"Wallpaper Engine / Внешние обои",
            wpeRun ? L"Wallpaper Engine обнаружен — виджеты и док Teto сверху"
                   : L"Пропускать внешние живые обои под виджеты и док Teto",
            p.wpePass != 0, 0xe7f4, 62);
        c.box(float(CX + 516), 630, 308, 62, 12, panel, edge);
        c.btn(A_WPE_IMPORT, float(CX + 528), 643, 284, 36, L"Папка Wallpaper Engine…", 0xe838, 0);
    }
}

void widgetsPage(C &c) {
    const wchar_t *info[] = {L"Аналоговый или цифровой циферблат", L"Обложка и управление треком",
                             L"Реакция на системный звук",          L"Загрузка ЦП и памяти",
                             L"Нажмите, чтобы указать город",       L"Местное время, Токио и UTC",
                             L"Месяц с текущей датой",              L"Интерактивный снежный шар",
                             L"Таймер фокуса на рабочем столе",     L"Список дел с отметками"};
    {
        StaggerScope sg(c, 0);
        c.tx(L"Перетаскивание мышью на столе, масштаб через Ctrl + колесо", float(CX), 80, 620, 36, 13, muted);
        c.btn(A_SNAP, float(CX + CW - 180), 80, 180, 36, L"Сбросить позиции", 0xe72c, 0);
    }
    {
        StaggerScope sg(c, 1);
        for (int i = 0; i < COUNT; i++) {
            int xx = CX + (i % 2) * 420, yy = 132 + (i / 2) * 80;
            row(c, A_WIDGET + i, xx, yy, 404, names[i], i == WEATHER && !p.city.empty() ? p.city : info[i],
                (p.widgets & (1 << i)) != 0, wgIcons[i], 68);
            if (i == WEATHER || i == CLOCK || i == FOCUS)
                c.hit(i == WEATHER ? A_CITY : i == CLOCK ? A_STYLE : A_FOCUS_LEN, float(xx), float(yy), 336, 68);
        }
    }
    {
        StaggerScope sg(c, 2);
        c.box(float(CX), 544, float(CW), 108, 12, panel, edge);
        slider(c, A_OPACITY, float(CX + 24), 566, 260, L"Непрозрачность", p.opacity);
        c.btn(A_STYLE, float(CX + 320), 578, 168, 40, p.analog ? L"Аналоговые" : L"Цифровые", 0xe917, 0);
        c.btn(A_CITY, float(CX + 500), 578, 148, 40, p.city.empty() ? L"Город" : p.city, 0xe707, 0);
        c.btn(A_FOCUS_LEN, float(CX + 660), 578, 140, 40, num(p.focus) + L" мин", 0xe916, 0);
    }
}

void dockPage(C &c) {
    {
        StaggerScope sg(c, 0);
        row(c, A_DOCK, CX, 76, 404, L"Док", L"Ярлыки и открытые приложения", p.dock != 0, 0xe8a9, 60);
        row(c, A_ISLAND, CX + 420, 76, 404, L"Остров", L"Музыка, обои, фокус и задачи", p.island != 0, 0xe8d6,
            60);
    }
    {
        StaggerScope sg(c, 1);
        c.box(float(CX), 148, float(CW), 164, 12, panel, edge);
        c.tx(L"Ярлыки дока", float(CX + 20), 160, 140, 26, 15, fg, 1);
        c.mono(fmt(L"%d / 12", int(pins.size())), float(CX + 136), 160, 72, 26, 12, dim);
        c.btn(A_DOCK_TOP, float(CX + CW - 304), 158, 152, 32, L"Док поверх окон", 0xe718, p.dockTop ? 4 : 0);
        c.btn(A_ADD, float(CX + CW - 144), 158, 124, 32, L"Добавить", 0xe710, 1);

        if (pins.empty()) c.tx(L"Перетащите сюда ярлык или файл", float(CX + 20), 204, 480, 52, 13.5f, dim);
        for (int i = 0; i < (int)pins.size(); i++) {
            float xx = float(CX + 20 + 66 * i);
            c.hit(A_UNPIN + i, xx, 202, 58, 56);
            float hv = c.hoverT(A_UNPIN + i);
            c.box(xx, 202, 58, 56, 8, mix(surfRaised, surfRaisedHi, hv), mix(edge, edgeHi, hv));
            if (pins[i].icon && pins[i].icon->img)
                c.img(pins[i].icon->img.get(), xx + 12, 213, 34, 34);
            else
                c.ic(0xe8a5, xx + 29, 230, 18, muted);
            if (hv > 0.1f) {
                if (c.b && c.b->down >= A_UNPIN && c.b->down < A_UNPIN + 12 && c.b->down != i + A_UNPIN) {
                    c.box(xx, 202, 58, 56, 8, op(ac, 36), ac, 1.5f);
                } else {
                    c.circle(xx + 48, 212, 8.5f, op(bgSidebar, int(230 * hv)), op(edgeHi, int(255 * hv)));
                    c.ic(0xe711, xx + 48, 212, 9, op(fg, int(255 * hv)));
                }
            }
        }
        auto hot = c.b ? c.b->hot : -1;
        c.tx(hot >= A_UNPIN && hot < A_UNPIN + int(pins.size())
                 ? pins[hot - A_UNPIN].name + L" — перетащите для сортировки или нажмите, чтобы убрать"
                 : L"Перетащите значок для сортировки, щелчок убирает ярлык из дока",
             float(CX + 20), 274, float(CW - 40), 24, 12.5f, dim);
    }
    {
        StaggerScope sg(c, 2);
        row(c, A_HIDETASKBAR, CX, 324, 404, L"Скрывать панель задач Windows",
            L"Окна на всю высоту экрана, возврат при выходе", p.hideTaskbar != 0, 0xe738, 60);
        row(c, A_AUTOHIDE, CX + 420, 324, 404, L"Скрывать док", L"Появляется у нижней границы экрана",
            p.autohide != 0, 0xe70d, 60);
        row(c, A_PIXEL, CX, 396, 404, L"Точечные значки", L"При наведении виден оригинал", p.pixel != 0, 0xe80a,
            60);
        row(c, A_ZOOM, CX + 420, 396, 404, L"Увеличение значков", L"Плавный масштаб при наведении", p.zoom != 0,
            0xe8a3, 60);
        row(c, A_HOVER, CX, 468, 404, L"Открывать при наведении", L"Остров раскрывается под курсором",
            p.hover != 0, 0xe7c9, 60);
        row(c, A_OVER, CX + 420, 468, 404, L"Поверх окон", L"Только остров, кроме полного экрана", p.top != 0,
            0xe718, 60);
        row(c, A_BAR, CX, 540, 404, L"Верхняя панель", L"Активное окно, громкость и дата", p.bar != 0,
            0xe770, 60);
        row(c, A_OSD, CX + 420, 540, 404, L"Уведомления в острове",
            L"Громкость, раскладка, копирование и фокус", p.osd != 0, 0xea8f, 60);
        row(c, A_ZEN, CX, 612, CW, L"Режим дзен",
            zenHotkey ? L"Скрыть виджеты и верхнюю панель до повторного нажатия  ·  Win+Alt+Z"
                      : L"Скрыть виджеты и верхнюю панель до повторного нажатия",
            zenMode, 0xe708, 60);
    }
}

void musicPage(C &c) {
    {
        StaggerScope sg(c, 0);
        c.box(float(CX), 84, float(CW), 172, 12, bgSidebar, edgeHi);
        visual(c, p.mode, float(CX + 8), 92, float(CW - 16), 156, phase(), !p.audio);

        c.mono(fmt(L"%02d / 11", p.mode + 1), float(CX + 20), 100, 96, 18, 11.5f, ac);
        c.tx(scene[p.mode], float(CX + 20), 120, 280, 28, 20, fg, 2);

        // Quiet audio source status badge
        bool liveAudio = p.audio && sound.cap;
        c.box(float(CX + 20), 212, 148, 28, 6, 0xd8141415, edge);
        c.circle(float(CX + 34), 226, 3.f, paused ? dim : liveAudio ? positive : !p.audio ? ac : muted);
        c.tx(p.audio ? L"Звук Windows" : L"Демосигнал", float(CX + 46), 212, 114, 28, 12, fg, 1);

        // Right tool controls
        c.btn(A_FULL, float(CX + CW - 52), 100, 36, 36, L"", 0xe740, 2);
        c.btn(A_SCREENSHOT, float(CX + CW - 52), 144, 36, 36, L"", 0xe722, 2);
        c.btn(A_PAUSE, float(CX + CW - 52), 204, 36, 36, L"", paused ? 0xe768 : 0xe769, 2);
    }
    {
        StaggerScope sg(c, 1);
        for (int i = 0; i < 11; i++) {
            float xx = float(CX + (i % 4) * 208), yy = float(268 + (i / 4) * 44);
            c.btn(A_MODE + i, xx, yy, 200, 36, scene[i], 0, i == p.mode ? 4 : 0);
        }
        c.btn(A_MUSIC_WALL, float(CX + 3 * 208), 356, 200, 36, L"Сделать обоями", 0xe91b, 1);
    }
    {
        StaggerScope sg(c, 2);
        c.box(CX, 404, CW, 64, 12, panel, edge);
        slider(c, A_GAIN, CX + 20, 412, 324, L"Чувствительность", p.gain);
        c.line(CX + 380, 416, CX + 380, 456, edge);
        c.tx(L"Системный звук", CX + 408, 416, 320, 20, 14, fg, 1);
        c.tx(L"Локальный захват WASAPI без записи", CX + 408, 436, 320, 20, 12, dim);
        c.toggle(A_AUDIO, CX + CW - 56, 424, p.audio != 0);

        c.box(CX, 480, CW, 72, 12, panel, edge);
        album(c, CX + 16, 492, 48, 8);
        c.tx(currentTitle(), CX + 80, 492, 308, 24, 15, fg, 1);
        c.tx(currentBy(), CX + 80, 516, 308, 20, 13, muted);
        c.btn(A_LYRICS, CX + 394, 498, 84, 36, L"Lyrics", 0xed1e, p.lyrics ? 4 : 0);
        likeButton(c, CX + 498, 516);
        transport(c, CX + CW - 148, 516, 52, true);
    }
    {
        StaggerScope sg(c, 3);
        auto &lib = music::ui;
        auto &list = lib.index.recent;
        c.box(CX, 564, CW, 132, 12, panel, edge);
        c.ic(0xeb52, CX + 28, 588, 15, accents[0]);
        c.tx(L"Избранное", CX + 48, 576, 92, 24, 15, fg, 1);
        c.mono(num(int(list.size())), CX + 144, 576, 124, 24, 13, muted);
        if (list.empty()) {
            c.tx(L"Нажмите сердце, чтобы сохранить трек", CX + 20, 608, 340, 24, 13, muted);
            c.tx(L"ПКМ по шкале плеера ставит закладку", CX + 20, 636, 340, 20, 12, dim);
        }
        for (int i = 0; i < min(3, int(list.size())); ++i) {
            auto &t = lib.index.favorites.at(list[i]).track;
            c.tx(t.title, CX + 20, 604 + 24 * i, 192, 24, 13, fg);
            c.tx(t.artist.empty() ? t.sourceAumid : t.artist, CX + 224, 604 + 24 * i, 136, 24, 12, muted, 0, 2);
        }
        c.line(CX + 380, 580, CX + 380, 680, edge);
        c.tx(lib.configured ? L"Локально + Spotify API" : L"Только локальный список",
             CX + 404, 576, 240, 24, 14, fg, 1);
        bool error = lib.saveError || lib.marksError;
        wstring detail = error ? L"Ошибка записи · изменения в памяти" : lib.status;
        if (detail.empty()) detail = !lib.ready ? L"Загрузка списка" : lib.configured
                                         ? L"Проверка трека при каждом лайке" : L"Синхронизация со Spotify отключена";
        c.tx(detail, CX + 404, 604, 396, 20, 12, error ? negative : muted);
        c.btn(A_SPOTIFY, CX + 652, 576, 152, 32,
              lib.busy ? L"Сохранение" : lib.configured ? L"Отключить Spotify" : L"Подключить Spotify");
        c.btn(A_OPEN_FAVORITES, CX + 404, 640, 212, 36, L"Открыть favorites.tsv", 0xe8e5);
        c.btn(A_EXPORT_PLAYLIST, CX + 628, 640, 176, 36, L"Экспорт .m3u", 0xe74e);
    }
}

void bootPage(C &c) {
    {
        StaggerScope sg(c, 0);
        for (int i = 0; i < 2; i++) {
            float xx = float(CX + i * 420);
            c.img(preview(i ? 2 : 1), xx, 84, 404, 196, 12);
            c.fade(xx, 116, 404, 164, 12, 0x00141415, 0xf2141415, true);
            c.box(xx, 84, 404, 196, 12, 0, edgeHi);
            c.tx(i ? L"До скорого" : L"С возвращением", xx + 20, 180, 364, 32, 22, fg, 2);
            c.tx(i ? L"Заставка перед перезапуском" : L"Заставка после входа в систему", xx + 20, 212, 364, 18,
                 12.5f, muted);
            c.btn(i ? A_REBOOT_PREVIEW : A_WELCOME, xx + 20, 236, 144, 32, L"Посмотреть", 0xe768, 2);
        }
    }
    {
        StaggerScope sg(c, 1);
        row(c, A_AUTO, CX, 296, 404, L"Автозапуск", L"При входе в учётную запись Windows", autoStart, 0xe7e8, 68);
        row(c, A_SPLASH, CX + 420, 296, 404, L"Приветствие", L"Показывать экран после входа", p.splash != 0,
            0xe945, 68);
    }
    {
        StaggerScope sg(c, 2);
        // Lock screen card with clean wallpaper preview thumbnail
        c.box(float(CX), 380, float(CW), 88, 12, panel, edge);
        c.img(preview(choice), float(CX + 16), 396, 84, 56, 8);
        c.box(float(CX + 16), 396, 84, 56, 8, 0, edgeHi);
        c.tx(L"Экран блокировки", float(CX + 116), 400, 340, 24, 15, fg, 1);
        c.tx(themeName(choice), float(CX + 116), 426, 340, 20, 13, muted);
        c.btn(A_LOCK, float(CX + CW - 336), 405, 148, 38, L"Установить", 0xe72e, 1);
        c.btn(A_LOCK_SETTINGS, float(CX + CW - 176), 405, 160, 38, L"В Windows", 0xe8a7, 0);

        // Restart card
        c.box(float(CX), 484, float(CW), 88, 12, panel, edge);
        c.box(float(CX + 16), 504, 48, 48, 8, surfRaised, edge);
        c.ic(0xe777, float(CX + 40), 528, 18, muted);
        c.tx(L"Перезапуск компьютера", float(CX + 80), 504, 440, 24, 15, fg, 1);
        c.tx(L"Обратный отсчёт 10 секунд, Esc отменяет действие", float(CX + 80), 530, 440, 20, 13, muted);
        c.btn(A_REBOOT, float(CX + CW - 216), 509, 200, 38, L"Перезагрузить ПК", 0xe777, 3);

        c.tx(L"Приветствие появляется после входа, прощание — перед перезапуском из Teto Desk. Системный логотип "
             L"Windows остаётся стандартным.",
             float(CX), 592, float(CW), 32, 12.5f, dim);
    }
}

void drawTelemetryChart(C &c, float x, float y, float w, float h) {
    c.box(x, y, w, h, 12, panel, edge);
    int cpuVal = motion.numsInit ? int(lroundf(motion.dispCpu)) : load.cpu;
    int memVal = motion.numsInit ? int(lroundf(motion.dispMem)) : load.mem;

    c.tx(L"Нагрузка системы", x + 20, y + 16, 200, 22, 14, fg, 1);
    c.circle(x + w - 188, y + 27, 3.5f, ac);
    c.mono(fmt(L"ЦП %d%%", cpuVal), x + w - 178, y + 17, 74, 20, 12, fg);
    c.circle(x + w - 96, y + 27, 3.5f, dim);
    c.mono(fmt(L"ОЗУ %d%%", memVal), x + w - 86, y + 17, 74, 20, 12, muted);

    float gx = x + 48, gy = y + 54, gw = w - 68, gh = h - 78;
    // Muted horizontal grid + tabular Y-axis labels
    const int gridVals[] = {100, 50, 0};
    for (int i = 0; i < 3; i++) {
        float ly = gy + gh * (i * 0.5f);
        c.line(gx, ly, gx + gw, ly, 0x0effffff, 1.f);
        c.mono(num(gridVals[i]) + L"%", x + 12, ly - 8, 30, 16, 10, dim, 2);
    }

    constexpr int N = MotionEngine::HIST_N;
    PointF cpuPts[N], memPts[N];
    for (int i = 0; i < N; i++) {
        float px = gx + gw * (float(i) / float(N - 1));
        float cv = clamp(motion.histInit ? motion.cpuHist[i] : float(load.cpu), 0.f, 100.f);
        float mv = clamp(motion.histInit ? motion.memHist[i] : float(load.mem), 0.f, 100.f);
        cpuPts[i] = PointF(px, gy + gh * (1.f - cv * 0.01f));
        memPts[i] = PointF(px, gy + gh * (1.f - mv * 0.01f));
    }

    // RAM series (quiet secondary neutral line)
    {
        GraphicsPath memArea;
        memArea.AddLines(memPts, N);
        memArea.AddLine(memPts[N - 1], PointF(gx + gw, gy + gh));
        memArea.AddLine(PointF(gx + gw, gy + gh), PointF(gx, gy + gh));
        memArea.CloseFigure();
        SolidBrush fillBr(Color(c.ca(0x09ffffff)));
        c.g.FillPath(&fillBr, &memArea);
        Pen memPen(Color(c.ca(0xff6b6b73)), 1.4f);
        memPen.SetLineJoin(LineJoinRound);
        c.g.DrawCurve(&memPen, memPts, N, 0.3f);
    }

    // CPU series (single accent crimson curve + subtle vertical gradient area)
    {
        GraphicsPath cpuArea;
        cpuArea.AddLines(cpuPts, N);
        cpuArea.AddLine(cpuPts[N - 1], PointF(gx + gw, gy + gh));
        cpuArea.AddLine(PointF(gx + gw, gy + gh), PointF(gx, gy + gh));
        cpuArea.CloseFigure();
        LinearGradientBrush areaBr(RectF(gx, gy, gw, gh), Color(c.ca(op(ac, 44))), Color(c.ca(op(ac, 0))),
                                   LinearGradientModeVertical);
        c.g.FillPath(&areaBr, &cpuArea);
        Pen cpuPen(Color(c.ca(ac)), 2.f);
        cpuPen.SetLineJoin(LineJoinRound);
        c.g.DrawCurve(&cpuPen, cpuPts, N, 0.3f);
        // Crisp live endpoint dot
        c.circle(cpuPts[N - 1].X, cpuPts[N - 1].Y, 3.5f, ac, bgSidebar, 1.5f);
    }

    c.mono(L"60 с", gx, gy + gh + 6, 48, 14, 10, dim);
    c.mono(L"Сейчас", gx + gw - 52, gy + gh + 6, 52, 14, 10, dim, 2);
}

void systemPage(C &c) {
    {
        StaggerScope sg(c, 0);
        // Asymmetric 2/3 real-time telemetry chart + 1/3 process stat card
        drawTelemetryChart(c, float(CX), 84, 544, 208);

        float sx = float(CX + 560);
        c.box(sx, 84, 264, 208, 12, panel, edge);
        c.tetoMark(sx + 20, 102, 18, ac);
        c.tx(L"Teto Desk", sx + 46, 100, 120, 22, 14, fg, 1);
        c.mono(APP_VERSION, sx + 192, 102, 52, 18, 11.5f, dim, 2);

        float appMb = motion.numsInit ? motion.dispOurs : load.ours;
        float privMb = motion.numsInit ? motion.dispPriv : load.priv;
        c.tx(L"Рабочий набор", sx + 20, 136, 160, 18, 12, dim);
        c.mono(fmt(L"%.1f МБ", appMb), sx + 20, 156, 224, 34, 28, fg);
        c.line(sx + 20, 204, sx + 244, 204, edge);

        c.tx(L"Выделено", sx + 20, 214, 110, 18, 12, dim);
        c.mono(fmt(L"%.1f МБ", privMb), sx + 130, 214, 114, 18, 12, muted, 2);
        c.tx(L"Память ПК", sx + 20, 238, 110, 18, 12, dim);
        c.mono(fmt(L"%.1f ГБ", load.total), sx + 130, 238, 114, 18, 12, muted, 2);
        c.tx(L"Кадры", sx + 20, 262, 110, 18, 12, dim);
        c.mono(num(p.fps) + L" к/с", sx + 130, 262, 114, 18, 12, fg, 2);
    }
    {
        StaggerScope sg(c, 1);
        row(c, A_ECO, CX, 308, 404, L"Экономия ресурсов",
            L"Пауза эффектов при перекрытии стола", p.eco != 0, 0xe945, 68);
        row(c, A_FOCUS_AUTOPAUSE, CX + 420, 308, 404, L"Фокус без потерь",
            L"Автопауза при блокировке, сне и простое", p.focusAutoPause != 0, 0xe916, 68);

        c.box(float(CX), 392, float(CW), 64, 12, panel, edge);
        c.tx(L"Частота кадров", float(CX + 20), 392, 180, 64, 14, fg, 1);
        c.btn(A_FPS, float(CX + 260), 406, 120, 36, num(p.fps) + L" к/с", 0, 0);
        c.line(float(CX + 412), 406, float(CX + 412), 442, edge);
        c.tx(L"Масштаб виджетов", float(CX + 436), 392, 196, 64, 14, fg, 1);
        c.btn(A_SCALE, float(CX + CW - 140), 406, 120, 36, num(p.scale) + L"%", 0, 0);
    }
    {
        StaggerScope sg(c, 2);
        bool wpeRun = isWallpaperEngineRunning();
        c.box(float(CX), 472, float(CW), 76, 12, panel, edge);
        c.tx(L"Wallpaper Engine", float(CX + 20), 486, 340, 22, 14, fg, 1);
        c.tx(p.wpePass ? (wpeRun ? L"Запущен · режим пропуска активен" : L"Режим внешних обоев активен")
             : wpeRun  ? L"Запущен — включите пропуск или поставьте на паузу"
                       : L"Процесс не обнаружен",
             float(CX + 20), 512, 356, 20, 12.5f, p.wpePass ? positive : dim);
        if (!wpePath.empty()) {
            c.btn(A_WPE_PASS, float(CX + CW - 436), 492, 148, 36, L"Пропуск обоев", 0xe7f4, p.wpePass ? 4 : 0);
            c.btn(A_WE_PAUSE, float(CX + CW - 278), 492, 122, 36, L"Пауза", 0xe769, 0);
            c.btn(A_WE_PLAY, float(CX + CW - 146), 492, 130, 36, L"Продолжить", 0xe768, 0);
        } else {
            c.btn(A_WPE_PASS, float(CX + CW - 216), 492, 200, 36,
                  p.wpePass ? L"Пропуск включён" : L"Режим внешних обоев", 0xe7f4, p.wpePass ? 4 : 0);
        }

        // Signature keycap shortcuts strip + Update controls
        float kx = float(CX);
        kx += c.keycap(kx, 568, hotkey ? L"Win+Alt+T" : L"Трей") + 6;
        c.tx(L"Студия", kx, 566, 54, 24, 12, dim);
        kx += 76;
        kx += c.keycap(kx, 568, zenHotkey ? L"Win+Alt+Z" : L"Трей") + 6;
        c.tx(L"Режим дзен", kx, 566, 104, 24, 12, dim);

        updater::Stage upSt;
        wstring upVer;
        {
            std::lock_guard<std::mutex> g(updater::engine.lock);
            upSt = updater::engine.stage;
            upVer = updater::engine.latest.version;
        }
        c.btn(A_UPDATE_AUTO, float(CX + CW - 404), 562, 188, 34,
              p.updateCheck ? L"Обновления: Вкл" : L"Обновления: Выкл", 0xe777, p.updateCheck ? 4 : 0);
        if (upSt == updater::Stage::Downloading) {
            uint64_t dn = updater::engine.dlDone.load(), tt = updater::engine.dlTotal.load();
            int pct = tt > 0 ? int(roundf(clamp(float(double(dn) / double(tt)), 0.f, 1.f) * 100.f)) : 0;
            c.btn(A_UPDATE_NOW, float(CX + CW - 208), 562, 208, 34, fmt(L"Скачивание %d%%…", pct), 0xe896, 1);
        } else if (upSt == updater::Stage::Available && !upVer.empty()) {
            c.btn(A_UPDATE_NOW, float(CX + CW - 208), 562, 208, 34, L"Обновить до v" + upVer, 0xe896, 1);
        } else if (upSt == updater::Stage::Checking) {
            c.btn(A_UPDATE_CHECK, float(CX + CW - 208), 562, 208, 34, L"Проверка…", 0xe777, 0);
        } else {
            c.btn(A_UPDATE_CHECK, float(CX + CW - 208), 562, 208, 34, L"Проверить обновления", 0xe896, 0);
        }

        // Footer actions
        c.btn(A_RESET, float(CX), 616, 196, 40, L"Сбросить настройки", 0xe72c, 0);
        c.btn(A_STARTLINK, float(CX + 208), 616, 228, 40,
              linked ? L"Убрать из меню «Пуск»" : L"Добавить в меню «Пуск»", 0xe8a9, 0);
        c.btn(A_EXIT, float(CX + CW - 208), 616, 208, 40, L"Выйти из Teto Desk", 0xe7e8, 3);
    }
}

void studioDraw(C &c) {
    c.scope = STUDIO;
    if (testing && !IsWindowVisible(mainWnd)) {
        motion.instant = true;
        if (motion.lastPage != page) motion.snapPage(page);
    }
    side(c);

    // Top bar (y = 0..60) with hairline bottom border
    c.line(float(SB_W), float(TOP_H), float(DW), float(TOP_H), edge);
    c.tx(pages[page], float(CX), 10, 420, 40, 20, fg, 2);

    // Desktop master power control (r=8 control radius, never giant pill)
    float enX = float(CX + CW - 248);
    c.hit(A_ENABLE, enX, 12, 160, 36);
    float enHv = c.hoverT(A_ENABLE);
    c.box(enX, 12, 160, 36, 8, mix(panel, surfRaised, enHv), mix(edge, edgeHi, enHv));
    if (p.desk) c.hairlineTop(enX, 12, 160, 8, 0x16ffffff);
    c.circle(enX + 18, 30, 3.5f, p.desk ? ac : dim);
    c.tx(p.desk ? L"Стол включён" : L"Включить стол", enX + 30, 12, 122, 36, 13, p.desk ? fg : muted, 1);

    miniBtn(c, A_HIDE, float(CX + CW - 58), 30, 0xe921, false, 13);
    miniBtn(c, A_TO_TRAY, float(CX + CW - 18), 30, 0xe8bb, false, 14);

    switch (page) {
    case 0:
        studio(c);
        break;
    case 1:
        wallPage(c);
        break;
    case 2:
        widgetsPage(c);
        break;
    case 3:
        dockPage(c);
        break;
    case 4:
        musicPage(c);
        break;
    case 5:
        bootPage(c);
        break;
    case 6:
        systemPage(c);
        break;
    }

    // Smooth sliding + fading toast notification sized cleanly to measured text
    float tA = motion.instant ? (now() < toastEnd ? 1.f : 0.f) : motion.toastT;
    if (tA > 0.01f && !toastText.empty()) {
        float prevA = c.alpha;
        c.alpha = tA;
        float textW = c.measureW(toastText, 13.f, FONT_UI_MED);
        float tw = clamp(ceilf(textW) + 46.f, 112.f, 740.f);
        float txp = float(CX + CW / 2) - tw * 0.5f;
        float typ = 668.f + (1.f - tA) * 14.f;
        c.box(txp, typ, tw, 36, 8, 0xf219191b, edgeHi);
        c.hairlineTop(txp, typ, tw, 8, specular);
        c.circle(txp + 16, typ + 18, 3.f, ac);
        c.tx(toastText, txp + 28, typ, tw - 40, 36, 13, fg, 1);
        c.alpha = prevA;
    }
}
