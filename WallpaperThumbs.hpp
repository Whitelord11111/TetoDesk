#pragma once
#include <mutex>

inline Pic extractVideoPoster(const wstring &path,int maxDim);
inline wstring videoCachePathFor(const wstring &srcPath);

namespace wallLib {
// The UI owns evictions. One worker publishes at most one small bitmap per visible card.
struct Thumbnails {
    struct Card { wstring path; Pic image; bool ready=false; };
    Card cards[perPage];
    std::mutex lock;
    HANDLE wake=nullptr, thread=nullptr;
    HWND target=nullptr;
    unsigned generation=0;
    bool stopping=false;

    static Pic decode(const wstring &file) {
        if (isVideoFile(file)) {
            if (!isGifFile(file)) {
                auto cached=videoCachePathFor(file);
                if (!cached.empty() && PathFileExistsW(cached.c_str())) return extractVideoPoster(cached,352);
            }
            return extractVideoPoster(file,352);
        }
        return loadImageWic(file,352);
    }
    static DWORD WINAPI run(void *arg) {
        auto &self=*static_cast<Thumbnails*>(arg);
        HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        while (WaitForSingleObject(self.wake,INFINITE)==WAIT_OBJECT_0) {
            bool done=false;
            for(int i=0;i<perPage;++i) {
                unsigned stamp;
                wstring file;
                {
                    std::lock_guard<std::mutex> g(self.lock);
                    if(self.stopping){done=true;break;}
                    if(self.cards[i].ready || self.cards[i].path.empty()) continue;
                    file=self.cards[i].path;
                    stamp=self.generation;
                }
                auto image=decode(file);
                {
                    std::lock_guard<std::mutex> g(self.lock);
                    if(stamp!=self.generation) break;
                    self.cards[i].image=std::move(image);
                    self.cards[i].ready=true;
                    if(self.target) InvalidateRect(self.target,nullptr,FALSE);
                }
            }
            if(done) break;
        }
        if(SUCCEEDED(com)) CoUninitialize();
        return 0;
    }
    void request(HWND window,int start,int count=perPage) {
        std::lock_guard<std::mutex> g(lock);
        target=window;
        bool changed=false;
        for(int i=0;i<perPage;++i) {
            int pos=start+i;
            if(i>=count || pos<0 || pos>=size()) {
                if(!cards[i].path.empty()) {cards[i]=Card{};changed=true;}
            } else if(cards[i].path!=files[pos]) {
                cards[i]=Card{files[pos],{},false};
                changed=true;
            }
        }
        if(!changed && thread) return;
        ++generation;
        if(!wake) wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!thread && wake) {
            stopping=false;
            thread=CreateThread(nullptr,0,run,this,0,nullptr);
            if(thread) SetThreadPriority(thread,THREAD_PRIORITY_BELOW_NORMAL);
        }
        if(thread) SetEvent(wake);
    }
    Bitmap *get(int i,bool &ready) {
        std::lock_guard<std::mutex> g(lock);
        ready=cards[i].ready;
        return cards[i].image.get();
    }
    void clear() {
        std::lock_guard<std::mutex> g(lock);
        ++generation;target=nullptr;
        for(auto &c:cards)c=Card{};
    }
    void stop() {
        clear();
        if(thread) {
            {std::lock_guard<std::mutex> g(lock);stopping=true;}
            SetEvent(wake);
            WaitForSingleObject(thread,INFINITE);
            CloseHandle(thread);thread=nullptr;
        }
        if(wake){CloseHandle(wake);wake=nullptr;}
    }
};
inline Thumbnails thumbs;
} // namespace wallLib
