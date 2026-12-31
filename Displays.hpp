#pragma once
#include <shellscalingapi.h>
namespace displays {
struct Screen {
    HMONITOR h=nullptr;
    RECT rect{},work{};
    wstring key;
    float scale=1;
    bool primary=false;
    int refreshHz=60;
};
inline vector<Screen> screens;
inline Screen active;
inline bool stale=true;
inline int targetFps(int setting, int refreshHz) {
    if (setting == 0) return refreshHz >= 15 ? min(refreshHz, 240) : 60;
    return clamp(setting, 15, 240);
}
inline int fps() { return targetFps(p.fps, active.refreshHz); }
inline Screen info(HMONITOR h, bool identify=false) {
    MONITORINFOEXW mi{};
    mi.cbSize=sizeof(mi);
    if(!GetMonitorInfoW(h,&mi)) return {};
    Screen s{h,mi.rcMonitor,mi.rcWork,mi.szDevice,1.f,(mi.dwFlags&MONITORINFOF_PRIMARY)!=0};
    if(identify) {
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
            s.refreshHz = int(mode.dmDisplayFrequency);
        DISPLAY_DEVICEW d{sizeof(d)};
        if(EnumDisplayDevicesW(mi.szDevice,0,&d,EDD_GET_DEVICE_INTERFACE_NAME) && *d.DeviceID)
            s.key=d.DeviceID;
    }
    UINT dx=96,dy=96;
    if(SUCCEEDED(GetDpiForMonitor(h,MDT_EFFECTIVE_DPI,&dx,&dy))) s.scale=dx/96.f;
    return s;
}
inline BOOL CALLBACK collect(HMONITOR h,HDC,LPRECT,LPARAM) {
    auto s=info(h,true);
    if(s.h) screens.push_back(s);
    return TRUE;
}
inline int pick(const vector<Screen> &list,const wstring &key) {
    int fallback=0;
    for(int i=0;i<int(list.size());++i) {
        if(!key.empty() && list[i].key==key) return i;
        if(list[i].primary) fallback=i;
    }
    return fallback;
}
inline void refresh() {
    if(stale || screens.empty()) {
        screens.clear();
        EnumDisplayMonitors(nullptr,nullptr,collect,0);
        std::sort(screens.begin(),screens.end(),[](auto &a,auto &b){
            return a.rect.left==b.rect.left ? a.rect.top<b.rect.top : a.rect.left<b.rect.left;
        });
        stale=false;
    }
    active=screens.empty()?Screen{}:screens[pick(screens,p.display)];
    if(!active.h) {
        active.primary=true;
        active.work=active.rect={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        SystemParametersInfoW(SPI_GETWORKAREA,0,&active.work,0);
    } else {
        MONITORINFO live{sizeof(live)};
        if(GetMonitorInfoW(active.h,&live)) active.work=live.rcWork;
    }
}
inline float studioScale(const Screen &s) {
    float limit=min((s.work.right-s.work.left-24.f)/DW,(s.work.bottom-s.work.top-24.f)/DH);
    return clamp(max(s.scale,(s.rect.bottom-s.rect.top)/1200.f),0.25f,max(.25f,limit));
}
inline wstring label(){
    if(!p.display.empty() && active.key!=p.display) return tr(L"Нет связи",L"Offline");
    return tr(L"Экран ",L"Screen ")+std::to_wstring(pick(screens,p.display)+1);
}
inline bool selectScreen() {
    HMENU m=CreatePopupMenu();
    if(!m) return false;
    auto keys=screens;
    AppendMenuW(m,MF_STRING|(p.display.empty()?MF_CHECKED:0),1,tr(L"Всегда основной",L"Follow primary"));
    for(size_t j=0;j<keys.size();++j) {
        auto &s=keys[j];
        wstring str=tr(L"Экран ",L"Screen ")+std::to_wstring(j+1)+L"    "+
            std::to_wstring(s.rect.right-s.rect.left)+L" × "+std::to_wstring(s.rect.bottom-s.rect.top)+
            L"    "+std::to_wstring(int(s.scale*100+.5f))+L"%";
        AppendMenuW(m,MF_STRING|(s.key==p.display?MF_CHECKED:0),UINT(j+2),str.c_str());
    }
    POINT pt{}; GetCursorPos(&pt);
    int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWnd,nullptr);
    DestroyMenu(m);
    if(id<1||id>int(keys.size()+1)) return false;
    p.display=id==1?L"":keys[id-2].key;
    stale=true;
    return true;
}
}
