#pragma once
#include "Widgets.hpp"
#include "WallpaperThumbs.hpp"

// Strict 4px / 8px Studio geometry:
// Sidebar: 0..240 | Top Bar: 0..60 | Content: x = 268, w = 824 (right margin 28)
constexpr int SB_W = 240;
constexpr int CX = 268;
constexpr int CW = 824;
constexpr int TOP_H = 60;

wstring themeName(int i) {
    return i < BUILTIN_BG ? tit[i] : (p.custom.empty() ? tr(L"Своя сцена", L"Custom scene") : baseName(p.custom));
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

void studioTools(C &c,float x,float y);
void side(C &c) {
    c.box(0, 0, float(SB_W), float(DH), 0, bgSidebar);
    c.line(float(SB_W), 0, float(SB_W), float(DH), edge);

    // Brand header: flat geometric Teto mark + wordmark + quiet mono 04 channel badge
    c.tetoMark(20, 18, 22, ac);
    c.tx(L"TetoDesk", 52, 14, 136, 30, 16, fg, 3, 0, L"Segoe UI");
    c.box(196, 19, 28, 20, 4, panel, edge);
    c.mono(L"04", 196, 19, 28, 20, 11, dim, 1);
    c.line(0, float(TOP_H), float(SB_W), float(TOP_H), edge);

    // Navigation section label
    c.tx(tr(L"Студия", L"Studio"), 20, 84, 180, 20, 12, dim);

    // Sliding active highlight bar (180ms ease-out gliding between tabs)
    float activeY = motion.instant ? MotionEngine::navYForTab(page) : motion.navY;
    c.fade(12, activeY, 216, 36, 8, 0xff262629, 0xff1e1e21, true);
    c.box(12, activeY, 216, 36, 8, 0, 0x1cffffff);
    c.hairlineTop(12, activeY, 216, 8, specular);

    wchar_t icons[] = {0xe80f, 0xe91b, 0xe80a, 0xe8a9, 0xe8d6, 0xe7e8, 0xe713};
    for (int i = 0; i < 7; i++) {
        if (i == 5) {
            c.line(16, 320, 224, 320, 0x0effffff);
            c.tx(tr(L"Система", L"System"), 20, 332, 180, 20, 12, dim);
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

    studioTools(c,20,501);
    c.btn(A_COMMANDS,12,538,216,34,tr(L"Поиск    Ctrl + K",L"Search    Ctrl + K"),0xe721);
    // Bottom compact live telemetry readout card
    c.box(12, 584, 216, 76, 12, panel, edge);
    c.tx(tr(L"Память", L"Memory"), 24, 596, 104, 18, 12, dim);
    c.circle(152, 605, 3, p.eco ? positive : dim);
    c.mono(p.eco ? tr(L"Эко", L"Eco") : num(displays::fps()) + tr(L" к/с", L" fps"), 160, 596, 56, 18, 11, muted, 2);
    float appMb = motion.numsInit ? motion.dispOurs : load.ours;
    int cpuVal = motion.numsInit ? int(lroundf(motion.dispCpu)) : load.cpu;
    c.mono(fmt(tr(L"%.1f МБ", L"%.1f MB"), appMb), 24, 620, 128, 28, 19, fg);
    c.mono(fmt(tr(L"ЦП %d%%", L"CPU %d%%"), cpuVal), 152, 624, 64, 22, 11.5f, muted, 2);

    // Exit row aligned to exact nav column
    c.hit(A_EXIT, 12, 672, 216, 36);
    float exitHv = c.hoverT(A_EXIT);
    if (exitHv > 0.01f) c.box(12, 672, 216, 36, 8, op(negative, int(24 * exitHv)));
    c.ic(0xe7e8, 30, 690, 16, mix(dim, negative, exitHv));
    c.tx(tr(L"Выйти", L"Quit"), 48, 672, 160, 36, 13.5f, mix(muted, negative, exitHv), 0);
}

// Resample only Studio artwork. Work in premultiplied BGRA, keeping two 8-bit
// fractional weights. Four independent 16-bit lanes fit in one 64-bit word.
namespace studioRaster {
struct Span { int a,b; unsigned t; };
inline Span sample(float p,int size) {
    p=clamp(p,0.f,float(size-1));
    int a=int(p);
    return {a,min(a+1,size-1),unsigned((p-a)*256.f+.5f)};
}
constexpr uint64_t lanes=0x00ff00ff00ff00ffULL;
inline uint64_t split(uint64_t c) { return (c|(c<<24))&lanes; }
inline U pack(uint64_t c) {return U(c|(c>>24));}
inline uint64_t blend(uint64_t a,uint64_t b,unsigned t){
    return ((a*(256-t)+b*t+0x0080008000800080ULL)>>8)&lanes;
}
inline vector<U> buffer;
inline vector<Span> mapX;
inline void release(){vector<U>().swap(buffer);vector<Span>().swap(mapX);}
template<int bandHeight=64>
inline bool draw(C &c,Bitmap &image,float x,float y,float w,float h,float r,float fx,float fy,float opacity){
    PointF pts[]={{x,y},{x+w,y+h}};
    if(c.g.TransformPoints(CoordinateSpaceDevice,CoordinateSpaceWorld,pts,2)!=Ok) return false;
    int left=int(lroundf(pts[0].X)),top=int(lroundf(pts[0].Y));
    int dw=int(lroundf(pts[1].X))-left,dh=int(lroundf(pts[1].Y))-top;
    int iw=int(image.GetWidth()),ih=int(image.GetHeight());
    if(iw<1||ih<1||dw<1||dh<1||LL(dw)*dh>8000000) return false;
    // Bound scratch to one band. Sampling stays in full-image coordinates.
    buffer.resize(size_t(dw)*min(dh,bandHeight));
    mapX.resize(dw);
    float step=min(float(iw)/dw,float(ih)/dh);
    float ox=(iw-step*dw)*fx-.5f,oy=(ih-step*dh)*fy-.5f;
    for(int col=0;col<dw;col++) mapX[col]=sample(ox+(col+.5f)*step,iw);
    BitmapData pixels{};
    Rect rect(0,0,iw,ih);
    if(image.LockBits(&rect,ImageLockModeRead,PixelFormat32bppPARGB,&pixels)!=Ok) return false;
    auto row=[&](int n){return reinterpret_cast<const U*>(static_cast<BYTE*>(pixels.Scan0)+ptrdiff_t(n)*pixels.Stride);};
    auto save=c.g.Save();
    c.g.ResetTransform();
    c.g.SetInterpolationMode(InterpolationModeNearestNeighbor); // one source pixel per device pixel
    GraphicsPath clip;
    if(r>0){roundPath(clip,float(left),float(top),float(dw),float(dh),r*c.scale); c.g.SetClip(&clip,CombineModeIntersect);}
    float a=clamp(opacity*c.alpha,0.f,1.f);
    ImageAttributes attr;
    if(a<.999f){
        ColorMatrix m={{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,a,0},{0,0,0,0,1}}};
        attr.SetColorMatrix(&m);
    }
    Status status=Ok;
    for(int base=0;base<dh && status==Ok;base+=bandHeight){
        int rows=min(bandHeight,dh-base);
        for(int j=base;j<base+rows;j++){
            Span v=sample(oy+(j+.5f)*step,ih);
            const U *a=row(v.a),*b=row(v.b);
            U *dst=buffer.data()+size_t(j-base)*dw;
            for(int i=0;i<dw;i++){
                const Span &u=mapX[i];
                uint64_t p0=blend(split(a[u.a]),split(a[u.b]),u.t);
                uint64_t p1=blend(split(b[u.a]),split(b[u.b]),u.t);
                dst[i]=pack(blend(p0,p1,v.t));
            }
        }
        Bitmap scaled(dw,rows,dw*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(buffer.data()));
        status=scaled.GetLastStatus();
        if(status==Ok)
            status=c.g.DrawImage(&scaled,Rect(left,top+base,dw,rows),0,0,dw,rows,UnitPixel,a<.999f?&attr:nullptr);
    }
    image.UnlockBits(&pixels);
    c.g.Restore(save);
    return status==Ok;
}
inline void photo(C &c,Bitmap *im,float x,float y,float w,float h,float r,float fx=.5f,float fy=.5f,float a=1.f) {
    if(!im||a*c.alpha<.004f)return;
    if(!draw(c,*im,x,y,w,h,r,fx,fy,a))c.img(im,x,y,w,h,r,fx,fy,a,true);
}
}

// Header actions are shared with the sidebar on detail pages.
void studioTools(C &c,float x,float y) {
    c.btn(A_SCREEN,x,y,104,32,displays::label(),0xe7f4);
    c.btn(A_LANG,x+112,y,46,32,english.load()?L"EN":L"RU");
    miniBtn(c,A_THEME,x+184,y+16,p.light?0xe708:0xe706,false,17);
}

void posterHeader(C &c) {
    c.box(0,0,DW,62,0,bgSidebar);
    c.tetoMark(26,20,22,ac);
    c.tx(L"TetoDesk",57,10,102,40,17,fg,3,0,L"Segoe UI");
    float x=166;
    for(int i=0;i<5;i++){
        float w=ceilf(c.measureW(pages[i],13.5f,FONT_UI_MED))+26;
        c.hit(A_TAB+i,x,6,w,49);
        float h=c.hoverT(A_TAB+i);
        c.tx(pages[i],x,7,w,46,13.5f,i?mix(muted,fg,h):fg,1,1);
        if(!i)c.box(x+13,58,w-26,3,1.5f,ac);
        x+=w;
    }
    miniBtn(c,A_COMMANDS,686,30,0xe721,false,16);
    studioTools(c,714,14);
    miniBtn(c,A_TAB+5,938,30,0xe7e8);
    miniBtn(c,A_TAB+6,977,30,0xe713);
    c.line(1009,20,1009,40,edgeHi);
    miniBtn(c,A_HIDE,1038,30,0xe921,false,13);
    miniBtn(c,A_TO_TRAY,1081,30,0xe8bb,false,14);
}

// A single, cached transparent 2x raster keeps the display lettering out of the frame loop.
void drawProtocolNumber(C &c) {
    if(!posterDigits){
        posterDigits=std::make_unique<Bitmap>(480,212,PixelFormat32bppPARGB);
        Graphics g(posterDigits.get());
        g.Clear(Color(0u));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        SolidBrush b(Color(0xffff3554));
        for(int y=3;y<106;y+=5) for(int x=3;x<240;x+=5){
            auto ellipse=[&](float a,float h){
                float u=(x-56.f)/a,v=(y-53.f)/h;
                return u*u+v*v<=1;
            };
            bool zero=ellipse(56.f,53.f)&&!ellipse(32.f,33.f);
            bool four=(x>=190&&x<=214)||(y>=64&&y<=82&&x>=117)||
                      (y<=67&&x>=181-y&&x<=211-y);
            if(zero||four)g.FillEllipse(&b,2*x-4,2*y-4,8,8);
        }
    }
    c.g.DrawImage(posterDigits.get(),RectF(51,233,240,106),0,0,480,212,UnitPixel);
}

void studioPlayer(C &c) {
    constexpr float x=851,y=361,w=232;
    c.box(x,y,w,132,17,0xe3121016,0x33ffffff);
    c.hairlineTop(x,y,w,17,0x1cffffff);
    album(c,x+15,y+14,44,9);
    c.hit(A_TAB+4,x+10,y+9,w-20,54);
    c.tx(currentTitle(),x+71,y+13,147,23,14.5f,fg,1);
    c.tx(currentBy(),x+71,y+36,147,20,12,0xffc7c4c9);
    if(c.b)c.b->mediaFrame=trackGeneration.load();
    if(song.canSeek && song.duration>0) c.hit(A_SEEK,x+12,y+65,w-24,16);
    c.box(x+16,y+71,w-32,3,1.5f,0x39ffffff);
    float length=(w-32)*clamp(fraction(),0.f,1.f);
    if(length>.1f)c.box(x+16,y+71,length,3,1.5f,ac);
    if(c.hot(A_SEEK))c.circle(x+16+length,y+72.5f,4,fg);
    minimalTransport(c,x+w*.5f,y+103,48,false);
}

void studioPoster(C &c) {
    c.day=false;
    c.box(0,62,DW,466,0,0xff100c10);
    auto photo=[&](int i,float alpha) {
        float offset=i==0?100.f:0.f;
        studioRaster::photo(c,livePreview(i),offset,62,DW-offset,466,0,i==1?.74f:.5f,i==1?.34f:.44f,alpha);
    };
    float fade=motion.heroCrossfade();
    if(fade<.995f && motion.heroFrom!=choice) photo(motion.heroFrom,1);
    photo(choice,fade);
    c.box(0,62,103,466,0,0xff100c10);
    c.fade(102,62,612,466,0,0xff100c10,0x00100c10);
    c.fade(0,390,DW,138,0,0x0009090c,0x9a09090c,true);
    bool active=wallRenderActive() && p.bg==choice && (choice!=CUSTOM_BG || wallLib::selectedOnDesk());
    int bars[]={7,14,20,10,16,8,12,6};
    for(int i=0;i<8;i++)c.box(53+4.f*i,146-bars[i]*.5f,2,float(bars[i]),1,ac);
    bool converting=videoBridge.isConverting&&videoBridge.isConverting();
    c.tx(converting?tr(L"Конвертация видео…",L"Converting video…"):
           active?tr(L"Активная сцена",L"Current scene"):tr(L"Предпросмотр",L"Preview"),95,131,300,30,14,fg,1);
    wstring first = choice == 0 ? tr(L"Протокол", L"Protocol")
                  : choice == 1 ? tr(L"Алый", L"Scarlet")
                  : choice == 2 ? tr(L"Ночной", L"Night")
                  : choice == 3 ? L"Machine"
                  : choice == 4 ? L"Teto"
                  : choice == 5 ? L"Muse"
                                : tr(L"Свои обои", L"Custom");
    c.tx(first,49,157,470,69,51,0xffffffff,2,0,L"Segoe UI Black");
    if(choice==0)drawProtocolNumber(c);
    else {
        wstring second = choice == 1 ? tr(L"горизонт", L"Horizon")
                       : choice == 2 ? tr(L"сигнал", L"Signal")
                       : choice == 3 ? L"Love"
                       : choice == 4 ? L"Thinking"
                       : choice == 5 ? L"Dash"
                                     : themeName(CUSTOM_BG);
        c.tx(second, 49, 224, 475, 102, choice == CUSTOM_BG ? 35.f : 69.f, 0xffff4563, 2, 0, L"Segoe UI Black");
    }
    c.hit(A_TAB+1,53,378,126,44);
    c.box(53,378,126,44,22,mix(0xfffafafa,0xffe6e5e9,c.hoverT(A_TAB+1)));
    c.ic(0xe9e9,79,400,16,ink);
    c.tx(tr(L"Эффекты",L"Effects"),93,378,80,44,14,ink,1);
    auto circleBtn=[&](int id,float x,wchar_t icon){
        c.hit(id,x-22,378,44,44);
        c.circle(x,400,22,mix(0xb01e1b21,0xff39343b,c.hoverT(id)),0x38ffffff);
        c.ic(icon,x,400,16,fg);
    };
    circleBtn(A_PAUSE,212,paused?0xe768:0xe769);
    circleBtn(A_FULL,266,0xe740);
    if(!active)c.btn(A_APPLY,302,379,145,42,tr(L"Применить",L"Apply"),0xe73e,1);
    if(choice==CUSTOM_BG && !p.custom.empty())
        c.btn(A_REMOVE_WALLPAPER,active?302.f:459.f,379,112,42,tr(L"Удалить",L"Remove"),0xe74d,3);
    miniBtn(c,A_STEP_BACK,66,475,0xe76b,false,13);
    int count=wallLib::total();
    float counterW=count<100?74.f:count<10000?106.f:174.f;
    miniBtn(c,A_STEP,100+counterW,475,0xe76c,false,13);
    c.mono(fmt(L"%02d / %02d",wallLib::current()+1,count),83,459,counterW,32,12,fg,1);
    studioPlayer(c);
    c.day=p.light;
}

void studio(C &c) {
    posterHeader(c);
    studioPoster(c);
    c.box(0,528,DW,DH-528,0,ink);
    c.line(0,528,DW,528,edge);
    c.tx(tr(L"Другие сцены",L"More scenes"),34,545,270,32,16,fg,1);
    c.hit(A_TAB+1,485,545,120,32);
    c.tx(tr(L"Все обои",L"All wallpapers"),485,545,99,32,13,mix(muted,fg,c.hoverT(A_TAB+1)),0,2);
    c.ic(0xe76c,597,562,11,muted);
    int total=wallLib::total(), current=wallLib::current();
    if(total>BUILTIN_BG) wallLib::thumbs.request(mainWnd,current+1-BUILTIN_BG,2);
    int showCards=min(2,total-1);
    float w=(572.f-float(showCards)*10.f)/float(showCards+1), x=34;
    for(int step=1;step<=showCards;step++){
        int i=(current+step)%total;
        int target=i<BUILTIN_BG ? A_SELECT+i : A_LIBRARY_ITEM+wallLib::perPage+step-1;
        c.day=false;
        c.hit(target,x,588,w,103);
        bool ready=false;
        Bitmap *img=i<BUILTIN_BG?preview(i):wallLib::thumbs.get(step-1,ready);
        if(!img) c.box(x,588,w,103,11,surfRaised);
        studioRaster::photo(c,img,x,588,w,103,11);
        c.fade(x,588,w,103,11,0x00000000,0xd809090c,true);
        c.box(x,588,w,103,11,0,mix(edge,ac,c.hoverT(target)),1.5f);
        c.tx(i<BUILTIN_BG?themeName(i):baseName(wallLib::files[i-BUILTIN_BG]),x+12,654,w-24,29,13,0xffffffff,1);
        c.day=p.light;
        x+=w+10;
    }
    c.hit(A_IMPORT,x,588,w,103);
    float h=c.hoverT(A_IMPORT);
    c.box(x,588,w,103,11,mix(surfRaised,surfRaisedHi,h),mix(edge,ac,h));
    c.ic(0xe710,x+w/2,613,18,fg);
    c.tx(tr(L"Свои обои",L"Add wallpaper"),x,629,w,23,13.5f,fg,1,1);
    c.tx(tr(L"Картинка или видео",L"Image or video"),x,652,w,21,11.5f,muted,0,1);
    c.tx(tr(L"Рабочий стол",L"Desktop"),637,545,240,32,16,fg,1);
    c.btn(A_RECOVER,770,545,132,32,tr(L"Вернуть док",L"Restore dock"),0xe72c);
    c.btn(A_SAFE,910,545,124,32,recovery::safe?tr(L"Вернуть стол",L"Resume"):tr(L"Безопасный",L"Safe mode"),0xe72e,recovery::safe?1:0);
    c.toggle(A_ENABLE,1048,551,deskOn());
    c.box(637,588,450,103,12,panel,edge);
    int enabled=0;
    for(int i=0;i<COUNT;i++)enabled+=(p.widgets>>i)&1;
    c.hit(A_TAB+2,637,588,157,103);
    c.ic(0xe80a,661,639,18,mix(muted,fg,c.hoverT(A_TAB+2)));
    c.tx(pages[2],681,613,92,25,14,fg,1);
    c.tx(fmt(tr(L"%d из %d",L"%d of %d"),enabled,COUNT),681,638,84,24,12.5f,muted);
    c.ic(0xe76c,777,639,12,muted);
    c.line(795,616,795,663,edgeHi);
    c.line(931,616,931,663,edgeHi);
    c.ic(0xe8a9,816,639,15,muted);
    c.tx(tr(L"Док",L"Dock"),831,623,43,32,13.5f,fg,1);
    c.toggle(A_DOCK,878,628,p.dock!=0);
    c.ic(0xe8a7,952,639,15,muted);
    c.tx(tr(L"Остров",L"Island"),967,623,60,32,13.5f,fg,1);
    c.toggle(A_ISLAND,1032,628,p.island!=0);
}

void libraryPanel(C &c) {
    using namespace wallLib;
    StaggerScope sg(c,1);
    const int count=wallLib::size();
    if(!count) {
        c.box(CX,370,CW,320,12,panel,edge);
        c.ic(0xe91b,CX+CW/2,450,34,ac);
        c.tx(tr(L"Добавьте свои обои",L"Add your wallpapers"),CX,482,CW,36,21,fg,1,1);
        c.tx(tr(L"Перетащите сюда изображения, видео и GIF или выберите несколько файлов.",
                L"Drop images, videos and GIFs here or select multiple files."),
             CX,525,CW,28,14,muted,0,1);
        c.btn(A_IMPORT,CX+CW/2-102,574,204,42,tr(L"Выбрать файлы",L"Choose files"),0xe710,1);
        return;
    }
    thumbs.request(mainWnd,first);
    int number=first/perPage+1, pages=(count-1)/perPage+1;
    c.tx(tr(L"Мои обои",L"My wallpapers"),CX,361,160,40,17,fg,1);
    c.tx(fmt(tr(L"%d–%d из %d",L"%d–%d of %d"),first+1,min(first+perPage,count),count),
         CX+158,363,240,36,13,muted);
    c.btn(A_COMMANDS,CX+438,365,172,32,tr(L"Поиск   Ctrl + K", L"Search   Ctrl + K"),0xe721);
    if(pages>1) {
        float right=CX+CW;
        if(number>1)c.btn(A_LIBRARY_BACK,right-196,365,34,32,L"",0xe76b);
        else c.ic(0xe76b,right-179,381,15,dim);
        c.mono(fmt(L"%d / %d",number,pages),right-159,363,122,36,13,fg,1);
        if(number<pages)c.btn(A_LIBRARY_NEXT,right-34,365,34,32,L"",0xe76c);
        else c.ic(0xe76c,right-17,381,15,dim);
    }
    constexpr float w=197,h=134;
    const int selected=choice==CUSTOM_BG?wallLib::find(p.custom):-1;
    const int active=wallRenderActive() && p.bg==CUSTOM_BG?wallLib::find(pathFor(desktopSlot())):-1;
    for(int k=0;k<perPage && first+k<count;++k) {
        int pos=first+k, id=A_LIBRARY_ITEM+k;
        const auto &file=wallLib::files[pos];
        float x=CX+209.f*(k%4), y=409+146.f*(k/4);
        bool ready=false;
        Bitmap *im=thumbs.get(k,ready);
        bool sel=pos==selected, used=pos==active;
        c.hit(id,x,y,w,h);
        float hover=c.hoverT(id);
        bool light=c.day;
        c.day=false;
        c.box(x,y,w,h,11,0xff232129);
        if(im)studioRaster::photo(c,im,x,y,w,h,11);
        else {
            c.ic(ready?0xe7ba:0xeb9f,x+w/2,y+49,22,muted);
            c.tx(ready?tr(L"Нет превью",L"No preview"):tr(L"Загрузка…",L"Loading…"),
                 x+5,y+62,w-10,23,12,muted,0,1);
        }
        c.fade(x,y,w,h,11,0x00000000,0xe708080b,true);
        if(used) {
            c.box(x+9,y+9,107,24,7,0xdd101016);
            c.circle(x+21,y+21,3,ac);
            c.tx(tr(L"На столе",L"On desktop"),x+31,y+9,82,24,12,fg,1);
        } else if (isVideoFile(file)) {
            c.box(x+9,y+9,30,24,7,0xbc101016);
            c.ic(0xe768,x+24,y+21,12,fg);
        }
        if(sel) {
            c.circle(x+w-22,y+21,12,ac);
            c.ic(0xe73e,x+w-22,y+21,12,0xffffffff);
        }
        c.tx(PathFindFileNameW(file.c_str()),x+12,y+h-36,w-24,28,13,0xffffffff,1);
        c.box(x,y,w,h,11,0,sel?ac:mix(0x28ffffff,0xdbffffff,hover),sel?2:1);
        c.day=light;
    }
}

void wallPage(C &c) {
    {
        const bool gallery=wallLib::visible;
        c.btn(A_LIBRARY,CX+374,12,184,36,
              gallery?tr(L"К эффектам",L"Show effects"):
                  wallLib::size()?fmt(tr(L"Мои обои  ·  %d",L"My wallpapers  ·  %d"),wallLib::size()):
                  wstring(tr(L"Мои обои",L"My wallpapers")),
              gallery?0xe9e9:0xe80a);
    }
    {
        StaggerScope sg(c, 0);
        c.day=false;
        c.box(float(CX), 84, float(CW), 204, 12, bgSidebar);
        float wfx = choice == 1 ? .74f : choice == 2 ? .52f : .50f;
        float wfy = choice == 1 ? .34f : choice == 2 ? .42f : .44f;
        auto *frame = livePreview(choice);
        studioRaster::photo(c,frame, float(CX), 84, float(CW), 204, 12, wfx, wfy);
        auto st = c.g.Save();
        GraphicsPath path;
        roundPath(path, float(CX), 84, float(CW), 204, 12);
        c.g.SetClip(&path, CombineModeIntersect);
        ambient(c, p.effect, float(CX), 84, float(CW), 204, phase(), !p.audio);
        c.fade(float(CX), 192, float(CW), 96, 0, 0x00141415, 0xeb141415, true);
        c.g.Restore(st);
        c.box(float(CX), 84, float(CW), 204, 12, 0, edgeHi);

        c.btn(A_STEP_BACK, float(CX + 16), 166, 36, 36, L"", 0xe76b, 2);
        c.btn(A_STEP, float(CX + CW - 52), 166, 36, 36, L"", 0xe76c, 2);

        // Clean bottom bar inside preview
        bool isLive = videoBridge.hasVideo && videoBridge.hasVideo(choice);
        bool converting = videoBridge.isConverting && videoBridge.isConverting();
        wstring statusSub = converting ? (videoBridge.convertStatus ? videoBridge.convertStatus() : tr(L"Конвертация видео…", L"Converting video…"))
                            : (choice == CUSTOM_BG && !frame) ? tr(L"Предпросмотр недоступен", L"Preview unavailable")
                            : p.wpePass ? tr(L"Режим Wallpaper Engine активен", L"Wallpaper Engine active")
                            : isLive    ? (choice == CUSTOM_BG && isGifFile(p.custom) ? tr(L"Живая анимация GIF", L"Animated GIF") : tr(L"Живое видео", L"Live video"))
                                        : tr(L"Статичная сцена", L"Still image");
        c.tx(themeName(choice), float(CX + 20), 234, 280, 22, 15, fg, 1);
        c.mono(statusSub, float(CX + 20), 258, 300, 16, 11.5f, converting || p.wpePass ? positive : muted);

        if (choice == CUSTOM_BG && !p.custom.empty())
            c.btn(A_REMOVE_WALLPAPER, float(CX + CW - 508), 234, 112, 38, tr(L"Удалить", L"Remove"), 0xe74d, 3);
        c.btn(A_APPLY, float(CX + CW - 384), 234, 168, 38, tr(L"На рабочий стол", L"Apply"), 0xe73e, 1);
        c.btn(A_IMPORT, float(CX + CW - 204), 234, 140, 38, tr(L"Добавить", L"Add files"), 0xe710, 2);
        c.btn(A_FULL, float(CX + CW - 52), 234, 36, 38, L"", 0xe740, 2);

        // Keep the imported scene reachable even if the original file was moved.
        const int cards = p.custom.empty() ? BUILTIN_BG : BG_SLOTS;
        const float cardW = (float(CW) - (cards - 1) * 8.f) / cards;
        for (int j = 0; j < cards; ++j) {
            float sx = float(CX) + j * (cardW + 8.f);
            c.hit(A_SELECT + j, sx, 296, cardW, 56);
            float hv = c.hoverT(A_SELECT + j);
            studioRaster::photo(c, preview(j), sx, 296, cardW, 56, 8);
            c.fade(sx, 296, cardW, 56, 8, 0x00000000, 0xd809090c, true);
            bool sel = (choice == j);
            c.box(sx, 296, cardW, 56, 8, 0, sel ? ac : mix(edge, edgeHi, hv), sel ? 1.8f : 1.f);
            c.tx(j == CUSTOM_BG ? tr(L"Мои обои", L"My wallpapers") : tit[j], sx + 8, 326, cardW - 16, 22, 11.5f,
                 sel ? 0xffffffff : 0xd8ededed, sel ? 1 : 0);
        }
        c.day=p.light;
    }
    if(wallLib::visible){libraryPanel(c);return;}
    {
        StaggerScope sg(c, 1);
        sectionLabel(c, float(CX), 370, tr(L"Эффект поверх обоев", L"Wallpaper effect"));
        c.tx(tr(L"Анимация", L"Animation"), float(CX + CW - 128), 368, 76, 24, 13, muted, 0, 2);
        c.toggle(A_OVERLAYS, float(CX + CW - 38), 369, p.overlays!=0);

        if (p.effect == 5) {
            int m = clamp(p.mode, 0, MUSIC_SCENES - 1);
            wstring label = wstring(scene[m]) + L" · " + num(p.musicLayout[m].sizePct) + L"%";
            c.btn(A_MUSIC_EDIT, float(CX + 322), 362, 232, 30, label, 0xe9e9, 0);
        }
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
        slider(c, A_SPEED, float(CX + 24), 464, 240, tr(L"Скорость", L"Speed"), p.speed);
        slider(c, A_BRIGHT, float(CX + 292), 464, 240, tr(L"Яркость", L"Brightness"), p.intensity);
        slider(c, A_DETAIL, float(CX + 560), 464, 240, tr(L"Детализация", L"Detail"), p.detail);
    }
    {
        StaggerScope sg(c, 3);
        row(c, A_WALL, CX, 556, 500, tr(L"Фон Teto Desk", L"TetoDesk wallpaper"),
            p.wpePass ? tr(L"Скрыт — активен пропуск Wallpaper Engine", L"Hidden for Wallpaper Engine") : tr(L"Отключите, чтобы сохранить обои Windows", L"Turn off to keep your Windows wallpaper"),
            p.wall != 0 && !p.wpePass, 0xe91b, 62);
        c.box(float(CX + 516), 556, 308, 62, 12, panel, edge);
        c.tx(tr(L"Акцент", L"Accent"), float(CX + 536), 556, 96, 62, 14, fg, 1);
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
        row(c, A_WPE_PASS, CX, 630, 500, tr(L"Wallpaper Engine / Внешние обои", L"Wallpaper Engine / External"),
            wpeRun ? tr(L"Wallpaper Engine обнаружен — виджеты и док Teto сверху", L"Wallpaper Engine detected. Keep TetoDesk on top.")
                   : tr(L"Пропускать внешние живые обои под виджеты и док Teto", L"Keep your widgets and dock over external wallpapers"),
            p.wpePass != 0, 0xe7f4, 62);
        c.box(float(CX + 516), 630, 308, 62, 12, panel, edge);
        c.btn(A_WPE_IMPORT, float(CX + 528), 643, 284, 36, tr(L"Папка Wallpaper Engine…", L"Wallpaper Engine folder…"), 0xe838, 0);
    }
}

void widgetsPage(C &c) {
    const wchar_t *info[] = {tr(L"Аналоговый или цифровой циферблат", L"Analog or digital face"), tr(L"Обложка и управление треком", L"Artwork and playback controls"),
                             tr(L"Реакция на системный звук", L"Reacts to system audio"),          tr(L"Загрузка ЦП и памяти", L"CPU and memory use"),
                             tr(L"Нажмите, чтобы указать город", L"Click to set your city"),       tr(L"Местное время, Токио и UTC", L"Local time, Tokyo and UTC"),
                             tr(L"Нажмите на дату для заметки", L"Click a date to add a note"),              tr(L"Интерактивный снежный шар", L"Interactive snow globe"),
                             tr(L"Таймер фокуса на рабочем столе", L"Desktop focus timer"),     tr(L"Список дел с отметками", L"To-do list with checkboxes")};
    {
        StaggerScope sg(c, 0);
        c.tx(tr(L"Alt — без сетки",L"Alt bypasses snapping"),CX,77,260,21,12.5f,muted);
        c.tx(tr(L"Ctrl + колесо — масштаб",L"Ctrl + scroll resizes"),CX,96,260,21,12.5f,muted);
        c.tx(tr(L"Магнитная сетка",L"Snap to grid"),CX+274,80,132,36,13,fg,1);
        c.toggle(A_GRID,CX+406,88,p.magnet!=0);
        c.btn(A_ALIGN_WIDGETS,CX+478,80,154,36,tr(L"Выровнять",L"Align edges"),0xe80a,0);
        c.btn(A_SNAP, float(CX + CW - 180), 80, 180, 36, tr(L"Сбросить позиции", L"Reset positions"), 0xe72c, 0);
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
        slider(c, A_OPACITY, float(CX + 24), 566, 260, tr(L"Непрозрачность", L"Opacity"), p.opacity);
        c.btn(A_STYLE, float(CX + 320), 578, 168, 40, p.analog ? tr(L"Аналоговые", L"Analog") : tr(L"Цифровые", L"Digital"), 0xe917, 0);
        c.btn(A_CITY, float(CX + 500), 578, 148, 40, p.city.empty() ? tr(L"Город", L"City") : p.city, 0xe707, 0);
        c.btn(A_FOCUS_LEN, float(CX + 660), 578, 140, 40, num(p.focus) + tr(L" мин", L" min"), 0xe916, 0);
    }
}

void dockPage(C &c) {
    {
        StaggerScope sg(c, 0);
        row(c, A_DOCK, CX, 76, 404, tr(L"Док", L"Dock"), tr(L"Ярлыки и открытые приложения", L"Shortcuts and running apps"), p.dock != 0, 0xe8a9, 58);
        row(c, A_ISLAND, CX + 420, 76, 404, tr(L"Остров", L"Island"), tr(L"Музыка, обои, фокус и задачи", L"Music, wallpapers, focus and tasks"), p.island != 0, 0xe8d6,
            58);
    }
    {
        StaggerScope sg(c, 1);
        c.box(float(CX), 144, float(CW), 152, 12, panel, edge);
        c.tx(tr(L"Ярлыки дока", L"Dock shortcuts"), float(CX + 20), 154, 140, 26, 15, fg, 1);
        c.mono(fmt(L"%d / 12", int(pins.size())), float(CX + 136), 154, 72, 26, 12, dim);
        c.btn(A_DOCK_TOP, float(CX + CW - 304), 152, 152, 30, tr(L"Док поверх окон", L"Dock on top"), 0xe718, dockAbove() ? 4 : 0);
        c.btn(A_ADD, float(CX + CW - 144), 152, 124, 30, tr(L"Добавить", L"Add"), 0xe710, 1);

        if (pins.empty()) c.tx(tr(L"Перетащите сюда ярлык или файл", L"Drop a file or shortcut here"), float(CX + 20), 196, 480, 52, 13.5f, dim);
        for (int i = 0; i < (int)pins.size(); i++) {
            float xx = float(CX + 20 + 66 * i);
            c.hit(A_UNPIN + i, xx, 194, 58, 56);
            float hv = c.hoverT(A_UNPIN + i);
            c.box(xx, 194, 58, 56, 8, mix(surfRaised, surfRaisedHi, hv), mix(edge, edgeHi, hv));
            if (pins[i].icon && pins[i].icon->img)
                c.img(pins[i].icon->img.get(), xx + 12, 205, 34, 34);
            else
                c.ic(0xe8a5, xx + 29, 222, 18, muted);
            if (hv > 0.1f) {
                if (c.b && c.b->down >= A_UNPIN && c.b->down < A_UNPIN + 12 && c.b->down != i + A_UNPIN) {
                    c.box(xx, 194, 58, 56, 8, op(ac, 36), ac, 1.5f);
                } else {
                    c.circle(xx + 48, 204, 8.5f, op(bgSidebar, int(230 * hv)), op(edgeHi, int(255 * hv)));
                    c.ic(0xe711, xx + 48, 204, 9, op(fg, int(255 * hv)));
                }
            }
        }
        auto hot = c.b ? c.b->hot : -1;
        c.tx(hot >= A_UNPIN && hot < A_UNPIN + int(pins.size())
                 ? pins[hot - A_UNPIN].name + tr(L" — перетащите для сортировки или нажмите, чтобы убрать", L" — drag to reorder or click to remove")
                 : tr(L"Перетащите значок для сортировки, щелчок убирает ярлык из дока", L"Drag to reorder, click to unpin"),
             float(CX + 20), 262, float(CW - 40), 24, 12.f, dim);

        // Resizable Dock control bar (70%..150% slider + quick presets)
        const int dsz = clamp(p.size[DOCK], 70, 150);
        c.box(float(CX), 306, float(CW), 58, 12, panel, edge);
        c.tx(tr(L"Размер дока", L"Dock size"), float(CX + 20), 313, 180, 20, 13.f, fg, 1);
        c.mono(num(dsz) + L"%", float(CX + 380), 313, 64, 20, 12.f, fg, 2);
        {
            float sx = float(CX + 20), sy = 338.f, sw0 = 424.f;
            float norm = clamp(float(dsz - 70) / 80.f, 0.f, 1.f);
            c.hit(A_DOCK_SIZE, sx - 6.f, sy - 8.f, sw0 + 12.f, 22.f);
            float shv = c.hoverT(A_DOCK_SIZE);
            c.box(sx, sy + 1.f, sw0, 4.f, 2.f, edgeHi);
            if (norm > 0.002f) c.box(sx, sy + 1.f, sw0 * norm, 4.f, 2.f, ac);
            float kx = sx + sw0 * norm;
            if (shv > 0.02f) c.circle(kx, sy + 3.f, 10.f, op(ac, int(44 * shv)));
            c.circle(kx, sy + 3.f, 6.f + shv * 1.2f, 0xffffffff, ac, 1.5f);
        }
        c.btn(A_DOCK_SIZE_85, float(CX + 464), 320, 62, 30, L"85%", 0, dsz == 85 ? 4 : 0);
        c.btn(A_DOCK_SIZE_100, float(CX + 532), 320, 66, 30, L"100%", 0, dsz == 100 ? 4 : 0);
        c.btn(A_DOCK_SIZE_120, float(CX + 604), 320, 66, 30, L"120%", 0, dsz == 120 ? 4 : 0);
        c.tx(tr(L"Также Ctrl + колесо", L"Also Ctrl + wheel"), float(CX + 680), 320, 128, 30, 11.5f, dim, 0, 2);
    }
    {
        StaggerScope sg(c, 2);
        row(c, A_HIDETASKBAR, CX, 374, 404, tr(L"Скрывать панель задач Windows", L"Hide Windows taskbar"),
            tr(L"Окна на всю высоту экрана, возврат при выходе", L"Use full display height. Restored on exit."), replaceBar() != 0, 0xe738, 54);
        row(c, A_AUTOHIDE, CX + 420, 374, 404, tr(L"Скрывать док", L"Auto-hide dock"), tr(L"Появляется у нижней границы экрана", L"Move to the bottom edge to reveal"),
            dockAuto() != 0, 0xe70d, 54);
        row(c, A_PIXEL, CX, 436, 404, tr(L"Точечные значки", L"Dot matrix icons"), tr(L"При наведении виден оригинал", L"Hover to show the original icon"), p.pixel != 0, 0xe80a,
            54);
        row(c, A_ZOOM, CX + 420, 436, 404, tr(L"Увеличение значков", L"Icon magnification"), tr(L"Плавный масштаб при наведении", L"Smooth scaling on hover"), p.zoom != 0,
            0xe8a3, 54);
        row(c, A_HOVER, CX, 498, 404, tr(L"Открывать при наведении", L"Expand on hover"), tr(L"Остров раскрывается под курсором", L"Expand island under the pointer"),
            p.hover != 0, 0xe7c9, 54);
        row(c, A_OVER, CX + 420, 498, 404, tr(L"Поверх окон", L"Always on top"), tr(L"Только остров, кроме полного экрана", L"Island only, except in fullscreen"), p.top != 0,
            0xe718, 54);
        row(c, A_BAR, CX, 560, 404, tr(L"Верхняя панель", L"Top bar"), tr(L"Активное окно, громкость и дата", L"Active window, volume and date"), p.bar != 0,
            0xe770, 54);
        row(c, A_OSD, CX + 420, 560, 404, tr(L"Уведомления в острове", L"Island alerts"),
            tr(L"Громкость, раскладка, копирование и фокус", L"Volume, layout, clipboard and focus"), p.osd != 0, 0xea8f, 54);
        row(c,A_ZEN,CX,622,404,tr(L"Режим дзен",L"Zen mode"),
            zenHotkey ? L"Win + Alt + Z":tr(L"Скрыть виджеты и панели",L"Hide widgets and bars"),zenMode,0xe708,54);
        row(c,A_FLOAT,CX+420,622,404,tr(L"Плавающий остров",L"Floating island"),
            p.floating?tr(L"Остров с отступом от края",L"Gap above the island"):tr(L"Чёлка у верхнего края",L"Notch at the top edge"),p.floating!=0,0xe8a7,54);
    }
}

void musicEditorPage(C &c) {
    const int m = clamp(musicEditor.mode, 0, MUSIC_SCENES - 1);
    MusicPlacement d = musicEditor.draft;
    d.clampValues();
    const bool appliedOnDesk = deskOn() && wallRenderActive() && p.effect == 5 && p.mode == m;
    const bool pausedOrOff = paused || !p.overlays;

    // Header row: scene identity + applied status badge
    {
        StaggerScope sg(c, 0);
        c.mono(fmt(L"%02d / 11", m + 1), float(CX), 74, 62, 20, 12.f, ac);
        c.tx(scene[m], float(CX + 66), 70, 390, 28, 20.f, fg, 2);
        c.tx(tr(L"Настройка сцены поверх обоев", L"Desktop wallpaper overlay layout"), float(CX), 98, 420, 18, 12.5f, muted);

        wstring stText = appliedOnDesk ? tr(L"Активна на столе", L"Active on desktop")
                                       : tr(L"Только в макете", L"Mockup preview");
        float stW = max(140.f, ceilf(c.measureW(stText, 12.f, FONT_UI_MED)) + 34.f);
        float stX = float(CX + CW) - stW;
        c.box(stX, 78, stW, 28, 8, panel, edge);
        c.circle(stX + 14.f, 92.f, 3.5f, appliedOnDesk ? positive : muted);
        c.tx(stText, stX + 24.f, 78, stW - 30.f, 28, 12.f, fg, 1);
    }

    // Left column: aspect-accurate monitor mockup with live wallpaper + music overlay + draggable selection frame
    const float leftX = float(CX), leftY = 122.f, leftW = 492.f, leftH = 446.f;
    {
        StaggerScope sg(c, 0);
        c.box(leftX, leftY, leftW, leftH, 12, panel, edge);

        // Aspect-preserving monitor viewport with clean padding inside the left card
        const float padX = leftX + 16.f, padY = leftY + 16.f, padW = leftW - 32.f, padH = 368.f;
        float monW = float(max(1, sw)), monH = float(max(1, sh));
        auto mr = musicLayout::fitAspect(padX, padY, padW, padH, monW, monH);
        musicEditor.lastMockupRect = mr;

        bool prevDay = c.day;
        c.day = false;
        c.box(mr.x - 1.f, mr.y - 1.f, mr.w + 2.f, mr.h + 2.f, 8.f, 0xff0d0e13, 0x34ffffff, 1.f);
        auto stClip = c.g.Save();
        GraphicsPath clipPath;
        roundPath(clipPath, mr.x, mr.y, mr.w, mr.h, 7.f);
        c.g.SetClip(&clipPath, CombineModeIntersect);

        // Reuse already available desktop frame or poster — never opens a second video decoder!
        int slot = wallLib::desktopSlot();
        const bool isVideo = videoBridge.hasVideo && videoBridge.hasVideo(slot);
        Bitmap *bgFrame = isVideo ? (videoBridge.cachedFrame ? videoBridge.cachedFrame(slot) : nullptr)
                                  : preview(slot);
        if (bgFrame)
            studioRaster::photo(c, bgFrame, mr.x, mr.y, mr.w, mr.h, 0.f);
        else
            c.fade(mr.x, mr.y, mr.w, mr.h, 0.f, 0xff161820, 0xff0b0c10, true);

        // Render music scene preview at draft placement & opacity (0% leaves pure wallpaper)
        drawMusicOverlay(c, m, mr.x, mr.y, mr.w, mr.h, phase(), !p.audio, d, &musicEditor.scratch, true);

        // Selection frame & grab handle (always visible in editor, even at 0% opacity!)
        auto sr = musicLayout::computeRect(mr.x, mr.y, mr.w, mr.h, d);
        if (!d.isFullSize()) {
            // Subtle center guide lines when centered on either axis
            if (abs(d.posX - 5000) <= 60)
                c.line(mr.x + mr.w * 0.5f, mr.y + 4.f, mr.x + mr.w * 0.5f, mr.y + mr.h - 4.f, 0x2cffffff, 1.f);
            if (abs(d.posY - 5000) <= 60)
                c.line(mr.x + 4.f, mr.y + mr.h * 0.5f, mr.x + mr.w - 4.f, mr.y + mr.h * 0.5f, 0x2cffffff, 1.f);
        }

        // Crisp dark halo + accent frame so selection is readable on both dark & white wallpapers
        c.box(sr.x + 0.5f, sr.y + 0.5f, max(2.f, sr.w - 1.f), max(2.f, sr.h - 1.f), 5.f, 0, 0x88000000, 2.8f);
        c.box(sr.x + 0.5f, sr.y + 0.5f, max(2.f, sr.w - 1.f), max(2.f, sr.h - 1.f), 5.f, 0,
              musicEditor.mockupDragging ? 0xffffffff : op(ac, 235), 1.5f);

        // Corner L-brackets
        float tk = clamp(min(sr.w, sr.h) * 0.16f, 6.f, 14.f);
        float rx1 = sr.x + sr.w - 1.f, ry1 = sr.y + sr.h - 1.f;
        for (int corner = 0; corner < 4; ++corner) {
            float cx0 = (corner & 1) ? rx1 : sr.x + 1.f;
            float cy0 = (corner & 2) ? ry1 : sr.y + 1.f;
            float dx = (corner & 1) ? -tk : tk;
            float dy = (corner & 2) ? -tk : tk;
            c.line(cx0, cy0, cx0 + dx, cy0, 0xffffffff, 2.f);
            c.line(cx0, cy0, cx0, cy0 + dy, 0xffffffff, 2.f);
        }

        // Small center drag grip badge (visible at 0% opacity too!)
        float gcx = sr.x + sr.w * 0.5f, gcy = sr.y + sr.h * 0.5f;
        float pillW = d.opacityPct == 0 ? 78.f : 44.f, pillH = 22.f;
        float px = clamp(gcx - pillW * 0.5f, mr.x + 4.f, mr.x + mr.w - pillW - 4.f);
        float py = clamp(gcy - pillH * 0.5f, mr.y + 4.f, mr.y + mr.h - pillH - 4.f);
        c.box(px, py, pillW, pillH, 11.f, 0xcc101218, 0x58ffffff, 1.f);
        if (d.opacityPct == 0) {
            c.mono(L"0%", px, py, pillW, pillH, 11.f, 0xffffffff, 1);
        } else {
            c.ic(d.isFullSize() ? 0xe72e : 0xe7c2, px + pillW * 0.5f, py + pillH * 0.5f, 12.f, 0xffffffff);
        }

        c.g.Restore(stClip);
        c.day = prevDay;

        // Register mockup drag hit area
        c.hit(A_MUSIC_MOCKUP, mr.x, mr.y, mr.w, mr.h);

        // Contextual hint bar beneath mockup
        wstring hint = pausedOrOff
                           ? tr(L"Эффекты на паузе или выключены — на столе не видно, но макет можно настроить",
                                L"Effects are paused or off — hidden on desktop, mockup remains editable")
                           : d.isFullSize()
                                 ? tr(L"Уменьши размер, чтобы переместить", L"Reduce size to move")
                                 : d.opacityPct == 0
                                       ? tr(L"0% — сцена полностью скрыта на рабочем столе",
                                            L"0% — scene is fully hidden on the desktop")
                                       : tr(L"Перетащи рамку мышью или сдвинь стрелками (Shift — шаг 5%)",
                                            L"Drag the frame or nudge with arrow keys (Shift = 5% step)");
        c.tx(hint, leftX + 16.f, leftY + leftH - 44.f, leftW - 32.f, 34.f, 12.f,
             pausedOrOff || d.isFullSize() ? ac : muted, 0, 1);
    }

    // Right column: Size, Opacity, 3x3 Alignment grid, Center, Reset, Move on desktop
    const float rightX = float(CX + 504), rightY = 122.f, rightW = 320.f, rightH = 446.f;
    {
        StaggerScope sg(c, 1);
        c.box(rightX, rightY, rightW, rightH, 12, panel, edge);
        const float ix = rightX + 20.f, iw = rightW - 40.f;

        // Size slider (15..100%, normalized (sizePct - 15) / 85)
        c.tx(tr(L"Размер", L"Size"), ix, rightY + 18.f, iw - 54.f, 20.f, 13.5f, fg, 1);
        c.mono(num(d.sizePct) + L"%", ix + iw - 54.f, rightY + 18.f, 54.f, 20.f, 12.5f, muted, 2);
        seekbar(c, A_MUSIC_SIZE, ix, rightY + 52.f, iw, clamp((d.sizePct - 15.f) / 85.f, 0.f, 1.f));
        c.mono(L"15%", ix, rightY + 62.f, 60.f, 16.f, 10.5f, dim, 0);
        c.mono(L"100%", ix + iw - 60.f, rightY + 62.f, 60.f, 16.f, 10.5f, dim, 2);

        // Opacity slider (0..100%, true zero supported + clear endpoint labels)
        c.tx(tr(L"Непрозрачность", L"Opacity"), ix, rightY + 90.f, iw - 54.f, 20.f, 13.5f, fg, 1);
        c.mono(num(d.opacityPct) + L"%", ix + iw - 54.f, rightY + 90.f, 54.f, 20.f, 12.5f, muted, 2);
        seekbar(c, A_MUSIC_OPACITY, ix, rightY + 124.f, iw, clamp(d.opacityPct * 0.01f, 0.f, 1.f));
        c.tx(tr(L"0% Скрыто", L"0% Hidden"), ix, rightY + 134.f, 120.f, 16.f, 11.f, dim, 0);
        c.tx(tr(L"100% Ярко", L"100% Full"), ix + iw - 120.f, rightY + 134.f, 120.f, 16.f, 11.f, dim, 0, 2);

        c.line(ix, rightY + 162.f, ix + iw, rightY + 162.f, edge);

        // Position section + 3x3 alignment grid
        c.tx(tr(L"Положение", L"Position"), ix, rightY + 174.f, 120.f, 20.f, 13.5f, fg, 1);
        c.mono(fmt(L"X %d%% · Y %d%%", int(lroundf(d.posX / 100.f)), int(lroundf(d.posY / 100.f))),
               ix + 120.f, rightY + 174.f, iw - 120.f, 20.f, 11.5f, muted, 2);

        const int gridVals[3] = {0, 5000, 10000};
        const float cellW = 89.f, cellH = 30.f, cellGap = 6.5f;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) {
                int idx = row * 3 + col;
                int id = A_MUSIC_ALIGN + idx;
                float cx = ix + col * (cellW + cellGap);
                float cy = rightY + 202.f + row * (cellH + cellGap);
                c.hit(id, cx, cy, cellW, cellH);
                float hv = c.hoverT(id);
                bool activeCell = !d.isFullSize() && abs(d.posX - gridVals[col]) <= 250 && abs(d.posY - gridVals[row]) <= 250;
                U fillCol = activeCell ? op(ac, 36) : mix(surfRaised, surfRaisedHi, hv);
                U brdCol = activeCell ? ac : mix(edge, edgeHi, hv);
                c.box(cx, cy, cellW, cellH, 7.f, fillCol, brdCol, activeCell ? 1.4f : 1.f);
                // Visual mini-monitor dot indicating exact anchor position inside cell
                float dx = cx + 14.f + col * (cellW - 28.f) * 0.5f;
                float dy = cy + 8.f + row * (cellH - 16.f) * 0.5f;
                U dotCol = d.isFullSize() ? dim : (activeCell ? ac : mix(muted, fg, hv));
                c.circle(dx, dy, activeCell ? 3.8f : 2.8f, dotCol);
            }
        }

        // Action buttons: Center (120px) | Reset scene (152px — fits RU "Сбросить сцену" with zero ellipsis!)
        c.btn(A_MUSIC_CENTER, ix, rightY + 320.f, 120.f, 34.f, tr(L"По центру", L"Center"), 0xe759, 0);
        c.btn(A_MUSIC_RESET, ix + 128.f, rightY + 320.f, 152.f, 34.f, tr(L"Сбросить сцену", L"Reset scene"), 0xe72c, 0);
        c.btn(A_MUSIC_DESK_MOVE, ix, rightY + 364.f, iw, 36.f, tr(L"На рабочем столе", L"Move on desktop"), 0xe7c2,
              (appliedOnDesk && !d.isFullSize()) ? 4 : 0);

        c.mono(fmt(L"%d × %d · %s", sw, sh, displays::label().c_str()),
               ix, rightY + 412.f, iw, 20.f, 11.5f, dim, 1);
    }

    // Bottom footer: Cancel & Done
    {
        StaggerScope sg(c, 2);
        c.box(float(CX), 582, float(CW), 58, 12, panel, edge);
        wstring summary = fmt(tr(L"%s · %d%% размер · %d%% непрозрачность",
                                 L"%s · %d%% size · %d%% opacity"),
                              scene[m], d.sizePct, d.opacityPct);
        c.tx(summary, float(CX + 20), 592, 500, 20, 13.f, fg, 1);
        c.tx(tr(L"Изменения сохраняются после нажатия «Готово»",
                L"Changes are saved when you click Done"),
             float(CX + 20), 614, 500, 16, 11.5f, dim);

        c.btn(A_MUSIC_CANCEL, float(CX + CW - 276), 592, 124, 38, tr(L"Отмена", L"Cancel"), 0, 0);
        c.btn(A_MUSIC_DONE, float(CX + CW - 144), 592, 128, 38, tr(L"Применить", L"Apply"), 0xe73e, 1);
    }
}

