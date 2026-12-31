#pragma once
// Owned and painted on the UI thread. No modal loop or input hooks.
namespace desktopMenu {
constexpr int windowsCommand = -2;
constexpr wchar_t windowClass[] = L"TetoDesk.DesktopMenu.1";
constexpr int width = 324, pad = 9, row = 33, gap = 9;
struct Item {
    int id, top, height;
    wstring label;
    int state; // -1 command, 0/1 switch
    bool divider;
};
struct Model {
    vector<Item> items;
    int height=pad, source=-1;
    unsigned generation=0;

    void build(int k) {
        items.clear();
        source=k;
        generation=trackGeneration.load();
        height=pad;
        bool divide=false;
        auto sep=[&]{ divide=true; };
        auto entry=[&](int cmd, const wstring &s, int state=-1){
            if(divide) height+=gap;
            int h=cmd==A_OPEN?42:row;
            items.push_back({cmd,height,h,s,state,divide});
            height+=h;
            divide=false;
        };
        entry(A_OPEN, tr(L"TetoDesk", L"TetoDesk"));
        sep();
        entry(A_ENABLE,tr(L"Рабочий стол",L"Desktop"),deskOn());
        entry(A_RECOVER,tr(L"Восстановить док и панель Windows",L"Restore dock and Windows taskbar"));
        entry(A_SAFE,recovery::safe?tr(L"Вернуть мой стол",L"Restore my desktop"):tr(L"Безопасный режим",L"Safe mode"),recovery::safe);
        entry(A_PAUSE, paused ? tr(L"Возобновить эффекты", L"Resume effects") : tr(L"Пауза эффектов", L"Pause effects"));
        entry(A_ZEN, tr(L"Режим дзен", L"Zen mode"), zenMode);
        if (k == DOCK) {
            sep();
            entry(A_DOCK_TOP, tr(L"Док поверх окон", L"Keep dock on top"), p.dockTop != 0);
            entry(A_HIDETASKBAR, tr(L"Скрывать панель задач Windows", L"Hide Windows taskbar"), p.hideTaskbar != 0);
            entry(A_SHOW_DESKTOP, tr(L"Свернуть все окна", L"Minimize all windows"));
            entry(A_ADD, tr(L"Добавить ярлык…", L"Add shortcut…"));
        }
        if (k == ISLAND || k == MUSIC) {
            sep();
            if (song.hasTrackMeta && music::ui.ready)
                entry(A_LIKE, music::ui.index.liked(song) ? tr(L"Убрать из избранного", L"Remove from favorites") : tr(L"В избранное", L"Add to favorites"));
            entry(A_OPEN_FAVORITES, tr(L"Открыть favorites.tsv", L"Open favorites.tsv"));
            entry(A_EXPORT_PLAYLIST, tr(L"Экспорт .m3u", L"Export .m3u"));
        }
        if (k == ISLAND) {
            sep();
            entry(A_LYRICS, tr(L"Живые тексты песен", L"Live lyrics"), p.lyrics != 0);
            entry(A_OSD, tr(L"Уведомления в островке", L"System alerts in the island"), p.osd != 0);
            entry(A_OVER, tr(L"Поверх окон", L"Always on top"), p.top != 0);
        }
        if (k >= 0 && k < COUNT) {
            sep();
            if (k == CLOCK) entry(A_STYLE, tr(L"Сменить вид часов", L"Switch clock style"));
            if (k == WEATHER) entry(A_CITY, tr(L"Город…", L"Location…"));
            entry(A_WIDGET + k, tr(L"Скрыть виджет", L"Hide widget"));
        }
        sep();
        entry(A_TAB + 2, tr(L"Виджеты", L"Widgets"));
        entry(A_TAB + 4, tr(L"Музыка", L"Music"));
        entry(A_TAB + 5, tr(L"Вход и перезапуск", L"Login & restart"));
        entry(A_TAB + 6, tr(L"Настройки", L"Settings"));
        sep();
        if (k == WALL)
            entry(windowsCommand, tr(L"Меню Windows", L"Windows menu"));
        entry(A_EXIT, tr(L"Выйти из TetoDesk", L"Quit TetoDesk"));
        height+=pad;
    }
    int hit(int x, int y) const {
        if(x<pad || x>=width-pad) return -1;
        for(int i=0;i<int(items.size());++i)
            if(y>=items[i].top && y<items[i].top+items[i].height) return i;
        return -1;
    }
};

inline wchar_t glyph(int cmd) {
    switch(cmd) {
    case A_ENABLE: return 0xe7f4;
    case A_RECOVER: return 0xe777;
    case A_SAFE: return 0xe72e;
    case A_PAUSE: return paused?0xe768:0xe769;
    case A_ZEN: return 0xe708;
    case A_DOCK_TOP: case A_OVER: return 0xe718;
    case A_HIDETASKBAR: return 0xe737;
    case A_SHOW_DESKTOP: return 0xe73f;
    case A_ADD: return 0xe710;
    case A_LIKE: return 0xeb51;
    case A_OPEN_FAVORITES: return 0xe8da;
    case A_EXPORT_PLAYLIST: return 0xe74e;
    case A_LYRICS: return 0xed1e;
    case A_OSD: return 0xea8f;
    case A_CITY: return 0xe707;
    case A_STYLE: return 0xe917;
    case A_TAB+2: return 0xe80a;
    case A_TAB+4: return 0xe8d6;
    case A_TAB+5: return 0xe7e8;
    case A_TAB+6: return 0xe713;
    case A_EXIT: return 0xe8bb;
    default: return 0xed1a;
    }
}

struct Panel {
    HWND h=nullptr;
    Model model;
    Surface buffer;
    float scale=1;
    int x=0,y=0,view=0,scroll=0,hot=-1,down=-1;
    Ticks opened=0;
    bool tracking=false;
    void layout(POINT pt, RECT work, float dpi) {
        scale=min(dpi,float(work.right-work.left)/width);
        scale=max(.25f,scale);
        view=min(model.height,int((work.bottom-work.top)/scale));
        int w=int(ceilf(width*scale)), ht=int(ceilf(view*scale));
        x=clamp(int(pt.x),int(work.left),max(int(work.left),int(work.right)-w));
        y=clamp(int(pt.y),int(work.top),max(int(work.top),int(work.bottom)-ht));
        scroll=0;
        buffer.reset(w,ht);
    }
    void render() {
        if(!buffer.bitmap)return;
        C c(buffer.bitmap.get(),scale);
        const bool light=p.light;
        const U text=light?0xff202027:0xfff6f5f8;
        const U subtle=light?0xff585862:0xffb5b4be;
        const U edge=light?0x20000000:0x26ffffff;
        const U danger=light?0xffbe233e:0xffff788c;
        c.box(.7f,.7f,width-1.4f,view-1.4f,17,light?0xfffafafd:0xff18181e,edge);
        c.g.SetClip(RectF(1,5,width-2,float(view-10)),CombineModeIntersect);
        for(int i=0; i<int(model.items.size()); ++i){
            auto &a=model.items[i];
            float top=float(a.top-scroll),mid=top+a.height*.5f;
            if(top>view || top+a.height<0)continue;
            if(a.divider)c.line(18,top-5,width-18,top-5,edge);
            bool quit=a.id==A_EXIT,selected=hot==i;
            if(selected)c.box(pad,top,width-pad*2,a.height,9,op(quit?danger:ac,down==i?56:light?25:38));
            if(a.id==A_OPEN){
                c.tetoMark(16,mid-13,26,ac);
                c.tx(a.label,50,top,160,a.height,17,text,2);
                c.tx(tr(L"Студия",L"Studio"),width-124,top,78,a.height,13,subtle,1,2);
                c.ic(0xe8a7,width-30,mid,13,subtle);
                continue;
            }
            U icon=quit?danger:selected?ac:subtle;
            if (a.id==windowsCommand) {
                for (int j=0;j<4;++j)
                    c.box(22.5f+(j%2)*7.f,mid-6.5f+(j/2)*7.f,6,6,.45f,icon);
            } else c.ic(glyph(a.id),29,mid,15,icon);
            float end=a.state<0?width-18:width-61;
            c.tx(a.label,50,top,end-50,a.height,13.7f,quit?danger:text);
            if (a.id==windowsCommand)
                c.mono(tr(L"Shift + ПКМ",L"Shift + RMB"),width-139,top,119,a.height,11,subtle,2);
            if(a.state>=0){
                if(a.id==A_ZEN && zenHotkey)c.mono(L"Win + Alt + Z",width-184,top,117,a.height,11,subtle,2);
                c.box(width-50,mid-8,30,16,8,a.state?ac:light?0xffbbbbc4:0xff51515b);
                c.circle(width-(a.state?28:42),mid,5.7f,0xffffffff);
            }
        }
        if(view<model.height) {
            float track=view-28.f, thumb=track*view/model.height;
            c.box(width-6,14+scroll*track/model.height,2,thumb,1,subtle);
        }
    }
    void display(){
        if(!h || !buffer.dc)return;
        POINT to{x,y},from{};
        SIZE size{buffer.w,buffer.h};
        auto elapsed=now()-opened;
        BYTE alpha=elapsed>=100?255:BYTE(160+95*elapsed/100);
        BLENDFUNCTION blend{AC_SRC_OVER,0,alpha,AC_SRC_ALPHA};
        UpdateLayeredWindow(h,nullptr,&to,&size,buffer.dc,&from,0,&blend,ULW_ALPHA);
    }
    void paint(){ render();display(); }
    void hide(){
        if(!desktopMenuVisible)return;
        desktopMenuVisible=false;
        KillTimer(h,1);
        if(GetCapture()==h)ReleaseCapture();
        ShowWindow(h,SW_HIDE);
        buffer.reset();
        hot=down=-1;
        tracking=false;
    }
    void destroy(){
        hide();
        if(h)DestroyWindow(h);
        h=nullptr;
        buffer.reset();
    }
    POINT anchor{};
    HWND shellView=nullptr;
    void show(int k, const POINT *atPoint = nullptr) {
        if(closing || modal || dragging)return;
        hide();
        model.build(k);
        POINT pt{};
        if (atPoint) pt=*atPoint;
        else GetCursorPos(&pt);
        anchor=pt;
        shellView=k==WALL ? defView : nullptr;
        auto m=displays::info(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST));
        if(!m.h)m=displays::active;
        layout(pt,m.work,m.scale);
        if(!h)h=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,windowClass,L"TetoDesk",
                               WS_POPUP,x,y,buffer.w,buffer.h,nullptr,nullptr,inst,nullptr);
        if(!h||!buffer.bitmap){buffer.reset();return;}
        desktopMenuVisible=true;
        opened=now();
        paint();
        SetWindowPos(h,HWND_TOPMOST,x,y,buffer.w,buffer.h,SWP_SHOWWINDOW);
        SetForegroundWindow(h);
        if (!desktopMenuVisible) return;
        SetFocus(h);
        SetTimer(h,1,16,nullptr);
    }
    void activate(int i){
        if(!desktopMenuVisible || i<0 || i>=int(model.items.size()))return;
        int cmd=model.items[i].id,source=model.source;
        bool stale=cmd==A_LIKE && model.generation!=trackGeneration.load();
        if (cmd == windowsCommand) {
            HWND view = shellView;
            POINT pt = anchor;
            // Transfer foreground while this popup still owns it.
            if (view == defView && IsWindow(view)) SetForegroundWindow(GetAncestor(view, GA_ROOT));
            hide();
            deskClick::windowsMenu(view, pt);
        } else {
            hide();
            if (!stale) useAction(cmd, source);
        }
    }
    int at(LPARAM lp) const {
        int py=int(GET_Y_LPARAM(lp)/scale);
        return py<5||py>=view-5?-1:model.hit(int(GET_X_LPARAM(lp)/scale),py+scroll);
    }
    void select(int i){
        int n=int(model.items.size());
        hot=(i+n)%n;
        auto &a=model.items[hot];
        int lower=a.top+a.height+pad-view;
        scroll=clamp(scroll,min(lower,a.top-pad),a.top-pad);
        paint();
    }
};
inline Panel menu;

