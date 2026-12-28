#pragma once
#include <netlistmgr.h>
namespace quick {
constexpr UINT ready=WM_APP+86;
struct Channel {
    wstring key,name;
    int volume=0;
    bool muted=false;
    int saved=-1;
    bool active=false;
};
struct Data {
    bool loaded=false, audio=false, sessions=false, network=false, changed=true;
    int connectivity=0;
    Channel master;
    vector<Channel> apps;
    vector<wstring> names;
};
enum class Op {Refresh, Level, Mute};
struct Job {
    unsigned seq=0;
    bool network=false,apps=true;
    Op op=Op::Refresh;
    wstring key;
    int value=0;
    bool save=false;
    wstring device;
};
int pct(float f){return std::isfinite(f)?clamp(int(lroundf(100*f)),0,100):0;}
void group(Data &data,Channel item){
    for(auto &old:data.apps)if(old.key==item.key){
        bool allMuted=old.muted && item.muted;
        if(!old.active && item.active){item.saved=old.saved;old=item;}
        old.muted=allMuted;
        return;
    }
    item.saved=mixMemory::read(mixMemory::file(),item.key);
    data.apps.push_back(std::move(item));
}
void readNetwork(Data &data){
    Ref<INetworkListManager> manager;
    if(FAILED(CoCreateInstance(__uuidof(NetworkListManager),nullptr,CLSCTX_ALL,__uuidof(INetworkListManager),manager.out())))return;
    NLM_CONNECTIVITY flags{};
    if(FAILED(manager->GetConnectivity(&flags)))return;
    data.network=true;data.connectivity=int(flags);
    Ref<IEnumNetworks> list;
    if(FAILED(manager->GetNetworks(NLM_ENUM_NETWORK_CONNECTED,list.put())))return;
    for(int i=0;i<32;i++){
        Ref<INetwork> net;ULONG read=0;
        if(list->Next(1,net.put(),&read)!=S_OK || !net || read!=1)break;
        BSTR name=nullptr;
        if(SUCCEEDED(net->GetName(&name)) && name && *name)data.names.emplace_back(name,SysStringLen(name));
        SysFreeString(name);
    }
}
void readAudio(Data &data,const Job &job){
    Ref<IMMDeviceEnumerator> devices; Ref<IMMDevice> device; Ref<IAudioEndpointVolume> master;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),devices.out())) ||
       FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,device.put())) ||
       FAILED(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,master.out())))return;
    LPWSTR raw=nullptr;
    if(FAILED(device->GetId(&raw)) || !raw)return;
    data.master.key=raw;CoTaskMemFree(raw);
    bool write=job.op!=Op::Refresh && job.device==data.master.key;
    if(write && job.key.empty()){
        data.changed=SUCCEEDED(job.op==Op::Mute?master->SetMute(job.value!=0,nullptr):
                    master->SetMasterVolumeLevelScalar(job.value*.01f,nullptr));
    }
    float volume=0; BOOL mute=FALSE;
    if(SUCCEEDED(master->GetMasterVolumeLevelScalar(&volume)) && SUCCEEDED(master->GetMute(&mute))){
        data.master.volume=pct(volume);data.master.muted=!!mute;data.audio=true;
    }
    if(!job.apps)return;
    Ref<IAudioSessionManager2> manager;Ref<IAudioSessionEnumerator> list;int count=0;
    if(FAILED(device->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,manager.out())) ||
       FAILED(manager->GetSessionEnumerator(list.put())) || FAILED(list->GetCount(&count)))return;
    data.sessions=true;
    bool failed=false;
    for(int i=0;i<count;i++){
        Ref<IAudioSessionControl> base;Ref<IAudioSessionControl2> ctrl;Ref<ISimpleAudioVolume> vol;
        DWORD pid=0;AudioSessionState state{};
        if(FAILED(list->GetSession(i,base.put())) ||
           FAILED(base->QueryInterface(__uuidof(IAudioSessionControl2),ctrl.out())) ||
           FAILED(ctrl->GetState(&state)) || state==AudioSessionStateExpired ||
           ctrl->IsSystemSoundsSession()==S_OK || ctrl->GetProcessId(&pid)!=S_OK || !pid ||
           FAILED(ctrl->QueryInterface(__uuidof(ISimpleAudioVolume),vol.out())))continue;
        HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(!proc)continue;
        auto path=taskbar::imagePath(proc);CloseHandle(proc);
        if(path.empty())continue;
        Channel entry{mixMemory::normalize(path),baseName(path)};
        entry.active=state==AudioSessionStateActive;
        bool target=write && !job.key.empty() && entry.key==job.key;
        if(target){
            DWORD verify=0;
            if(ctrl->GetProcessId(&verify)!=S_OK || verify!=pid){failed=true;continue;}
            if(FAILED(job.op==Op::Mute?vol->SetMute(job.value!=0,nullptr):vol->SetMasterVolume(job.value*.01f,nullptr)))
                failed=true;
            else data.changed=true;
        }
        if(FAILED(vol->GetMasterVolume(&volume)) || FAILED(vol->GetMute(&mute)))continue;
        entry.volume=pct(volume);entry.muted=!!mute;
        group(data,std::move(entry));
    }
    if(failed)data.changed=false;
    for(auto &app:data.apps){
        if(data.changed && write && job.key==app.key && (job.save || (job.op==Op::Mute && job.value && app.saved<0))){
            if(mixMemory::save(mixMemory::file(),app.key,app.volume))app.saved=app.volume;
            else data.changed=false;
        }
    }
    std::sort(data.apps.begin(),data.apps.end(),[](auto &a,auto &b){return a.key<b.key;});
}
// The worker sleeps until the open panel requests a refresh. Never pass COM pointers to the UI.
struct Service {
    HANDLE wake=nullptr,thread=nullptr;
    HWND hwnd=nullptr;
    std::mutex lock;
    bool stop=false;
    unsigned revision=0,complete=0;
    vector<Job> queue;
    Data latest;
    void loop(){
        HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        for(;;){
            WaitForSingleObject(wake,INFINITE);
            for(;;){
                Job job;
                {
                    std::lock_guard<std::mutex> g(lock);
                    if(stop){if(SUCCEEDED(hr))CoUninitialize();return;}
                    if(queue.empty())break;
                    job=std::move(queue.front());queue.erase(queue.begin());
                }
                Data data;data.loaded=true;data.changed=job.op==Op::Refresh;
                if(SUCCEEDED(hr)){
                    if(job.network)readNetwork(data);
                    else readAudio(data,job);
                }
                {std::lock_guard<std::mutex> g(lock);
                    if(job.seq!=revision)continue;
                    latest=std::move(data);complete=job.seq;
                }
                PostMessageW(hwnd,ready,job.seq,0);
            }
        }
    }
    bool submit(HWND target,Job job,bool periodic=false){
        if(testing)return false;
        if(!thread){
            hwnd=target;
            if(!wake)wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if(!wake)return false;
            thread=CreateThread(nullptr,0,[](void *self)->DWORD{static_cast<Service*>(self)->loop();return 0;},this,0,nullptr);
            if(!thread)return false;
        }
        {std::lock_guard<std::mutex> g(lock);
            if(periodic && complete!=revision)return true;
            job.seq=++revision;
            if(!queue.empty() && (queue.back().op==Op::Refresh ||
                (job.op==Op::Level && queue.back().op==Op::Level && !queue.back().save &&
                 job.key==queue.back().key && job.device==queue.back().device)))queue.pop_back();
            queue.push_back(std::move(job));
        }
        SetEvent(wake);return true;
    }
    bool receive(Data &out,unsigned seq){
        std::lock_guard<std::mutex> g(lock);
        if(seq!=revision || complete!=seq)return false;
        out=latest;return true;
    }
    void end(){
        if(thread){
            {std::lock_guard<std::mutex> g(lock);stop=true;}
            SetEvent(wake);WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;
        }
        if(wake){CloseHandle(wake);wake=nullptr;}
    }
};
}