void musicPage(C &c) {
    if (musicEditor.open) {
        musicEditorPage(c);
        return;
    }
    {
        StaggerScope sg(c, 0);
        c.day=false;
        c.box(float(CX), 84, float(CW), 172, 12, bgSidebar, edgeHi);
        visual(c, p.mode, float(CX + 8), 92, float(CW - 16), 156, phase(), !p.audio);

        c.mono(fmt(L"%02d / 11", p.mode + 1), float(CX + 20), 100, 96, 18, 11.5f, ac);
        c.tx(scene[p.mode], float(CX + 20), 120, 280, 28, 20, fg, 2);

        // Quiet audio source status badge
        bool liveAudio = p.audio && sound.captureReady;
        c.box(float(CX + 20), 212, 148, 28, 6, 0xd8141415, edge);
        c.circle(float(CX + 34), 226, 3.f, paused ? dim : liveAudio ? positive : !p.audio ? ac : muted);
        c.tx(p.audio ? tr(L"Звук Windows", L"Windows sound") : tr(L"Демосигнал", L"Demo signal"), float(CX + 46), 212, 114, 28, 12, fg, 1);

        // Right tool controls
        c.btn(A_FULL, float(CX + CW - 52), 100, 36, 36, L"", 0xe740, 2);
        c.btn(A_SCREENSHOT, float(CX + CW - 52), 144, 36, 36, L"", 0xe722, 2);
        c.btn(A_PAUSE, float(CX + CW - 52), 204, 36, 36, L"", paused ? 0xe768 : 0xe769, 2);
        c.day=p.light;
    }
    {
        StaggerScope sg(c, 1);
        for (int i = 0; i < 11; i++) {
            float xx = float(CX + (i % 4) * 208), yy = float(268 + (i / 4) * 44);
            c.btn(A_MODE + i, xx, yy, 200, 36, scene[i], 0, i == p.mode ? 4 : 0);
        }
        c.btn(A_MUSIC_WALL, float(CX + 3 * 208), 356, 156, 36, tr(L"Показать на столе", L"Show on desktop"), 0xe91b, 1);
        bool customPos = !p.musicLayout[clamp(p.mode, 0, MUSIC_SCENES - 1)].isDefault();
        c.btn(A_MUSIC_EDIT, float(CX + 3 * 208 + 164), 356, 36, 36, L"", 0xe9e9, customPos ? 4 : 0);
        if (c.hot(A_MUSIC_EDIT)) {
            wstring tip = tr(L"Настроить на столе", L"Desktop layout");
            float tw = max(124.f, ceilf(c.measureW(tip, 11.5f, FONT_UI_MED)) + 20.f);
            float tx = float(CX + CW) - tw;
            c.box(tx, 326, tw, 24, 6, bgSidebar, edgeHi);
            c.tx(tip, tx, 326, tw, 24, 11.5f, fg, 1, 1);
        }
    }
    {
        StaggerScope sg(c, 2);
        c.box(CX, 404, CW, 64, 12, panel, edge);
        slider(c, A_GAIN, CX + 20, 412, 324, tr(L"Чувствительность", L"Sensitivity"), p.gain);
        c.line(CX + 380, 416, CX + 380, 456, edge);
        c.tx(tr(L"Системный звук", L"System audio"), CX + 408, 416, 320, 20, 14, fg, 1);
        c.tx(tr(L"Локальный захват WASAPI без записи", L"Local WASAPI capture without recording"), CX + 408, 436, 320, 20, 12, dim);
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
        c.tx(tr(L"Избранное", L"Favorites"), CX + 48, 576, 92, 24, 15, fg, 1);
        c.mono(num(int(list.size())), CX + 144, 576, 124, 24, 13, muted);
        if (list.empty()) {
            c.tx(tr(L"Нажмите сердце, чтобы сохранить трек", L"Click the heart to save a track"), CX + 20, 608, 340, 24, 13, muted);
            c.tx(tr(L"ПКМ по шкале плеера ставит закладку", L"Right-click the seek bar to bookmark"), CX + 20, 636, 340, 20, 12, dim);
        }
        for (int i = 0; i < min(3, int(list.size())); ++i) {
            auto &t = lib.index.favorites.at(list[i]).track;
            c.tx(t.title, CX + 20, 604 + 24 * i, 192, 24, 13, fg);
            c.tx(t.artist.empty() ? t.sourceAumid : t.artist, CX + 224, 604 + 24 * i, 136, 24, 12, muted, 0, 2);
        }
        c.line(CX + 380, 580, CX + 380, 680, edge);
        c.tx(lib.configured ? tr(L"Локально + Spotify API", L"Local + Spotify API") : tr(L"Только локальный список", L"Local list only"),
             CX + 404, 576, 240, 24, 14, fg, 1);
        bool error = lib.saveError || lib.marksError;
        wstring detail = error ? tr(L"Ошибка записи · изменения в памяти", L"Save error · kept in memory") : lib.status;
        if (detail.empty()) detail = !lib.ready ? tr(L"Загрузка списка", L"Loading list") : lib.configured
                                         ? tr(L"Проверка трека при каждом лайке", L"Check track on every like") : tr(L"Синхронизация со Spotify отключена", L"Spotify sync disabled");
        c.tx(detail, CX + 404, 604, 396, 20, 12, error ? negative : muted);
        c.btn(A_SPOTIFY, CX + 652, 576, 152, 32,
              lib.busy ? tr(L"Сохранение", L"Saving") : lib.configured ? tr(L"Отключить Spotify", L"Disconnect Spotify") : tr(L"Подключить Spotify", L"Connect Spotify"));
        c.btn(A_OPEN_FAVORITES, CX + 404, 640, 212, 36, tr(L"Открыть favorites.tsv", L"Open favorites.tsv"), 0xe8e5);
        c.btn(A_EXPORT_PLAYLIST, CX + 628, 640, 176, 36, tr(L"Экспорт .m3u", L"Export .m3u"), 0xe74e);
    }
}

