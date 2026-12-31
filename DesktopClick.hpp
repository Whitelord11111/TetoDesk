#pragma once
#include <oleacc.h>

// The existing mouse thread only claims a right-button pair on the shell
// desktop. Never put a transparent input window over Explorer or icons.
namespace deskClick {
constexpr UINT message = WM_APP + 117;

struct SurfaceIds {
    HWND view = nullptr, root = nullptr, wall = nullptr, effects = nullptr, worker = nullptr;
    bool matches(HWND hit, HWND list) const {
        return view && root && hit &&
               (hit == view || hit == list || hit == root || hit == wall || hit == effects || hit == worker);
    }
};
inline SurfaceIds current() {
    if (!defView || !IsWindow(defView)) return {};
    return {defView, GetAncestor(defView, GA_ROOT), tiles[WALL].handle, tiles[FX].handle, workerW};
}
inline HWND listOf(HWND view) {
    return view ? FindWindowExW(view,nullptr,L"SysListView32",nullptr) : nullptr;
}

// Use the system list's accessibility provider. An item, label, unknown
// result or busy provider must all leave Explorer in charge of the click.
inline bool blankList(HWND list, POINT pt) {
    using GetObjectFn = HRESULT (WINAPI *)(HWND,DWORD,REFIID,void **);
    static HMODULE lib = LoadLibraryExW(L"oleacc.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto get = lib ? reinterpret_cast<GetObjectFn>(GetProcAddress(lib,"AccessibleObjectFromWindow")) : nullptr;
    IAccessible *acc = nullptr;
    if (!get || FAILED(get(list,OBJID_CLIENT,IID_PPV_ARGS(&acc))) || !acc) return false;
    VARIANT child{};
    HRESULT hr = acc->accHitTest(pt.x,pt.y,&child);
    bool background = hr == S_OK && child.vt == VT_I4 && child.lVal == CHILDID_SELF;
    VariantClear(&child);
    acc->Release();
    return background;
}

// Cache only a completed hit test for the exact pointer position. When the
// accessibility provider is busy, Explorer receives the click normally.
struct Check {
    HWND list;
    POINT pt;
    static inline SRWLOCK lock = SRWLOCK_INIT;
    static inline bool busy = false;
    static inline HWND cachedList = nullptr;
    static inline POINT cachedPoint{};
    static inline Ticks testedAt = 0;
    static inline bool cachedBlank = false;

    static DWORD WINAPI run(void *param) {
        std::unique_ptr<Check> job(static_cast<Check *>(param));
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        bool blank = (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) && blankList(job->list, job->pt);
        if (SUCCEEDED(hr)) CoUninitialize();
        AcquireSRWLockExclusive(&lock);
        cachedList = job->list;
        cachedPoint = job->pt;
        testedAt = now();
        cachedBlank = blank;
        busy = false;
        ReleaseSRWLockExclusive(&lock);
        return 0;
    }

    static bool empty(HWND list, POINT pt) {
        if (!TryAcquireSRWLockExclusive(&lock)) return false;
        const bool current = cachedList == list && pt.x == cachedPoint.x &&
                             pt.y == cachedPoint.y && now() - testedAt <= 400;
        const bool blank = current && cachedBlank;
        const bool start = !current && !busy;
        if (start) busy = true;
        ReleaseSRWLockExclusive(&lock);
        if (start) {
            auto *job = new(std::nothrow) Check{list, pt};
            if (!job || !QueueUserWorkItem(run, job, WT_EXECUTEDEFAULT)) {
                delete job;
                AcquireSRWLockExclusive(&lock);
                busy = false;
                ReleaseSRWLockExclusive(&lock);
            }
        }
        return blank;
    }
};

inline bool accepts(const SurfaceIds &ids, POINT pt) {
    if (!ids.view || !IsWindowVisible(ids.view) || GetAncestor(ids.view,GA_ROOT)!=ids.root) return false;
    HWND hit = WindowFromPoint(pt);
    HWND list = listOf(ids.view);
    if (!ids.matches(hit,list)) return false;
    GUITHREADINFO info{sizeof(info)};
    if (!GetGUIThreadInfo(0,&info) || info.hwndCapture ||
        (info.flags & (GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE))) return false;
    if (!list || !IsWindowVisible(list)) return true;
    return Check::empty(list,pt);
}

struct Press {
    HWND view = nullptr;
    POINT start{};
    bool isClick(HWND current, POINT end) const {
        return view && view==current &&
               abs(end.x-start.x)<=max(4,GetSystemMetrics(SM_CXDRAG)) &&
               abs(end.y-start.y)<=max(4,GetSystemMetrics(SM_CYDRAG));
    }
};
inline bool modified() {
    for(int key : {VK_SHIFT,VK_CONTROL,VK_MENU,VK_LWIN,VK_RWIN,VK_LBUTTON,VK_MBUTTON})
        if (GetAsyncKeyState(key)&0x8000) return true;
    return false;
}
inline void windowsMenu(HWND view, POINT pt) {
    if (!view || view!=defView || !IsWindow(view)) return;
    HWND list=listOf(view);
    HWND target=list && IsWindowVisible(list) ? list : view;
    SetForegroundWindow(GetAncestor(view,GA_ROOT));
    PostMessageW(target,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(target),MAKELPARAM(pt.x,pt.y));
}
} // namespace deskClick
