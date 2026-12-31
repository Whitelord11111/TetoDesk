#pragma once
#include <taskschd.h>
#include <sddl.h>
#include <wtsapi32.h>

// The logon task is opt-in. Never replace another install's task or edit global policies.
namespace loginStart {
enum class Mode { none, normal, early, both, unavailable, anotherCopy };
inline Mode mode=Mode::none;
inline long long sinceLogin=-1;
inline Ticks initMs=0;
inline bool fromLogin=false;

inline void measure() {
    if (!fromLogin || sinceLogin>=0) return;
    LPWSTR raw=nullptr; DWORD bytes=0;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE,WTS_CURRENT_SESSION,WTSSessionInfo,&raw,&bytes)) {
        auto q=reinterpret_cast<WTSINFOW*>(raw);
        FILETIME created{},end{},kernel{},user{};
        if (bytes>=sizeof(*q) && q->LogonTime.QuadPart>0 &&
            GetProcessTimes(GetCurrentProcess(),&created,&end,&kernel,&user)) {
            ULARGE_INTEGER ft{}; ft.HighPart=created.dwHighDateTime; ft.LowPart=created.dwLowDateTime;
            if (ft.QuadPart>=ULONGLONG(q->LogonTime.QuadPart))
                sinceLogin=(ft.QuadPart-q->LogonTime.QuadPart)/10000000;
        }
        WTSFreeMemory(raw);
    }
}
enum class State { absent, ours, other, error };
inline State runEntry(int change=-1, bool force=false, wstring *otherOut=nullptr) {
    HKEY key{};
    LONG err=RegOpenKeyExW(HKEY_CURRENT_USER,autoKey,0,KEY_QUERY_VALUE|(change>=0?KEY_SET_VALUE:0),&key);
    if(err==ERROR_FILE_NOT_FOUND && change!=1) return State::absent;
    if(err==ERROR_FILE_NOT_FOUND && change==1)
        err=RegCreateKeyExW(HKEY_CURRENT_USER,autoKey,0,nullptr,0,KEY_QUERY_VALUE|KEY_SET_VALUE,nullptr,&key,nullptr);
    if(err!=ERROR_SUCCESS) return State::error;
    wstring cmd=L"\""+exe+L"\" --login";
    wchar_t text[2049]{}; DWORD type=0,len=sizeof(text)-sizeof(wchar_t);
    err=RegQueryValueExW(key,L"TetoDesk",nullptr,&type,reinterpret_cast<BYTE*>(text),&len);
    State state=err==ERROR_FILE_NOT_FOUND ? State::absent : err!=ERROR_SUCCESS ? State::error :
                type==REG_SZ&&!_wcsicmp(text,cmd.c_str()) ? State::ours : State::other;
    if(state==State::other && otherOut && type==REG_SZ && text[0]) *otherOut=text;
    if(change==1 && (state==State::absent || (force && state==State::other)))
        state=RegSetValueExW(key,L"TetoDesk",0,REG_SZ,reinterpret_cast<const BYTE*>(cmd.c_str()),
                 DWORD((cmd.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS ? State::ours : State::error;
    if(change==0 && (state==State::ours || (force && state==State::other)))
        state=RegDeleteValueW(key,L"TetoDesk")==ERROR_SUCCESS ? State::absent : State::error;
    RegCloseKey(key);
    return state;
}
struct Str {
    BSTR data;
    explicit Str(const wchar_t *s=nullptr):data(s?SysAllocString(s):nullptr){}
    Str(const Str&)=delete;
    ~Str(){SysFreeString(data);}
    operator BSTR() const {return data;}
};
inline wstring sid() {
    HANDLE token=nullptr; DWORD bytes=0;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) return {};
    GetTokenInformation(token,TokenUser,nullptr,0,&bytes);
    vector<BYTE> buf(bytes);
    LPWSTR name=nullptr; wstring s;
    if(bytes && GetTokenInformation(token,TokenUser,buf.data(),bytes,&bytes) &&
       ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid,&name)){
        s=name; LocalFree(name);
    }
    CloseHandle(token);
    return s;
}
inline State task(int change=-1, bool force=false, wstring *otherOut=nullptr) {
    wstring id=sid();
    if(id.empty()) return State::error;
    Str root(L"\\"),name((L"TetoDesk.Login."+id).c_str()),user(id.c_str()),file(exe.c_str()),args(L"--login"),zero(L"PT0S");
    VARIANT empty{},who{}; who.vt=VT_BSTR; who.bstrVal=user;
    Ref<ITaskService> svc; Ref<ITaskFolder> dir; Ref<IRegisteredTask> current;
    if(FAILED(CoCreateInstance(__uuidof(TaskScheduler),nullptr,CLSCTX_INPROC_SERVER,__uuidof(ITaskService),svc.out())) ||
       FAILED(svc->Connect(empty,empty,empty,empty)) || FAILED(svc->GetFolder(root,dir.put()))) return State::error;
    HRESULT hr=dir->GetTask(name,current.put());
    Ref<ITaskDefinition> def;
    Ref<IActionCollection> actions; Ref<IAction> a; Ref<IExecAction> exec;
    if(SUCCEEDED(hr)) {
        LONG count=0; Str path,params;
        bool isOurs = SUCCEEDED(current->get_Definition(def.put())) && SUCCEEDED(def->get_Actions(actions.put())) &&
           SUCCEEDED(actions->get_Count(&count)) && count==1 && SUCCEEDED(actions->get_Item(1,a.put())) &&
           SUCCEEDED(a->QueryInterface(__uuidof(IExecAction),exec.out())) &&
           SUCCEEDED(exec->get_Path(&path.data)) && SUCCEEDED(exec->get_Arguments(&params.data)) &&
           path.data && params.data && !_wcsicmp(path,exe.c_str()) && !wcscmp(params,L"--login");
        if(!isOurs) {
            if(otherOut && path.data && path.data[0]) *otherOut=path.data;
            if(!force) return State::other;
            if(change==0) return SUCCEEDED(dir->DeleteTask(name,0)) ? State::absent : State::error;
            if(change!=1) return State::other;
            def.clear(); actions.clear(); a.clear(); exec.clear(); current.clear();
        } else {
            if(change==0) return SUCCEEDED(dir->DeleteTask(name,0)) ? State::absent : State::error;
            VARIANT_BOOL enabled=VARIANT_FALSE;
            if(FAILED(current->get_Enabled(&enabled)) || !enabled) return State::error;
            return State::ours;
        }
    } else if(hr!=HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) && hr!=HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)) {
        return State::error;
    } else if(change!=1) {
        return State::absent;
    }
    Ref<IPrincipal> principal; Ref<ITaskSettings> opts; Ref<ITriggerCollection> triggers; Ref<ITrigger> trig; Ref<ILogonTrigger> login;
    if(FAILED(svc->NewTask(0,def.put())) || FAILED(def->get_Principal(principal.put())) ||
       FAILED(principal->put_UserId(user)) || FAILED(principal->put_RunLevel(TASK_RUNLEVEL_LUA)) ||
       FAILED(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN)) ||
       FAILED(def->get_Settings(opts.put())) || FAILED(opts->put_DisallowStartIfOnBatteries(VARIANT_FALSE)) ||
       FAILED(opts->put_StopIfGoingOnBatteries(VARIANT_FALSE)) || FAILED(opts->put_ExecutionTimeLimit(zero)) ||
       FAILED(def->get_Triggers(triggers.put())) || FAILED(triggers->Create(TASK_TRIGGER_LOGON,trig.put())) ||
       FAILED(trig->QueryInterface(__uuidof(ILogonTrigger),login.out())) || FAILED(login->put_UserId(user)) ||
       FAILED(def->get_Actions(actions.put())) || FAILED(actions->Create(TASK_ACTION_EXEC,a.put())) ||
       FAILED(a->QueryInterface(__uuidof(IExecAction),exec.out())) || FAILED(exec->put_Path(file)) ||
       FAILED(exec->put_Arguments(args))) return State::error;
    LONG flags = force ? TASK_CREATE_OR_UPDATE : TASK_CREATE;
    return SUCCEEDED(dir->RegisterTaskDefinition(name,def.v,flags,who,empty,TASK_LOGON_INTERACTIVE_TOKEN,
                     empty,current.put())) ? State::ours : State::error;
}
inline wstring otherCopyTarget() {
    wstring out;
    if(task(-1,false,&out)==State::other && !out.empty()) return out;
    out.clear();
    if(runEntry(-1,false,&out)==State::other && !out.empty()) return out;
    return {};
}
inline bool refresh() {
    if(testing) return false;
    auto r=runEntry(),t=task();
    mode=t==State::ours?(r==State::ours?Mode::both:Mode::early):
         r==State::ours?Mode::normal:(t==State::other||r==State::other)?Mode::anotherCopy:
         (t==State::error||r==State::error)?Mode::unavailable:Mode::none;
    return mode==Mode::normal || mode==Mode::early || mode==Mode::both;
}
inline bool change(Mode want, bool forceTakeover=false) {
    if(testing) return false;
    auto r=runEntry(),t=task();
    auto canEdit=[&](State st){ return st==State::ours || st==State::absent || (forceTakeover && st==State::other); };
    if(want==Mode::none) {
        if(t==State::ours || (forceTakeover && t==State::other)) task(0,forceTakeover);
        if(r==State::ours || (forceTakeover && r==State::other)) runEntry(0,forceTakeover);
    } else if(want==Mode::early && canEdit(r) && task(1,forceTakeover)==State::ours) {
        if((r==State::ours || (forceTakeover && r==State::other)) &&
           runEntry(0,forceTakeover)!=State::absent && t==State::absent) task(0,forceTakeover);
    } else if(want==Mode::normal && canEdit(t) && runEntry(1,forceTakeover)==State::ours) {
        if((t==State::ours || (forceTakeover && t==State::other)) &&
           task(0,forceTakeover)!=State::absent && r==State::absent) runEntry(0,forceTakeover);
    }
    autoStart=refresh();
    return mode==want;
}
}