void bootPage(C &c) {
    {
        StaggerScope sg(c, 0);
        c.day=false;
        for (int i = 0; i < 2; i++) {
            float xx = float(CX + i * 420);
            c.img(preview(i ? 2 : 1), xx, 84, 404, 196, 12);
            c.fade(xx, 116, 404, 164, 12, 0x00141415, 0xf2141415, true);
            c.box(xx, 84, 404, 196, 12, 0, edgeHi);
            c.tx(i ? tr(L"До скорого", L"See you soon") : tr(L"С возвращением", L"Welcome back"), xx + 20, 180, 364, 32, 22, fg, 2);
            c.tx(i ? tr(L"Заставка перед перезапуском", L"Before restarting") : tr(L"Заставка после входа в систему", L"After signing in"), xx + 20, 212, 364, 18,
                 12.5f, muted);
            c.btn(i ? A_REBOOT_PREVIEW : A_WELCOME, xx + 20, 236, 144, 32, tr(L"Посмотреть", L"Preview"), 0xe768, 2);
        }
        c.day=p.light;
    }
    {
        StaggerScope sg(c, 1);
        row(c, A_AUTO, CX, 296, 404, tr(L"Автозапуск", L"Launch at login"), tr(L"При входе в учётную запись Windows", L"When you sign in to Windows"), autoStart, 0xe7e8, 68);
        row(c, A_SPLASH, CX + 420, 296, 404, tr(L"Приветствие", L"Welcome screen"), tr(L"Показывать экран после входа", L"Show after sign-in"), p.splash != 0,
            0xe945, 68);
    }
    {
        StaggerScope sg(c, 2);
        // Lock screen card with clean wallpaper preview thumbnail
        c.box(float(CX), 380, float(CW), 88, 12, panel, edge);
        c.img(preview(choice), float(CX + 16), 396, 84, 56, 8);
        c.box(float(CX + 16), 396, 84, 56, 8, 0, edgeHi);
        c.tx(tr(L"Экран блокировки", L"Lock screen"), float(CX + 116), 400, 340, 24, 15, fg, 1);
        c.tx(themeName(choice), float(CX + 116), 426, 340, 20, 13, muted);
        c.btn(A_LOCK, float(CX + CW - 336), 405, 148, 38, tr(L"Установить", L"Apply"), 0xe72e, 1);
        c.btn(A_LOCK_SETTINGS, float(CX + CW - 176), 405, 160, 38, tr(L"В Windows", L"Windows"), 0xe8a7, 0);

        // Restart card
        c.box(float(CX), 484, float(CW), 88, 12, panel, edge);
        c.box(float(CX + 16), 504, 48, 48, 8, surfRaised, edge);
        c.ic(0xe777, float(CX + 40), 528, 18, muted);
        c.tx(tr(L"Перезапуск компьютера", L"Restart computer"), float(CX + 80), 504, 440, 24, 15, fg, 1);
        c.tx(tr(L"Обратный отсчёт 10 секунд, Esc отменяет действие", L"10-second countdown. Press Esc to cancel."), float(CX + 80), 530, 440, 20, 13, muted);
        c.btn(A_REBOOT, float(CX + CW - 216), 509, 200, 38, tr(L"Перезагрузить ПК", L"Restart PC"), 0xe777, 3);

        bool fast=loginStart::mode==loginStart::Mode::early;
        c.btn(A_EARLY,CX,628,235,38,fast?tr(L"Вернуть обычный запуск",L"Use standard startup"):tr(L"Включить ранний запуск",L"Enable early startup"),0xe916,2);
        wstring msg=fast?tr(L"При входе через планировщик Windows",L"At sign-in via Task Scheduler"):
            tr(L"Ранний запуск требует разрешения планировщика Windows",L"Early startup requires Task Scheduler permission");
        if(loginStart::mode==loginStart::Mode::anotherCopy) msg=tr(L"Привязан к другой копии — нажмите, чтобы перенести на эту версию",L"Points to another copy — click to switch startup to this version");
        if(loginStart::mode==loginStart::Mode::unavailable) msg=tr(L"Не удалось проверить автозапуск Windows",L"Could not check Windows startup");
        if(loginStart::mode==loginStart::Mode::both) msg=tr(L"Две записи запуска. Выберите один режим.",L"Two startup entries. Choose one mode.");
        c.tx(msg,CX+251,625,571,22,12.5f,muted);
        if(loginStart::sinceLogin>=0) c.tx(fmt(tr(L"До старта %lld с · Инициализация %llu мс",L"Sign-in to process %lld s · Initialization %llu ms"),
            loginStart::sinceLogin,loginStart::initMs),CX+251,646,570,21,12,muted);
        c.tx(tr(L"Приветствие появляется после входа, прощание — перед перезапуском из Teto Desk. Системный логотип "
             L"Windows остаётся стандартным.", L"Welcome appears after login. The goodbye screen appears before a TetoDesk restart. The Windows logo stays unchanged."),
             float(CX), 592, float(CW), 32, 12.5f, dim);
    }
}