inline LRESULT CALLBACK proc(HWND h,UINT message,WPARAM wp,LPARAM lp) {
    auto &m=menu;
    if(!desktopMenuVisible)return DefWindowProcW(h,message,wp,lp);
    switch(message) {
    case WM_TIMER:
        if(wp==1){
            auto elapsed=now()-m.opened;
            m.display();
            if(elapsed>=100)KillTimer(h,1);
        }
        return 0;
    case WM_MOUSEMOVE:{
        if(!m.tracking){
            TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};
            m.tracking=TrackMouseEvent(&t)!=FALSE;
        }
        int hit=m.at(lp);
        if(m.hot!=hit){m.hot=hit;m.paint();}
        return 0;
    }
    case WM_MOUSELEAVE:
        m.tracking=false;m.hot=-1;m.paint();return 0;
    case WM_MOUSEWHEEL:
        m.scroll=clamp(m.scroll-GET_WHEEL_DELTA_WPARAM(wp)*row*3/WHEEL_DELTA,0,m.model.height-m.view);
        m.hot=m.down=-1;
        m.paint();return 0;
    case WM_LBUTTONDOWN:
        m.down=m.hot=m.at(lp);SetCapture(h);m.paint();return 0;
    case WM_LBUTTONUP:{
        int item=m.down;
        m.down=-1;
        if(GetCapture()==h)ReleaseCapture();
        if(item>=0 && item==m.at(lp))m.activate(item);
        else m.hide();
        return 0;
    }
    case WM_CAPTURECHANGED:
        m.down=-1;return 0;
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE)m.hide();
        else if(wp==VK_DOWN)m.select(m.hot+1);
        else if(wp==VK_UP)m.select(m.hot<0?-1:m.hot-1);
        else if(wp==VK_HOME)m.select(0);
        else if(wp==VK_END)m.select(-1);
        else if(wp==VK_RETURN||wp==VK_SPACE)m.activate(m.hot);
        return 0;
    case WM_RBUTTONUP: case WM_CANCELMODE: case WM_CLOSE: case WM_DPICHANGED:
        m.hide();return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE)m.hide();
        return 0;
    }
    return DefWindowProcW(h,message,wp,lp);
}
} // namespace desktopMenu
