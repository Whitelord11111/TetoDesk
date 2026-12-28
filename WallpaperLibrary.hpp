#pragma once
#include <map>
#include <cerrno>

// Only paths are persistent. Preview and desktop keep their own decoder slots.
namespace wallLib {
constexpr int perPage = 8;
constexpr int deskSlot = BG_SLOTS;
inline bool visible = false;
inline int first = 0;
inline wstring storeFile;
inline bool readOnly = false;
struct PathLess {
    bool operator()(const wstring &a, const wstring &b) const {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    }
};
inline vector<wstring> files;
inline std::map<wstring,int,PathLess> index;
inline int size() { return int(files.size()); }
inline int find(const wstring &path) {
    auto it=index.find(path);
    return it==index.end() ? -1 : it->second;
}
inline int pageStart(int pos) { return max(0,pos)/perPage*perPage; }
inline void reveal() { first=pageStart(find(p.custom)); }
inline bool selectedOnDesk() {
    return p.bg==CUSTOM_BG && (p.applied.empty() || p.applied==p.custom);
}
inline int desktopSlot() {
    return p.bg==CUSTOM_BG && !selectedOnDesk() ? deskSlot : p.bg;
}
inline const wstring &pathFor(int slot) { return slot==deskSlot ? p.applied : p.custom; }
inline void apply() {
    p.bg=choice;
    p.applied=choice==CUSTOM_BG ? p.custom : L"";
    p.resolveScene=0;
}
inline int current() { return choice<CUSTOM_BG ? choice : BUILTIN_BG+max(0,find(p.custom)); }
inline int total() { return BUILTIN_BG+size(); }
inline bool append(const wstring &file) {
    if(file.empty() || file.find_first_of(L"\r\n")!=wstring::npos ||
       (!isImageFile(file) && !isVideoFile(file)) || !index.emplace(file,size()).second) return false;
    files.push_back(file);
    return true;
}
inline bool persist(int except=-1) {
    if(readOnly) return false;
    if(storeFile.empty()) return testing;
    // UTF-16LE with BOM, one Windows path per line. A failed write keeps the previous list.
    const wstring tmp=storeFile+L".tmp";
    FILE *f=_wfopen(tmp.c_str(),L"wb");
    if(!f) return false;
    auto write=[&](const wchar_t *s,size_t n){return fwrite(s,sizeof(wchar_t),n,f)==n;};
    bool ok=write(L"\xfeff",1);
    for(int i=0;ok && i<size();++i)
        if(i!=except) ok=write(files[i].data(),files[i].size()) && write(L"\r\n",2);
    if(fclose(f)!=0) ok=false;
    if(ok && MoveFileExW(tmp.c_str(),storeFile.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(tmp.c_str());
    return false;
}
inline bool open(const wstring &path) {
    storeFile=path; readOnly=false; files.clear(); index.clear(); visible=false; first=0;
    FILE *f=_wfopen(path.c_str(),L"rb");
    if(!f) {
        readOnly=errno!=ENOENT;
        // A pre-library profile has only one path. Migrate it on the next change.
        append(p.custom);
    } else {
        wchar_t ch=0;
        bool ok=fread(&ch,2,1,f)==1 && ch==0xfeff;
        wstring line;
        wchar_t block[4096];
        size_t n;
        while(ok && (n=fread(block,1,sizeof(block),f))!=0) {
            if(n%2) {ok=false;break;}
            for(size_t j=0;j<n/2;++j) {
                if(block[j]==L'\n') {append(line);line.clear();}
                else if(!block[j] || line.size()>32767) {ok=false;break;}
                else if(block[j]!=L'\r') line+=block[j];
            }
        }
        readOnly=!ok || ferror(f);
        fclose(f);
        if(readOnly) append(p.custom);
        else {
            append(line);
            // An empty saved list is authoritative, even if a stale INI still names a removed file.
            int pos=find(p.custom);
            if(pos<0 && p.bg==CUSTOM_BG) p.bg=0;
            p.custom=pos>=0 ? files[pos] : files.empty()?L"":files.front();
            if(pos<0) p.resolveScene=0;
        }
    }
    p.applied=p.bg==CUSTOM_BG ? p.custom : L"";
    reveal();
    return !readOnly;
}
inline bool saveAdded(int oldCount) {
    if(oldCount==size() || persist()) return true;
    while(size()>oldCount) {index.erase(files.back());files.pop_back();}
    return false;
}
inline bool erase(int pos) {
    if(pos<0 || pos>=size() || !persist(pos)) return false;
    index.erase(files[pos]);files.erase(files.begin()+pos);
    for(int i=pos;i<size();++i) index[files[i]]=i;
    first=min(first,pageStart(size()-1));
    if(files.empty()) visible=false;
    return true;
}
} // namespace wallLib
