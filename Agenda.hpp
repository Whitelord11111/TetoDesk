#pragma once
namespace agenda {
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
    return WritePrivateProfileStringW(group(dt).c_str(),num(dt.wDay).c_str(),
        value.empty()?nullptr:pack(value).c_str(),file.c_str())!=0;
}
inline wstring read(const wstring &file,SYSTEMTIME dt){
    wchar_t buf[1025]{};
    GetPrivateProfileStringW(group(dt).c_str(),num(dt.wDay).c_str(),L"",buf,1025,file.c_str());
    return unpack(buf);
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
