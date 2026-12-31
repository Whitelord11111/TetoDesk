#pragma once

// Enabled only in the support build. Reports stay on disk until the user shares them.
namespace diagnostics {
enum class Phase {
    Startup, Preferences, StartupHealth, StudioStart, MessageLoop, Tick,
    ForegroundScan, DesktopLayout, Wallpaper, VideoSync, VideoPresent,
    StudioPaint, ShellOrder, TaskbarSync, PopupSync, WidgetDraw, EffectDraw,
    CompositionCommit, CompositionRecover, IdleGraphics, GraphicsTrim, AudioPoll,
    SystemPoll, SlowTasks, IslandUpdate, DockUpdate, PointerSnapshot,
    Shutdown, ShutdownWorkers, ShutdownDesktop, SmokeTest
};

#ifdef TETO_DIAGNOSTIC
constexpr UINT probeMessage = WM_APP + 141;
constexpr Ticks hangAfter = 5000;
constexpr unsigned maxLines = 512;
inline HANDLE report = INVALID_HANDLE_VALUE, stopEvent = nullptr, worker = nullptr;
inline wstring reportPath;
using OnHangReport = void (*)(const wstring &);
inline std::atomic<OnHangReport> onHang{nullptr};
inline std::atomic<HWND> studio{nullptr};
inline std::atomic<Phase> phase{Phase::Startup};
inline std::atomic<unsigned> acknowledged{0}, lines{0};
inline std::atomic<int> bootMarker{-1};
inline Ticks started = 0;

inline const char *phaseName(Phase value) {
    switch (value) {
    case Phase::Startup: return "startup";
    case Phase::Preferences: return "read_preferences";
    case Phase::StartupHealth: return "write_boot_health";
    case Phase::StudioStart: return "start_studio";
    case Phase::MessageLoop: return "message_loop";
    case Phase::Tick: return "desktop_tick";
    case Phase::ForegroundScan: return "inspect_foreground";
    case Phase::DesktopLayout: return "update_desktop";
    case Phase::Wallpaper: return "set_wallpaper";
    case Phase::VideoSync: return "sync_video_players";
    case Phase::VideoPresent: return "present_video";
    case Phase::StudioPaint: return "paint_studio";
    case Phase::ShellOrder: return "repair_desktop_z_order";
    case Phase::TaskbarSync: return "sync_windows_taskbar";
    case Phase::PopupSync: return "read_popup_snapshots";
    case Phase::WidgetDraw: return "paint_widget";
    case Phase::EffectDraw: return "draw_wallpaper_effect";
    case Phase::CompositionCommit: return "commit_directcomposition";
    case Phase::CompositionRecover: return "recover_directcomposition";
    case Phase::IdleGraphics: return "release_idle_graphics";
    case Phase::GraphicsTrim: return "trim_dxgi";
    case Phase::AudioPoll: return "poll_audio_worker";
    case Phase::SystemPoll: return "sample_system_load";
    case Phase::SlowTasks: return "desktop_periodic_tasks";
    case Phase::IslandUpdate: return "update_island";
    case Phase::DockUpdate: return "update_dock";
    case Phase::PointerSnapshot: return "publish_mouse_targets";
    case Phase::Shutdown: return "shutdown";
    case Phase::ShutdownWorkers: return "stop_services";
    case Phase::ShutdownDesktop: return "release_desktop";
    case Phase::SmokeTest: return "watchdog_self_test";
    }
    return "unknown";
}

inline void setPhase(Phase value) { phase.store(value, std::memory_order_relaxed); }

struct Scope {
    Phase previous;
    explicit Scope(Phase next) : previous(phase.exchange(next, std::memory_order_relaxed)) {}
    ~Scope() { setPhase(previous); }
};

inline void line(const char *event, const char *details = "", bool critical = false) {
    if (report == INVALID_HANDLE_VALUE || (!critical && lines.fetch_add(1) >= maxLines)) return;
    SYSTEMTIME time{};
    GetSystemTime(&time);
    Ticks elapsed = GetTickCount64() - started;
    char entry[512]{};
    int count = snprintf(entry, sizeof(entry), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ +%llums %s phase=%s %s\r\n",
                         time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
                         time.wMilliseconds, elapsed, event,
                         phaseName(phase.load(std::memory_order_relaxed)), details);
    if (count > 0) {
        DWORD written = 0;
        WriteFile(report, entry, DWORD(min(count, int(sizeof(entry) - 1))), &written, nullptr);
    }
}

inline void resources(const char *event, Ticks waitMs = 0, bool critical = false) {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    char info[180]{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory),
                             sizeof(memory))) {
        snprintf(info, sizeof(info), "wait_ms=%llu working_set_mib=%llu private_commit_mib=%llu",
                 waitMs, Ticks(memory.WorkingSetSize / 1048576), Ticks(memory.PrivateUsage / 1048576));
    } else {
        snprintf(info, sizeof(info), "wait_ms=%llu memory_sample=unavailable", waitMs);
    }
    line(event, info, critical);
}

