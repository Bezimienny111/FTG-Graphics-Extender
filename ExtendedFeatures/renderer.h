#pragma once
#include <windows.h>
#include <ddraw.h>

namespace Video {
enum class Renderer { DirectDraw, DX11, Vulkan };
inline Renderer requested = Renderer::DirectDraw;
inline Renderer active = Renderer::DirectDraw;
inline Renderer startup = Renderer::DirectDraw;
inline bool showFps = true;
inline bool presenting = false;

// Same 4 x 16 bytes in the DX11 constant buffer and Vulkan storage buffer.
struct MapParams {
    int x, y, width, height;
    int left, top, phase, flags;
    int screenWidth, screenHeight, offset, scale;
    int xMin, yMin, xMax, yMax;
};
// Two 16-pixel masks per Vulkan uint. DX11 stores the same words after each terrain row.
constexpr int SeaStride(int width) { return ((width + 31) / 32) * 2; }

constexpr int ZoneStride(int width) { return ((width + 3) / 4) * 2; }
constexpr UINT windBytes = 512 * 512 * sizeof(WORD);
inline int weatherWidth = 0, weatherHeight = 0;
inline bool gpuComposite = true, canComposite = false;
inline constexpr int composeFlag = 256;

struct Filter {
    MapParams params{};
    const WORD* reference{};
    const WORD* zones{};
    const WORD* wind{};
    DWORD generation{}, zoneGeneration{};
    const WORD* original{};
    DWORD originalGeneration{};

    int Stride() const { return wind ? ZoneStride(params.width) : SeaStride(params.width); }

    bool Fits(UINT w, UINT h) const {
        return reference && params.flags && params.width > 0 && params.height > 0 &&
            UINT(params.width) <= w + 128 && UINT(params.height) <= h + 128;
    }
};
inline thread_local Filter mapFilter;
inline bool directDraw16 = true;
inline bool preferMailbox = true;
// Consumed once by FTG's message loop, even when the FPS counter is hidden.
inline thread_local bool singlePlayerFrame = false;

struct FrameRate {
    ULONGLONG start = 0;
    ULONGLONG last = 0;
    unsigned frames = 0;
    unsigned fps = 0;

    void Tick() {
        if (!showFps) return;
        const ULONGLONG now = GetTickCount64();
        if (!last || now - last > 2000) {
            start = last = now;
            frames = fps = 0;
            return;
        }
        last = now;
        ++frames;
        const ULONGLONG elapsed = now - start;
        if (elapsed < 1000) return;
        fps = static_cast<unsigned>((frames * 1000ULL + elapsed / 2) / elapsed);
        start = now;
        frames = 0;
    }
};
inline FrameRate frameRate;

inline const char* Name(Renderer mode) {
    if (mode == Renderer::Vulkan) return "Vulkan";
    return mode == Renderer::DX11 ? "DX11" : "DirectDraw";
}

inline Renderer Parse(const wchar_t* value) {
    if (!_wcsicmp(value, L"Vulkan")) return Renderer::Vulkan;
    return !_wcsicmp(value, L"DX11") ? Renderer::DX11 : Renderer::DirectDraw;
}

constexpr Renderer Next(Renderer mode) {
    if (mode == Renderer::DirectDraw) return Renderer::DX11;
    return mode == Renderer::DX11 ? Renderer::Vulkan : Renderer::DirectDraw;
}

inline void Configure(const wchar_t* path) {
    wchar_t value[32]{};
    GetPrivateProfileStringW(L"Graphics", L"Renderer", L"DirectDraw", value, _countof(value), path);
    requested = startup = Parse(value);
    preferMailbox = GetPrivateProfileIntW(L"Graphics", L"VulkanMailbox", 1, path) == 1;
    directDraw16 = GetPrivateProfileIntW(L"Graphics", L"DirectDraw16", 1, path) == 1;
    gpuComposite = GetPrivateProfileIntW(L"Graphics", L"GpuComposite", 1, path) == 1;
    showFps = GetPrivateProfileIntW(L"Graphics", L"ShowFPS", 1, path) == 1;
}

inline bool Toggle(const wchar_t* path) {
    const auto next = Next(requested);
    const auto* value = next == Renderer::Vulkan ? L"Vulkan" :
                        next == Renderer::DX11 ? L"DX11" : L"DirectDraw";
    if (!WritePrivateProfileStringW(L"Graphics", L"Renderer", value, path)) return false;
    requested = next;
    return true;
}

using Log = void (*)(const char*, ...);

// Per-thread totals. The worker passes its elapsed time back with its completed
// image. No file writes or synchronization in the per-pixel paths.
struct MapTiming {
    struct Sample {
        LONGLONG total = 0;
        unsigned count = 0;
        void Add(LONGLONG elapsed) {
            total += elapsed;
            ++count;
        }
        double Average(double ms) const { return count ? ms * static_cast<double>(total) / count : 0.0; }
    };
    Sample native, overlay, background, present, afterMap, afterPresent, frameWait;
    Sample prepare, composite, fence, upload, acquire;
    unsigned zoneUploads = 0, originalUploads = 0, skippedLocks = 0;
    LONGLONG mapEnd = 0, presentEnd = 0;

