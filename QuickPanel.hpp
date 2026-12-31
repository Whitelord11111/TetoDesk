#pragma once
#include "QuickService.hpp"
namespace quick {
constexpr auto className=L"TetoDesk.Quick.1";
constexpr int W=404,H=516,NET=348,perPage=5;
constexpr int closeBtn=720,previous=721,next=722,wifi=723,settingsBtn=724,refresh=725;
constexpr int mute=730,slider=740,recall=750;
constexpr UINT_PTR POLL_TIMER=3,ANIM_TIMER=4;
constexpr float OPEN_MS=185.f,CLOSE_MS=115.f,MORPH_MS=180.f,CONTENT_MS=150.f;

inline Service service;
inline Data data;
inline HWND window=nullptr;
inline bool network=false;
inline int offset=0,focus=0,drag=-1;
inline unsigned deferredSnapshot=0;
inline int wheelRemainder=0, wheelRow=-1;
inline Buttons buttons;
inline float scale=1;
inline Surface buffer;
inline Ticks sent=0;

// Smooth open/close/morph/hover animation state
inline bool openVisible=false,closingAnim=false,tracking=false;
inline Ticks openAt=0,closeAt=0,morphAt=0,contentAt=0,lastAnimTick=0,lastDismissAt=0;
inline bool lastDismissNet=false;
inline float fromH=float(H),targetH=float(H),curH=float(H);
inline float mixKnob=1.f;
inline float rowVolDisp[perPage+1]{};
inline bool rowVolInit[perPage+1]{};
inline std::unordered_map<int,float> hoverMap;
inline int anchorX=0,anchorEdgeY=0;
inline bool anchorFromTop=false;
inline RECT anchorArea{};
inline int lastWinX=0,lastWinY=0,lastWinW=0,lastWinH=0;

inline bool isLiveAnimatingWindow(){
    return window && IsWindowVisible(window) && !motion.instant && !testing;
}

inline float qHover(int id){
    if(!isLiveAnimatingWindow())return buttons.hot==id?1.f:0.f;
    auto it=hoverMap.find(id);
    return it!=hoverMap.end()?it->second:0.f;
}

inline void qBtn(C &c,int id,float x,float y,float w,float h,const wstring &s,wchar_t ico=0){
    c.hit(id,x,y,w,h);
    float hv=qHover(id);
    bool down=c.pressed(id);
    auto st=c.g.Save();
    if(down){
        float cx=x+w*.5f,cy=y+h*.5f;
        c.g.TranslateTransform(cx,cy);
        c.g.ScaleTransform(0.965f,0.965f);
        c.g.TranslateTransform(-cx,-cy);
    }
    c.box(x,y,w,h,9.f,mix(surfRaised,surfRaisedHi,hv),mix(edge,edgeHi,hv));
    if(!c.day)c.hairlineTop(x,y,w,9.f,0x18ffffff);
    if(ico && s.empty()){
        c.ic(ico,x+w*.5f,y+h*.5f,15.5f,mix(muted,fg,0.45f+0.55f*hv));
    } else if(ico){
        float tw=c.measureW(s,13.5f,FONT_UI_MED);
        float gw=min(w-16.f,22.f+tw);
        float gx=x+(w-gw)*.5f;
        c.ic(ico,gx+7.f,y+h*.5f,15.f,mix(muted,fg,0.45f+0.55f*hv));
        c.tx(s,gx+21.f,y,max(1.f,w-(gx+21.f-x)-6.f),h,13.5f,fg,1,0);
    } else {
        c.tx(s,x+8.f,y,w-16.f,h,13.5f,fg,1,1);
    }
    c.g.Restore(st);
}

inline int height(){return network?NET:p.appMix?H:190;}
inline int count(){return network?int(data.names.size()):int(data.apps.size());}
inline int pageSize(){return network?3:perPage;}
inline int maxOffset(){return max(0,count()-1)/pageSize()*pageSize();}
inline Channel *channel(int row){
    if(row==0)return data.audio?&data.master:nullptr;
    int i=offset+row-1;
    return row>0 && row<=perPage && p.appMix && i<int(data.apps.size())?&data.apps[i]:nullptr;
}
inline int percentage(float x){return clamp(int(lroundf((x-68)*100/260)),0,100);}

inline float openProgress(){
    if(!isLiveAnimatingWindow())return 1.f;
    Ticks n=now();
    if(closingAnim){
        float raw=clamp(float(n-closeAt)/CLOSE_MS,0.f,1.f);
        return 1.f-MotionEngine::easeOut(raw);
    }
    float raw=clamp(float(n-openAt)/OPEN_MS,0.f,1.f);
    return MotionEngine::easeOut(raw);
}

inline float contentProgress(){
    if(!isLiveAnimatingWindow())return 1.f;
    float raw=clamp(float(now()-contentAt)/CONTENT_MS,0.f,1.f);
    return MotionEngine::easeOut(raw);
}

inline float currentHeightLogical(){
    if(!isLiveAnimatingWindow())return float(height());
    float raw=clamp(float(now()-morphAt)/MORPH_MS,0.f,1.f);
    curH=MotionEngine::lerp(fromH,targetH,MotionEngine::easeOut(raw));
    return curH;
}

void drawRow(C &c,int i,float y,Channel &app){
    bool selected=i==focus;
    float x=68,bar=y+36;
    if(selected)c.box(12,y-3,380,54,10,op(ac,c.day?22:19),op(ac,c.day?42:34));
    bool over=c.hit(mute+i,18,y+4,40,40);
    float mhv=qHover(mute+i);
    bool down=c.pressed(mute+i);
    {
        auto st=c.g.Save();
        if(down){
            c.g.TranslateTransform(38,y+24);
            c.g.ScaleTransform(0.94f,0.94f);
            c.g.TranslateTransform(-38,-(y+24));
        }
        c.box(20,y+6,36,36,12,
              app.muted?op(ac,int(38+16*mhv)):mix(surfRaised,surfRaisedHi,mhv),
              app.muted?op(ac,int(110+40*mhv)):(mhv>0.05f?op(edgeHi,int(255*mhv)):0));
        c.ic(app.muted?0xe74f:0xe767,38,y+24,16,app.muted?ac:fg);
        c.g.Restore(st);
    }
    c.tx(i?app.name:tr(L"Система",L"System"),x,y,183,24,14,fg,1);
    if(i && app.saved>=0 && app.saved!=app.volume){
        c.hit(recall+i,251,y,82,24);
        float rhv=qHover(recall+i);
        if(rhv>0.02f)c.box(251,y,82,24,8,op(surfRaisedHi,int(255*rhv)),op(edge,int(255*rhv)));
        c.ic(0xe777,267,y+12,12,ac);
        c.mono(num(app.saved)+L"%",279,y,48,24,11,mix(muted,fg,rhv),2);
    }
    c.hit(slider+i,62,bar-12,273,26);
    float shv=qHover(slider+i);
    bool sdrag=(drag==i);
    float sact=sdrag?1.f:shv;
    float dispVol=isLiveAnimatingWindow() && rowVolInit[i]?rowVolDisp[i]:float(app.volume);
    float end=2.6f*clamp(dispVol,0.f,100.f);
    c.box(x,bar-2,260,4,2,edgeHi);
    if(end>1.f){
        if(!app.muted)c.box(x,bar-3.5f,end,7,3.5f,op(ac,int(24+40*sact)));
        c.box(x,bar-2,end,4,2,app.muted?dim:ac);
    }
    float thumbR=5.5f+2.0f*sact;
    if(sact>0.03f && !app.muted)c.radialGlow(x+end,bar,thumbR*2.4f,op(ac,int(110*sact)));
    c.circle(x+end,bar,thumbR,app.muted?muted:fg,app.muted?0:op(ac,int(210*sact)),1.2f);
    (void)over;
    c.mono(num(app.volume)+L"%",337,y+9,45,29,13,app.muted?dim:fg,2);
}

void draw(C &c){
    c.day=p.light;
    const bool light=p.light!=0;
    float hLog=currentHeightLogical();
    float openA=openProgress();
    float bodyA=contentProgress();

    // Smooth smoked-obsidian / frosted-paper rounded glass card (explicit palette -> bypass c.day inversion)
    float prevAlpha=c.alpha;
    c.alpha=prevAlpha*openA;
    {
        bool prevDay=c.day;
        c.day=false;
        if(light){
            c.fade(1,1,W-2,hLog-2,18,0xf6f9fafd,0xf6eef1f7,true);
            c.radialGlow(38,34,110,op(ac,22));
            c.box(1,1,W-2,hLog-2,18,0,0x22000000,1);
            c.hairlineTop(1,1,W-2,18,0xb0ffffff);
        } else {
            c.fade(1,1,W-2,hLog-2,18,0xf415171e,0xf60b0c10,true);
            c.radialGlow(38,34,110,op(ac,34));
            c.box(1,1,W-2,hLog-2,18,0,0x34ffffff,1);
            c.hairlineTop(1,1,W-2,18,0x2cffffff);
        }
        c.day=prevDay;
    }

    // Clip inner content cleanly to card during height morphs
    auto clipSt=c.g.Save();
    GraphicsPath clipPath;
    roundPath(clipPath,1,1,W-2,hLog-2,18);
    c.g.SetClip(&clipPath,CombineModeIntersect);

    c.ic(network?0xe774:0xe767,32,31,18,ac);
    c.tx(network?tr(L"Сеть и Интернет",L"Network and Internet"):tr(L"Громкость",L"Volume"),54,10,240,40,19,fg,2);
    qBtn(c,network?refresh:A_NETWORK,310,14,34,32,L"",network?0xe72c:0xe774);
    qBtn(c,closeBtn,352,14,34,32,L"",0xe711);
    c.line(20,59,W-20,59,edge);

    c.alpha=prevAlpha*openA*bodyA;
    auto pager=[&](float y){
        qBtn(c,previous,308,y,34,30,L"",0xe76b);
        qBtn(c,next,351,y,34,30,L"",0xe76c);
    };
    if(network){
        bool online=data.connectivity&(NLM_CONNECTIVITY_IPV4_INTERNET|NLM_CONNECTIVITY_IPV6_INTERNET);
        auto state=!data.loaded?tr(L"Проверяю подключение…",L"Checking connection…"):
            !data.network?tr(L"Статус недоступен",L"Status unavailable"):
            online?tr(L"Есть доступ в интернет",L"Internet access"):
            data.connectivity?tr(L"Только локальная сеть",L"Local network only"):tr(L"Нет подключения",L"Offline");
        if(online)c.radialGlow(28,92,10,op(positive,68));
        c.circle(28,92,4,online?positive:muted);
        c.tx(state,43,73,340,36,16,fg,1);
        c.tx(tr(L"Подключённые сети",L"Connected networks"),21,117,270,30,13,muted);
        if(maxOffset())pager(117);
        for(int i=0;i<min(3,count()-offset);i++){
            int y=154+40*i;
            if (light) {
                c.day = false;
                c.box(18, y, 368, 36, 9, 0xffe6e9f1, 0xffcbd1de);
                c.day = true;
            } else c.box(18, y, 368, 36, 9, surfRaised, edge);
            c.ic(0xe968,39,y+18,14,online?mix(muted,ac,0.45f):muted);
            c.tx(data.names[offset+i],58,y,312,36,14,fg,1);
        }
        if(!count())c.tx(tr(L"Нет доступных сведений",L"No network details"),22,157,350,34,14,dim);
        qBtn(c,wifi,18,287,145,40,L"Wi-Fi",0xe701);
        qBtn(c,settingsBtn,173,287,213,40,tr(L"Настройки сети",L"Network settings"),0xe713);
        c.g.Restore(clipSt);
        c.alpha=prevAlpha;
        return;
    }
    if(data.audio)drawRow(c,0,73,data.master);
    else c.tx(data.loaded?tr(L"Выход звука недоступен",L"Audio output unavailable"):tr(L"Подключение…",L"Connecting…"),22,72,358,44,14,muted);
    c.line(20,134,W-20,134,edge);
    c.tx(tr(L"Приложения",L"Applications"),22,141,220,36,15,fg,1);
    c.hit(A_APP_MIX,326,138,63,42);
    float mixHv=qHover(A_APP_MIX);
    float knobT=isLiveAnimatingWindow()?mixKnob:(p.appMix?1.f:0.f);
    U trackCol=mix(mix(dim,surfRaisedHi,mixHv*0.5f),mix(ac,0xffffffff,mixHv*0.14f),knobT);
    c.box(346,149,38,22,11,trackCol,mix(edge,0,knobT));
    bool day=c.day;c.day=false;
    c.circle(357.f+16.f*knobT,160,7.5f,0xffffffff);
    c.day=day;
    if(p.appMix || hLog>210.f){
        float rowsA=clamp((hLog-196.f)/120.f,0.f,1.f);
        if(!isLiveAnimatingWindow())rowsA=1.f;
        c.alpha=prevAlpha*openA*bodyA*rowsA;
        if(p.appMix){
            for(int row=1;row<=perPage;row++)if(auto *item=channel(row))drawRow(c,row,188.f+56*(row-1),*item);
            if(data.apps.empty())c.tx(!data.loaded?L"…":data.sessions?tr(L"Запусти звук в приложении",L"Play audio in an app"):
                 tr(L"Сеансы звука недоступны",L"Audio sessions unavailable"),18,255,368,52,14,muted,0,1);
            c.line(20,466,W-20,466,edge);
            if(!data.changed)c.tx(tr(L"Не удалось сохранить изменение",L"Could not save this change"),22,471,278,34,12,ac);
            else if(maxOffset())c.mono(num(offset/perPage+1)+L" / "+num(maxOffset()/perPage+1),22,471,170,34,12,muted);
            else c.tx(tr(L"Нажми на динамик, чтобы выключить звук",L"Click a speaker to mute"),22,471,360,34,12,muted);
            if(maxOffset())pager(474);
        }
    }
    c.g.Restore(clipSt);
    c.alpha=prevAlpha;
}

inline int dockSurfaceTopScreen(HMONITOR mon,const MONITORINFO &mi){
    auto &d=tiles[DOCK];
    if(d.visible && d.handle && IsWindow(d.handle) && MonitorFromWindow(d.handle,MONITOR_DEFAULTTONEAREST)==mon){
        float z=max(0.25f,d.z);
        if(dockBarFill){
            float rawBar=(sh>area.bottom && sh-area.bottom>=24)?float(sh-area.bottom)/z:38.f;
            float barH=clamp(rawBar,36.f,48.f);
            return d.y+d.h-int(lroundf(barH*z));
        }
        return d.y+int(lroundf(float(heights[DOCK]-64)*z));
    }
    return int(mi.rcWork.bottom);
}

void computeAnchor(){
    POINT at{};GetCursorPos(&at);
    HMONITOR mon=MonitorFromPoint(at,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(mon,&mi);
    anchorArea=mi.rcWork;
    UINT dpiX=96,dpiY=96;GetDpiForMonitor(mon,MDT_EFFECTIVE_DPI,&dpiX,&dpiY);
    scale=min({float(dpiX)/96.f,(anchorArea.right-anchorArea.left-16)/float(W),(anchorArea.bottom-anchorArea.top-28)/float(H+16)});
    scale=max(.4f,scale);

    int dockTop=dockSurfaceTopScreen(mon,mi);
    int gap=int(lroundf(10.f*scale));

    auto &br=tiles[BARR];
    bool nearTopBar=br.visible && br.handle && IsWindow(br.handle) &&
                    MonitorFromWindow(br.handle,MONITOR_DEFAULTTONEAREST)==mon &&
                    at.y>=br.y-16 && at.y<=br.y+br.h+24;
    if(nearTopBar){
        anchorFromTop=true;
        anchorEdgeY=br.y+br.h+gap;
        anchorX=at.x;
    } else {
        anchorFromTop=false;
        anchorEdgeY=dockTop-gap;
        // If invoked via keyboard/Studio palette far from the Dock, tuck cleanly above the right wing of the Dock.
        bool nearDock=at.y>=dockTop-36 && at.y<=mi.rcMonitor.bottom+4;
        anchorX=nearDock?at.x:(int(anchorArea.right)-int(ceilf(W*scale))/2-12);
    }
}

void presentFrame(){
    if(!window || !openVisible)return;
    float hLog=currentHeightLogical();
    float opT=openProgress();
    int w=max(1,int(ceilf(W*scale)));
    int h=max(1,int(ceilf(hLog*scale)));
    int x=clamp(anchorX-w/2,int(anchorArea.left)+8,max(int(anchorArea.left)+8,int(anchorArea.right)-w-8));
    int slidePx=int(lroundf((1.f-opT)*14.f*scale))*(anchorFromTop?-1:1);
    int baseY=anchorFromTop
                  ?min(max(int(anchorArea.top)+8,anchorEdgeY),max(int(anchorArea.top)+8,int(anchorArea.bottom)-h-8))
                  :max(int(anchorArea.top)+8,anchorEdgeY-h);
    int y=baseY+slidePx;

    buffer.reset(w,h);
    if(!buffer.bitmap)return;
    {
        C c(buffer.bitmap.get(),scale,&buttons,0,STUDIO);
        draw(c);
    }
    buffer.present(window,x,y,-1);
    if(x!=lastWinX || y!=lastWinY || w!=lastWinW || h!=lastWinH){
        SetWindowPos(window,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        lastWinX=x;lastWinY=y;lastWinW=w;lastWinH=h;
    } else if(!IsWindowVisible(window)){
        ShowWindow(window,SW_SHOWNOACTIVATE);
    }
}

void ensureAnimTimer(){
    if(window && openVisible)SetTimer(window,ANIM_TIMER,16,nullptr);
}

void syncRowDisplay(bool snap){
    for(int i=0;i<=perPage;i++){
        if(auto *a=channel(i)){
            if(snap || !rowVolInit[i]){rowVolDisp[i]=float(a->volume);rowVolInit[i]=true;}
        } else rowVolInit[i]=false;
    }
}

void send(Op op=Op::Refresh,int i=0,int value=0,bool save=false,bool periodic=false){
    Job j;j.network=network;j.apps=p.appMix!=0;j.op=op;j.device=data.master.key;
    if(op!=Op::Refresh){
        auto *a=channel(i);if(!a || network)return;
        if(i)j.key=a->key;
        if(op==Op::Level)a->volume=value=clamp(value,0,100);
        else a->muted=value!=0;
        j.value=value;j.save=save;
        if(op==Op::Level && drag==i){rowVolDisp[i]=float(value);rowVolInit[i]=true;}
    }
    if(!service.submit(window,std::move(j),periodic)){data.loaded=true;data.changed=false;}
    if(openVisible){presentFrame();ensureAnimTimer();}
}

void hide(){
    if(!window)return;
    KillTimer(window,POLL_TIMER);
    KillTimer(window,ANIM_TIMER);
    openVisible=false;closingAnim=false;tracking=false;
    drag=-1;buttons.down=-1;buttons.hot=-1;hoverMap.clear();
    if(GetCapture()==window)ReleaseCapture();
    ShowWindow(window,SW_HIDE);
    buffer.reset();
    lastWinX=lastWinY=lastWinW=lastWinH=0;
}

void dismiss(){
    if(!window || !openVisible)return;
    if(closingAnim)return;
    lastDismissAt=now();
    lastDismissNet=network;
    KillTimer(window,POLL_TIMER);
    drag=-1;buttons.down=-1;
    if(GetCapture()==window)ReleaseCapture();
    if(motion.instant || testing){hide();return;}
    closingAnim=true;
    closeAt=now();
    lastAnimTick=closeAt;
    ensureAnimTimer();
}

void startMorph(float newTargetH,bool fadeContent){
    Ticks n=now();
    fromH=curH;
    targetH=newTargetH;
    morphAt=n;
    if(fadeContent)contentAt=n;
    lastAnimTick=n;
    ensureAnimTimer();
    presentFrame();
}

void open(bool net){
    if(testing || !mainWnd || closing)return;
    Ticks n=now();
    // Clicking the same Dock trigger while this panel was just deactivated cleanly toggles it closed.
    if((!openVisible || closingAnim) && lastDismissNet==net && n-lastDismissAt<260)return;
    if(openVisible && !closingAnim && network==net){dismiss();return;}

    bool switchingInPlace=openVisible && !closingAnim;
    if(!window){
        window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,className,L"TetoDesk",WS_POPUP,
                               0,0,1,1,nullptr,nullptr,inst,nullptr);
    }
    if(!window)return;

    network=net;offset=focus=0;drag=-1;buttons={};data={};
    deferredSnapshot=0;wheelRemainder=0;wheelRow=-1;
    for(int i=0;i<=perPage;i++)rowVolInit[i]=false;
    mixKnob=p.appMix?1.f:0.f;
    closingAnim=false;
    openVisible=true;
    lastAnimTick=n;

    if(switchingInPlace){
        // Keep current screen anchor and smoothly morph height + content into the new tab
        startMorph(float(height()),true);
    } else {
        computeAnchor();
        fromH=targetH=curH=float(height());
        openAt=n;
        morphAt=n;
        contentAt=n;
        lastWinX=lastWinY=lastWinW=lastWinH=0;
        presentFrame();
    }
    ShowWindow(window,SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
    SetTimer(window,POLL_TIMER,net?4000:1500,nullptr);
    ensureAnimTimer();
    send();
}

void destroy(){
    hide();service.end();
    if(window){DestroyWindow(window);window=nullptr;}
}

void pageBy(int k){
    int nextOff=clamp(offset+pageSize()*k,0,maxOffset());
    if(nextOff==offset)return;
    offset=nextOff;focus=0;
    for(int i=1;i<=perPage;i++)rowVolInit[i]=false;
    contentAt=now();
    presentFrame();
    ensureAnimTimer();
}

void activate(int id){
    if(id==closeBtn)dismiss();
    else if(id==A_NETWORK)open(true);
    else if(id==previous || id==next)pageBy(id==previous?-1:1);
    else if(id==refresh)send();
    else if(id==wifi || id==settingsBtn){hide();run(id==wifi?L"ms-settings:network-wifi":L"ms-settings:network-status");}
    else if(id==A_APP_MIX){
        p.appMix=!p.appMix;settings(true);offset=focus=0;data.apps.clear();
        for(int i=1;i<=perPage;i++)rowVolInit[i]=false;
        startMorph(float(height()),false);
        send();
    }else if(id>=mute && id<=mute+perPage){
        focus=id-mute;if(auto *a=channel(focus))send(Op::Mute,focus,!a->muted);
    }else if(id>recall && id<=recall+perPage){
        focus=id-recall;if(auto *a=channel(focus);a && a->saved>=0)send(Op::Level,focus,a->saved,true);
    }
}

LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    float x=GET_X_LPARAM(lp)/scale,y=GET_Y_LPARAM(lp)/scale;
    switch(m){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;BeginPaint(h,&ps);EndPaint(h,&ps);
        if(openVisible)presentFrame();
        return 0;
    }
    case WM_ACTIVATE:if(LOWORD(wp)==WA_INACTIVE && openVisible)dismiss();return 0;
    case WM_CLOSE:dismiss();return 0;
    case WM_TIMER:
        if(wp==ANIM_TIMER){
            if(!openVisible){KillTimer(h,ANIM_TIMER);return 0;}
            Ticks n=now();
            float dt=clamp(float(n-lastAnimTick)/1000.f,0.001f,0.05f);
            lastAnimTick=n;
            if(closingAnim && n-closeAt>=Ticks(CLOSE_MS)){
                hide();
                return 0;
            }
            bool busy=closingAnim || (n-openAt<Ticks(OPEN_MS)) ||
                      (n-morphAt<Ticks(MORPH_MS)) || (n-contentAt<Ticks(CONTENT_MS));
            float targetMix=p.appMix?1.f:0.f;
            float nextMix=MotionEngine::damp(mixKnob,targetMix,20.f,dt,0.002f);
            if(nextMix!=mixKnob){mixKnob=nextMix;busy=true;}
            if(buttons.hot>=0)hoverMap.try_emplace(buttons.hot,0.f);
            for(auto it=hoverMap.begin();it!=hoverMap.end();){
                float tgt=(it->first==buttons.hot)?1.f:0.f;
                float nv=MotionEngine::damp(it->second,tgt,22.f,dt,0.004f);
                if(nv!=it->second){it->second=nv;busy=true;}
                if(tgt==0.f && nv<=0.004f)it=hoverMap.erase(it);
                else ++it;
            }
            for(int i=0;i<=perPage;i++){
                if(auto *a=channel(i)){
                    if(!rowVolInit[i]){rowVolDisp[i]=float(a->volume);rowVolInit[i]=true;}
                    else {
                        float nv=MotionEngine::damp(rowVolDisp[i],float(a->volume),22.f,dt,0.15f);
                        if(nv!=rowVolDisp[i]){rowVolDisp[i]=nv;busy=true;}
                    }
                }
            }
            presentFrame();
            if(!busy)KillTimer(h,ANIM_TIMER);
            return 0;
        }
        if(!openVisible || closingAnim)return 0;
        if(game || locked || showWnd){hide();return 0;}
        if(drag<0 && buttons.down<0)send(Op::Refresh,0,0,false,true);
        return 0;
    case ready:
        if (!openVisible || closingAnim) return 0;
        if (drag >= 0 || buttons.down >= 0) {
            deferredSnapshot = unsigned(wp);
            return 0;
        }
        deferredSnapshot = 0;
        if (service.receive(data, unsigned(wp))) {
            offset=min(offset,maxOffset());
            if(!channel(focus))focus=0;
            syncRowDisplay(false);
            if(!network && data.audio){
                sound.level=data.master.volume;sound.muted=data.master.muted;
                motion.dockNeedsPaint=true;
            }
            presentFrame();
            ensureAnimTimer();
        }
        return 0;
    case WM_LBUTTONDOWN:{
        if(closingAnim)return 0;
        int id=buttons.down=buttons.detect(x,y);
        if(id>=0)SetCapture(h);
        if(id>=slider && id<=slider+perPage && channel(id-slider)){
            drag=focus=id-slider;send(Op::Level,drag,percentage(x));sent=now();
        } else if(id>=0){
            presentFrame();
        }
        return 0;
    }
    case WM_MOUSEMOVE:{
        if(closingAnim)return 0;
        if(!tracking){
            TRACKMOUSEEVENT tme{sizeof(tme),TME_LEAVE,h,0};
            TrackMouseEvent(&tme);
            tracking=true;
        }
        int id=buttons.detect(x,y);
        if(drag>=0 && (wp&MK_LBUTTON) && now()-sent>=24){send(Op::Level,drag,percentage(x));sent=now();}
        if(buttons.hot!=id){buttons.hot=id;if(id>=0)hoverMap.try_emplace(id,0.f);presentFrame();ensureAnimTimer();}
        return 0;
    }
    case WM_MOUSELEAVE:
        tracking=false;
        if(buttons.hot!=-1 && openVisible){buttons.hot=-1;presentFrame();ensureAnimTimer();}
        return 0;
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT){
            SetCursor(LoadCursorW(nullptr,buttons.hot>=0 || drag>=0?IDC_HAND:IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONUP:{
        int id=buttons.down,held=drag;drag=-1;buttons.down=-1;
        if(GetCapture()==h)ReleaseCapture();
        if(closingAnim)return 0;
        if(held>=0)send(Op::Level,held,percentage(x),true);
        else if(id>=0 && id==buttons.detect(x,y))activate(id);
        else presentFrame();
        if (deferredSnapshot) PostMessageW(h, ready, std::exchange(deferredSnapshot, 0u), 0);
        return 0;
    }
    case WM_CAPTURECHANGED:
        drag = -1;
        buttons.down = -1;
        if (openVisible) {
            presentFrame();
            if (deferredSnapshot) PostMessageW(h, ready, std::exchange(deferredSnapshot, 0u), 0);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        if (drag >= 0 || closingAnim) return 0;
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &pt);
        int hit = buttons.detect(pt.x / scale, pt.y / scale);
        int row = !network && hit >= slider && hit <= slider + perPage ? hit - slider : -1;
        if (row != wheelRow) wheelRemainder = 0;
        wheelRow = row;
        wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        int delta = wheelRemainder / WHEEL_DELTA;
        wheelRemainder %= WHEEL_DELTA;
        if (delta) {
            if (auto *app = row >= 0 ? channel(row) : nullptr) send(Op::Level, row, app->volume + delta * 2, true);
            else pageBy(-delta);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE){dismiss();return 0;}
        if(drag>=0 || closingAnim)return 0;
        if(wp==VK_PRIOR || wp==VK_NEXT)pageBy(wp==VK_PRIOR?-1:1);
        else if(!network){
            if(wp==VK_UP || wp==VK_DOWN)focus=clamp(focus+(wp==VK_UP?-1:1),0,p.appMix?min(perPage,max(0,count()-offset)):0);
            if(auto *a=channel(focus)){
                if(wp==VK_LEFT || wp==VK_RIGHT)send(Op::Level,focus,a->volume+(wp==VK_LEFT?-2:2),true);
                if(wp==VK_SPACE && !(lp&(1u<<30)))activate(mute+focus);
            }
        }
        presentFrame();return 0;
    }
    return DefWindowProcW(h,m,wp,lp);
}
}