inline DWORD WINAPI watch(void *) {
    unsigned token = 0, pending = 0;
    HWND lastWindow = nullptr;
    auto lastPhase = phase.load();
    Ticks waitingFrom = GetTickCount64(), nextSample = waitingFrom;
    bool reported = false;
    int seenBootMarker = -1;
    while (WaitForSingleObject(stopEvent, 500) == WAIT_TIMEOUT) {
        Ticks n = GetTickCount64();
        HWND window = studio.load();
        Phase current = phase.load();
        bool responsive = window ? (pending && acknowledged.load() == pending) : current != lastPhase;
        if (window != lastWindow || responsive) {
            if (reported) resources("ui_resumed", n - waitingFrom);
            waitingFrom = n;
            pending = 0;
            reported = false;
        }
        lastWindow = window;
        lastPhase = current;

        if (window && !pending) {
            if (++token == 0) ++token;
            // Keep an outstanding probe even if Windows rejects the post, so a failed
            // message queue or startup HWND is visible in the report.
            pending = token;
            PostMessageW(window, probeMessage, WPARAM(token), 0);
        }

        if (!reported && n - waitingFrom >= hangAfter) {
            resources(window ? "ui_unresponsive" : "phase_stalled", n - waitingFrom, true);
            reported = true;
            if (auto callback = onHang.load()) callback(reportPath);
        }

        int marker = bootMarker.load(std::memory_order_relaxed);
        if (marker != seenBootMarker) {
            line(marker == 1 ? "boot_health_saved" : "boot_health_write_failed");
            seenBootMarker = marker;
        }
        if (n < started + 60000 && n >= nextSample) {
            nextSample = n + 2000;
            if (!reported) resources("startup_sample", n - waitingFrom);
        }
    }
    return 0;
}

inline bool start(const wstring &executable) {
    SYSTEMTIME time{};
    GetSystemTime(&time);
    wchar_t file[108]{};
    swprintf(file, 108, L"TetoDesk-diagnostics-%04u%02u%02u-%02u%02u%02u-%lu.txt",
             time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
             GetCurrentProcessId());
    size_t slash = executable.find_last_of(L"\\/");
    if (slash != wstring::npos) {
        auto path = executable.substr(0, slash + 1) + file;
        report = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                             CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (report != INVALID_HANDLE_VALUE) reportPath = std::move(path);
    }
    if (report == INVALID_HANDLE_VALUE) {
        wchar_t temp[MAX_PATH]{};
        DWORD length = GetTempPathW(MAX_PATH, temp);
        if (!length || length >= MAX_PATH) return false;
        auto path = wstring(temp, length) + file;
        report = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                             CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (report != INVALID_HANDLE_VALUE) reportPath = std::move(path);
        if (report == INVALID_HANDLE_VALUE) return false;
    }
    started = GetTickCount64();
    char info[128]{};
    snprintf(info, sizeof(info), "TetoDesk %ls diagnostic build revision=2 pid=%lu", APP_VERSION, GetCurrentProcessId());
    line("run_started", info, true);
    stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stopEvent) worker = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr);
    if (!worker) line("watchdog_start_failed", "", true);
    return worker != nullptr;
}

inline void config(bool safe, int scene, int effect, bool eco, int width, int height, int fps, DWORD build) {
    char info[180]{};
    snprintf(info, sizeof(info), "safe=%d scene_slot=%d effect=%d eco=%d resolution=%dx%d fps=%d windows_build=%lu",
             safe, scene, effect, eco, width, height, fps, build);
    line("desktop_config", info);
}

inline void bootHealth(bool saved) { bootMarker.store(saved ? 1 : 0, std::memory_order_relaxed); }
inline void setWindow(HWND h) { studio.store(h); }
inline void ack(WPARAM value) { acknowledged.store(unsigned(value)); }

inline void exception(DWORD code) {
    char info[48]{};
    snprintf(info, sizeof(info), "exception_code=0x%08lX", code);
    line("unhandled_exception", info, true);
}

inline void finish(int exitCode) {
    if (worker) {
        SetEvent(stopEvent);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
        worker = nullptr;
    }
    if (stopEvent) {
        CloseHandle(stopEvent);
        stopEvent = nullptr;
    }
    if (report != INVALID_HANDLE_VALUE) {
        char info[32]{};
        snprintf(info, sizeof(info), "exit_code=%d", exitCode);
        line("run_finished", info, true);
        CloseHandle(report);
        report = INVALID_HANDLE_VALUE;
    }
}

#else
struct Scope { explicit Scope(Phase) {} };
inline void setPhase(Phase) {}
inline void bootHealth(bool) {}
#endif
}