void drawTelemetryChart(C &c, float x, float y, float w, float h) {
    c.box(x, y, w, h, 12, panel, edge);
    int cpuVal = motion.numsInit ? int(lroundf(motion.dispCpu)) : load.cpu;
    int memVal = motion.numsInit ? int(lroundf(motion.dispMem)) : load.mem;

    c.tx(tr(L"Нагрузка системы", L"System load"), x + 20, y + 16, 200, 22, 14, fg, 1);
    c.circle(x + w - 188, y + 27, 3.5f, ac);
    c.mono(fmt(tr(L"ЦП %d%%", L"CPU %d%%"), cpuVal), x + w - 178, y + 17, 74, 20, 12, fg);
    c.circle(x + w - 96, y + 27, 3.5f, dim);
    c.mono(fmt(tr(L"ОЗУ %d%%", L"RAM %d%%"), memVal), x + w - 86, y + 17, 74, 20, 12, muted);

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

    c.mono(tr(L"60 с", L"60 s"), gx, gy + gh + 6, 48, 14, 10, dim);
    c.mono(tr(L"Сейчас", L"Now"), gx + gw - 52, gy + gh + 6, 52, 14, 10, dim, 2);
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
        c.mono(APP_VERSION, sx + 134, 102, 110, 18, 11.5f, dim, 2);

        float appMb = motion.numsInit ? motion.dispOurs : load.ours;
        float privMb = motion.numsInit ? motion.dispPriv : load.priv;
        c.tx(tr(L"Рабочий набор", L"Working set"), sx + 20, 136, 160, 18, 12, dim);
        c.mono(fmt(tr(L"%.1f МБ", L"%.1f MB"), appMb), sx + 20, 156, 224, 34, 28, fg);
        c.line(sx + 20, 204, sx + 244, 204, edge);

        c.tx(tr(L"Выделено", L"Private bytes"), sx + 20, 214, 110, 18, 12, dim);
        c.mono(fmt(tr(L"%.1f МБ", L"%.1f MB"), privMb), sx + 130, 214, 114, 18, 12, muted, 2);
        c.tx(tr(L"Память ПК", L"System RAM"), sx + 20, 238, 110, 18, 12, dim);
        c.mono(fmt(tr(L"%.1f ГБ", L"%.1f GB"), load.total), sx + 130, 238, 114, 18, 12, muted, 2);
        c.tx(tr(L"Кадры", L"Frame rate"), sx + 20, 262, 110, 18, 12, dim);
        c.mono(num(displays::fps()) + tr(L" к/с", L" fps"), sx + 130, 262, 114, 18, 12, fg, 2);
    }
    {
        StaggerScope sg(c, 1);
        row(c, A_ECO, CX, 308, 404, tr(L"Экономия ресурсов", L"Power saving"),
            tr(L"Пауза эффектов при перекрытии стола", L"Pause effects when desktop is covered"), p.eco != 0, 0xe945, 68);
        row(c, A_FOCUS_AUTOPAUSE, CX + 420, 308, 404, tr(L"Фокус без потерь", L"Auto-pause focus"),
            tr(L"Автопауза при блокировке, сне и простое", L"Pause on lock, sleep or inactivity"), p.focusAutoPause != 0, 0xe916, 68);

        c.box(float(CX), 392, float(CW), 64, 12, panel, edge);
        c.tx(tr(L"Частота кадров", L"Frame rate"), float(CX + 20), 392, 180, 64, 14, fg, 1);
        c.btn(A_FPS, float(CX + 208), 406, 172, 36, p.fps == 0 ? tr(L"По монитору · ", L"Display · ") + num(displays::fps()) : num(displays::fps()) + tr(L" к/с", L" fps"), 0, 0);
        c.line(float(CX + 412), 406, float(CX + 412), 442, edge);
        c.tx(tr(L"Масштаб виджетов", L"Widget scale"), float(CX + 436), 392, 196, 64, 14, fg, 1);
        c.btn(A_SCALE, float(CX + CW - 140), 406, 120, 36, num(p.scale) + L"%", 0, 0);
    }
    {
        StaggerScope sg(c, 2);
        bool wpeRun = isWallpaperEngineRunning();
        c.box(float(CX), 472, float(CW), 76, 12, panel, edge);
        c.tx(L"Wallpaper Engine", float(CX + 20), 486, 340, 22, 14, fg, 1);
        c.tx(p.wpePass ? (wpeRun ? tr(L"Запущен · режим пропуска активен", L"Running · passthrough enabled") : tr(L"Режим внешних обоев активен", L"External wallpaper active"))
             : wpeRun  ? tr(L"Запущен — включите пропуск или поставьте на паузу", L"Running · enable passthrough or pause")
                       : tr(L"Процесс не обнаружен", L"Process not found"),
             float(CX + 20), 512, 356, 20, 12.5f, p.wpePass ? positive : dim);
        if (!wpePath.empty()) {
            c.btn(A_WPE_PASS, float(CX + CW - 436), 492, 148, 36, tr(L"Пропуск обоев", L"Passthrough"), 0xe7f4, p.wpePass ? 4 : 0);
            c.btn(A_WE_PAUSE, float(CX + CW - 278), 492, 122, 36, tr(L"Пауза", L"Pause"), 0xe769, 0);
            c.btn(A_WE_PLAY, float(CX + CW - 146), 492, 130, 36, tr(L"Продолжить", L"Resume"), 0xe768, 0);
        } else {
            c.btn(A_WPE_PASS, float(CX + CW - 216), 492, 200, 36,
                  p.wpePass ? tr(L"Пропуск включён", L"Passthrough on") : tr(L"Режим внешних обоев", L"External wallpaper"), 0xe7f4, p.wpePass ? 4 : 0);
        }

        // Signature keycap shortcuts strip + Update controls
        float kx = float(CX);
        kx += c.keycap(kx, 568, hotkey ? L"Win+Alt+T" : tr(L"Трей", L"Tray")) + 6;
        c.tx(tr(L"Студия", L"Studio"), kx, 566, 54, 24, 12, dim);
        kx += 76;
        kx += c.keycap(kx, 568, zenHotkey ? L"Win+Alt+Z" : tr(L"Трей", L"Tray")) + 6;
        c.tx(tr(L"Режим дзен", L"Zen mode"), kx, 566, 104, 24, 12, dim);

        updater::Stage upSt;
        wstring upVer;
        {
            std::lock_guard<std::mutex> g(updater::engine.lock);
            upSt = updater::engine.stage;
            upVer = updater::engine.latest.version;
        }
        c.btn(A_UPDATE_AUTO, float(CX + CW - 404), 562, 188, 34,
              p.updateCheck ? tr(L"Обновления: Вкл", L"Updates on") : tr(L"Обновления: Выкл", L"Updates off"), 0xe777, p.updateCheck ? 4 : 0);
        if (upSt == updater::Stage::Downloading) {
            uint64_t dn = updater::engine.dlDone.load(), tt = updater::engine.dlTotal.load();
            int pct = tt > 0 ? int(roundf(clamp(float(double(dn) / double(tt)), 0.f, 1.f) * 100.f)) : 0;
            c.btn(A_UPDATE_NOW, float(CX + CW - 208), 562, 208, 34, fmt(tr(L"Скачивание %d%%…", L"Downloading %d%%…"), pct), 0xe896, 1);
        } else if (upSt == updater::Stage::Available && !upVer.empty()) {
            c.btn(A_UPDATE_NOW, float(CX + CW - 208), 562, 208, 34, tr(L"Обновить до v", L"Update to v") + upVer, 0xe896, 1);
        } else if (upSt == updater::Stage::Checking) {
            c.btn(A_UPDATE_CHECK, float(CX + CW - 208), 562, 208, 34, tr(L"Проверка…", L"Checking…"), 0xe777, 0);
        } else {
            c.btn(A_UPDATE_CHECK, float(CX + CW - 208), 562, 208, 34, tr(L"Проверить обновления", L"Check for updates"), 0xe896, 0);
        }

        // Footer actions
        c.btn(A_RESET, float(CX), 616, 196, 40, tr(L"Сбросить настройки", L"Reset settings"), 0xe72c, 0);
        c.btn(A_STARTLINK, float(CX + 208), 616, 228, 40,
              linked ? tr(L"Убрать из меню «Пуск»", L"Remove from Start") : tr(L"Добавить в меню «Пуск»", L"Add to Start"), 0xe8a9, 0);
        c.btn(A_EXIT, float(CX + CW - 208), 616, 208, 40, tr(L"Выйти из Teto Desk", L"Quit TetoDesk"), 0xe7e8, 3);
    }
}