    void Presented(LONGLONG began, LONGLONG finished) {
        if (mapEnd && began >= mapEnd) afterMap.Add(began - mapEnd);
        mapEnd = 0;
        present.Add(finished - began);
        presentEnd = finished;
    }
    DWORD start = 0;
    unsigned flags = 0, filters = 0;
    ULONGLONG threadStart = 0;

    static ULONGLONG ThreadTime() {
        FILETIME created{}, exited{}, kernel{}, user{};
        if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) return 0;
        const auto ticks = [](FILETIME t) {
            return (static_cast<ULONGLONG>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
        };
        return ticks(kernel) + ticks(user);
    }

    static LONGLONG Now() {
        LARGE_INTEGER time{};
        QueryPerformanceCounter(&time);
        return time.QuadPart;
    }

    void Record(unsigned options, LONGLONG began, LONGLONG copied, Log logger, unsigned gpu = 0) {
        const DWORD tick = GetTickCount();
        if (!start || flags != options || filters != gpu) {
            *this = {};
            start = tick;
            flags = options;
            filters = gpu;
            threadStart = ThreadTime();
        }
        native.Add(copied - began);
        if (presentEnd && began >= presentEnd) afterPresent.Add(began - presentEnd);
        presentEnd = 0;
        mapEnd = Now();
        overlay.Add(mapEnd - copied);
        if (tick - start < 10000) return;
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        const double ms = 1000.0 / static_cast<double>(frequency.QuadPart);
        const auto threadEnd = ThreadTime();
        const double threadMs = threadStart && threadEnd >= threadStart
            ? static_cast<double>(threadEnd - threadStart) / 10000.0 / native.count : 0.0;
        logger("Map timing: effects=0x%02X gpu=0x%02X passes=%u native=%.2fms overlay=%.2fms "
               "background=%.2fms (%u jobs) present=%.2fms (%u calls) "
               "afterMap=%.2fms afterPresent=%.2fms frameWait=%.2fms (%u waits) threadCPU=%.2fms wall=%.2fms "
               "prepare=%.2fms composite=%.2fms vkFence=%.2fms vkUpload=%.2fms zoneUploads=%u originalUploads=%u "
               "skippedLocks=%u vkAcquire=%.2fms",
               flags, filters, native.count, native.Average(ms), overlay.Average(ms),
               background.Average(ms), background.count, present.Average(ms), present.count,
               afterMap.Average(ms), afterPresent.Average(ms), frameWait.Average(ms), frameWait.count, threadMs,
               static_cast<double>(tick - start) / native.count, prepare.Average(ms), composite.Average(ms),
               fence.Average(ms), upload.Average(ms), zoneUploads, originalUploads,
               skippedLocks, acquire.Average(ms));
        *this = {};
        start = tick;
        flags = options;
        filters = gpu;
        threadStart = threadEnd;
    }
};
inline thread_local MapTiming timing;
inline Log performanceLog = nullptr;

HRESULT Enable(Renderer mode, HWND window, bool borderless, IDirectDraw** draw, Log log);
#ifdef FTG_WINDOW_PROXY_TEST
bool TestRenderer(IDirectDraw* original, Log logger);
#endif
}
