#pragma once
namespace mixMemory {
inline std::mutex iniLock;
inline wstring normalize(wstring s){
    if(!s.empty())CharLowerBuffW(s.data(),DWORD(s.size()));
    return s;
}
inline wstring file(){return !testing && !folder.empty()?folder+L"\\mixer.ini":L"";}
inline int read(const wstring &path,const wstring &app){
    if(path.empty() || app.empty())return -1;
    std::lock_guard<std::mutex> guard(iniLock);
    int v=int(GetPrivateProfileIntW(L"LastLevel",agenda::pack(normalize(app)).c_str(),101,path.c_str()));
    return v>=0 && v<=100?v:-1;
}
inline bool save(const wstring &path,const wstring &app,int level){
    std::lock_guard<std::mutex> guard(iniLock);
    return !path.empty() && !app.empty() && level>=0 && level<=100 &&
        WritePrivateProfileStringW(L"LastLevel",agenda::pack(normalize(app)).c_str(),num(level).c_str(),path.c_str());
}
}