#include "Commands.hpp"
void studioDraw(C &c) {
    c.scope = STUDIO;
    if (testing && !IsWindowVisible(mainWnd)) {
        motion.instant = true;
        if (motion.lastPage != page) motion.snapPage(page);
    }
    c.day=p.light;
    if(c.day)c.g.Clear(Color(c.ca(ink)));
    if(page==0) studio(c);
    else {
        side(c);

        // Top bar (y = 0..60) with hairline bottom border
        c.line(float(SB_W), float(TOP_H), float(DW), float(TOP_H), edge);
        c.tx(pages[page], float(CX), 10, 420, 40, 20, fg, 2);

        // Desktop master power control (r=8 control radius, never giant pill)
        float enX = float(CX + CW - 248);
        c.hit(A_ENABLE, enX, 12, 160, 36);
        float enHv = c.hoverT(A_ENABLE);
        c.box(enX, 12, 160, 36, 8, mix(panel, surfRaised, enHv), mix(edge, edgeHi, enHv));
        if (deskOn()) c.hairlineTop(enX, 12, 160, 8, 0x16ffffff);
        c.circle(enX + 18, 30, 3.5f, deskOn() ? ac : dim);
        c.tx(deskOn() ? tr(L"Стол включён", L"Desktop on") : tr(L"Включить стол", L"Enable desktop"), enX + 30, 12, 122, 36, 13, deskOn() ? fg : muted, 1);

        miniBtn(c, A_HIDE, float(CX + CW - 58), 30, 0xe921, false, 13);
        miniBtn(c, A_TO_TRAY, float(CX + CW - 18), 30, 0xe8bb, false, 14);

        switch (page) {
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
    commands::draw(c);
}
