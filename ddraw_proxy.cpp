#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <ddraw.h>
#include <winver.h>
#include "ExtendedFeatures/renderer.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include "Compatibility/GraphicsBuild.h"
#include "ExtendedFeatures/Water/animated_water.h"
#include "ExtendedFeatures/InterfaceScale/status_bar.h"
#include "ExtendedFeatures/InterfaceScale/tooltip_scale.h"
#include "ExtendedFeatures/InterfaceScale/popup_scale.h"
#include "ExtendedFeatures/InterfaceScale/graphics_hooks.h"

namespace {
constexpr char proxyVersion[] = "1.0.0-beta.17";
wchar_t logPath[MAX_PATH] = {};

void WriteLog(const char* format, ...) {
    if (logPath[0] == L'\0') {
        return;
    }
    DWORD previousError = GetLastError();
    char message[1536] = {};
    va_list arguments;
    va_start(arguments, format);
    vsnprintf_s(message, _countof(message), _TRUNCATE, format, arguments);
    va_end(arguments);
    SYSTEMTIME time = {};
    GetLocalTime(&time);
    char line[1800] = {};
    sprintf_s(line, "[%04u-%02u-%02u %02u:%02u:%02u.%03u PID=%lu] %s\r\n",
              static_cast<unsigned>(time.wYear), static_cast<unsigned>(time.wMonth),
              static_cast<unsigned>(time.wDay), static_cast<unsigned>(time.wHour),
              static_cast<unsigned>(time.wMinute), static_cast<unsigned>(time.wSecond),
              static_cast<unsigned>(time.wMilliseconds), GetCurrentProcessId(), message);
    HANDLE file = CreateFileW(logPath, FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        DWORD length = static_cast<DWORD>(std::strlen(line));
        if (!WriteFile(file, line, length, &written, nullptr) || written != length) {
            OutputDebugStringW(L"FTGWindow: could not write FTGWindow.log.\n");
        }
        CloseHandle(file);
    } else {
        OutputDebugStringW(L"FTGWindow: could not open FTGWindow.log beside the proxy DLL.\n");
    }
    SetLastError(previousError);
}

void LogPath(const char* label, const wchar_t* path) {
    char utf8[MAX_PATH * 4] = {};
    if (WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, _countof(utf8), nullptr, nullptr) != 0) {
        WriteLog("%s: %s", label, utf8);
    } else {
        WriteLog("%s: path conversion failed; error=%lu", label, GetLastError());
    }
}

bool ReadVersionResource(HMODULE module, VS_FIXEDFILEINFO& version) {
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(VS_VERSION_INFO), MAKEINTRESOURCEW(16));
    if (resource == nullptr) {
        return false;
    }
    DWORD size = SizeofResource(module, resource);
    HGLOBAL loaded = LoadResource(module, resource);
    const BYTE* data = static_cast<const BYTE*>(LockResource(loaded));
    constexpr wchar_t key[] = L"VS_VERSION_INFO";
    constexpr SIZE_T valueOffset = (3 * sizeof(WORD) + sizeof(key) + 3) & ~SIZE_T(3);
    if (data == nullptr || size < valueOffset + sizeof(version)) {
        return false;
    }
    WORD length = 0;
    WORD valueLength = 0;
    std::memcpy(&length, data, sizeof(length));
    std::memcpy(&valueLength, data + sizeof(WORD), sizeof(valueLength));
    if (length > size || length < valueOffset + sizeof(version) ||
        valueLength < sizeof(version) ||
        std::memcmp(data + 3 * sizeof(WORD), key, sizeof(key)) != 0) {
        return false;
    }
    std::memcpy(&version, data + valueOffset, sizeof(version));
    return version.dwSignature == 0xFEEF04BD;
}

void InitializeLog(HINSTANCE instance) {
    wchar_t proxyPath[MAX_PATH] = {};
    DWORD length = GetModuleFileNameW(instance, proxyPath, _countof(proxyPath));
    if (length == 0 || length >= _countof(proxyPath)) {
        OutputDebugStringW(L"FTGWindow: cannot determine proxy path; file logging disabled.\n");
        return;
    }
    wcscpy_s(logPath, proxyPath);
    wchar_t* separator = std::wcsrchr(logPath, L'\\');
    if (separator == nullptr) {
        logPath[0] = L'\0';
        return;
    }
    separator[1] = L'\0';
    if (wcscat_s(logPath, L"FTGWindow.log") != 0) {
        logPath[0] = L'\0';
        return;
    }
    WriteLog("=== DLL_PROCESS_ATTACH: FTGWindow proxy %s (x86; built %s %s) ===",
             proxyVersion, __DATE__, __TIME__);
    LogPath("Proxy DLL", proxyPath);
    wchar_t executable[MAX_PATH] = {};
    length = GetModuleFileNameW(nullptr, executable, _countof(executable));
    if (length > 0 && length < _countof(executable)) {
        LogPath("Game executable", executable);
        WIN32_FILE_ATTRIBUTE_DATA attributes = {};
        if (GetFileAttributesExW(executable, GetFileExInfoStandard, &attributes)) {
            ULARGE_INTEGER fileSize = {};
            fileSize.LowPart = attributes.nFileSizeLow;
            fileSize.HighPart = attributes.nFileSizeHigh;
            WriteLog("Game executable size=%llu bytes", static_cast<unsigned long long>(fileSize.QuadPart));
        }
    } else {
        WriteLog("Game executable path unavailable; error=%lu", GetLastError());
    }
    HMODULE game = GetModuleHandleW(nullptr);
    VS_FIXEDFILEINFO version = {};
    if (ReadVersionResource(game, version)) {
        WriteLog("Game file version=%u.%u.%u.%u; product version=%u.%u.%u.%u",
                 static_cast<unsigned>(HIWORD(version.dwFileVersionMS)),
                 static_cast<unsigned>(LOWORD(version.dwFileVersionMS)),
                 static_cast<unsigned>(HIWORD(version.dwFileVersionLS)),
                 static_cast<unsigned>(LOWORD(version.dwFileVersionLS)),
                 static_cast<unsigned>(HIWORD(version.dwProductVersionMS)),
                 static_cast<unsigned>(LOWORD(version.dwProductVersionMS)),
                 static_cast<unsigned>(HIWORD(version.dwProductVersionLS)),
                 static_cast<unsigned>(LOWORD(version.dwProductVersionLS)));
    } else {
        WriteLog("Game file version=unavailable (missing/invalid PE version resource)");
    }
    WriteLog("Game module base=%p; window-hook compatibility uses executable byte signatures", game);
}

using CreateWindowFunction = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int,
                                         int, int, HWND, HMENU, HINSTANCE, LPVOID);
using DirectDrawFunction = HRESULT(WINAPI*)(GUID*, LPDIRECTDRAW*, IUnknown*);

using Compatibility::BuildId;
using Compatibility::BuildProfile;
const BuildProfile* activeBuild = nullptr;

bool MatchesBuild(const BYTE* base, SIZE_T imageSize, const BuildProfile& build) {
    const auto fits = [imageSize](DWORD rva, SIZE_T size) {
        return rva < imageSize && size <= imageSize - rva;
    };
    if (!fits(build.windowRva, build.windowSize) || !fits(build.importRva, sizeof(void*)) ||
        !fits(build.widthRva, sizeof(int)) || !fits(build.heightRva, sizeof(int)) ||
        !fits(build.windowedRva, 1) || !fits(build.flagInstructionRva, 7) ||
        std::memcmp(base + build.windowRva, build.windowBytes, build.windowSize) != 0) {
        return false;
    }
    const BYTE flagPrefix[] = {0x0f,0xb6,0x05};
    DWORD flagAddress = 0;
    std::memcpy(&flagAddress, base + build.flagInstructionRva + 3, sizeof(flagAddress));
    if (std::memcmp(base + build.flagInstructionRva, flagPrefix, sizeof(flagPrefix)) != 0 ||
        flagAddress != 0x400000 + build.windowedRva) {
        return false;
    }
    for (SIZE_T index = 0; index < build.patchCount; ++index) {
        const auto& patch = build.patches[index];
        if (!fits(patch.rva, patch.size) ||
            std::memcmp(base + patch.rva, patch.original, patch.size) != 0) {
            return false;
        }
    }
    return true;
}

BYTE* gameBase = nullptr;
SIZE_T gameImageSize = 0;
CreateWindowFunction originalCreateWindow = nullptr;
CreateWindowFunction* windowImport = nullptr;
INIT_ONCE settingsOnce = INIT_ONCE_STATIC_INIT;
INIT_ONCE drawOnce = INIT_ONCE_STATIC_INIT;
bool borderless = true;
bool patchesApplied = false;
HWND gameWindow = nullptr;
DirectDrawFunction systemDirectDraw = nullptr;
DWORD frameDelayMs = 10;

constexpr DWORD FrameDelay(UINT configured, bool foregroundCampaign) {
    return foregroundCampaign && configured >= 1 && configured < 10 ? configured : 10;
}

// Only the message-loop delay is redirected. FTG's other waits are untouched.
void WINAPI WaitBeforeMessages() {
    const bool campaign = Video::singlePlayerFrame;
    Video::singlePlayerFrame = false;
    const DWORD delay = FrameDelay(frameDelayMs, campaign && gameWindow &&
        GetForegroundWindow() == gameWindow && !IsIconic(gameWindow));
    if (campaign && Video::performanceLog) {
        const auto began = Video::MapTiming::Now();
        Sleep(delay);
        Video::timing.frameWait.Add(Video::MapTiming::Now() - began);
    } else {
        Sleep(delay);
    }
}

bool MatchPatches(bool replacement) {
    for (SIZE_T index = 0; index < activeBuild->patchCount; ++index) {
        const auto& patch = activeBuild->patches[index];
        if (std::memcmp(gameBase + patch.rva,
                        replacement ? patch.replacement : patch.original, patch.size) != 0) {
            return false;
        }
    }
    return true;
}

bool WritePatches(bool apply) {
    if (!MatchPatches(!apply)) {
        WriteLog("Memory patches %s rejected: executable bytes do not match", apply ? "apply" : "restore");
        return false;
    }
    BYTE* start = gameBase + activeBuild->patches[0].rva;
    const auto& last = activeBuild->patches[activeBuild->patchCount - 1];
    SIZE_T size = last.rva + last.size - activeBuild->patches[0].rva;
    DWORD protection = 0;
    if (!VirtualProtect(start, size, PAGE_EXECUTE_READWRITE, &protection)) {
        WriteLog("Memory patches: VirtualProtect failed; error=%lu", GetLastError());
        return false;
    }
    for (SIZE_T index = 0; index < activeBuild->patchCount; ++index) {
        const auto& patch = activeBuild->patches[index];
        std::memcpy(gameBase + patch.rva, apply ? patch.replacement : patch.original, patch.size);
    }
    FlushInstructionCache(GetCurrentProcess(), start, size);
    DWORD ignored = 0;
    if (!VirtualProtect(start, size, protection, &ignored)) {
        WriteLog("Memory patches: protection restore failed; rolling back; error=%lu", GetLastError());
        for (SIZE_T index = 0; index < activeBuild->patchCount; ++index) {
            const auto& patch = activeBuild->patches[index];
            std::memcpy(gameBase + patch.rva, apply ? patch.original : patch.replacement, patch.size);
        }
        FlushInstructionCache(GetCurrentProcess(), start, size);
        VirtualProtect(start, size, protection, &ignored);
        return false;
    }
    patchesApplied = apply;
    WriteLog("Memory patches %s successfully", apply ? "applied" : "restored");
    return true;
}

BOOL CALLBACK ReadSettings(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t path[MAX_PATH] = {};
    DWORD length = GetModuleFileNameW(nullptr, path, _countof(path));
    if (length == 0 || length >= _countof(path)) {
        borderless = false;
        WriteLog("Settings: executable path unavailable; borderless disabled");
        return TRUE;
    }
    wchar_t* separator = std::wcsrchr(path, L'\\');
    if (separator == nullptr) {
        borderless = false;
        WriteLog("Settings: executable directory unavailable; borderless disabled");
        return TRUE;
    }
    separator[1] = L'\0';
    if (wcscat_s(path, L"FTGWindow.ini") != 0) {
        borderless = false;
        WriteLog("Settings: INI path too long; borderless disabled");
        return TRUE;
    }
    borderless = GetPrivateProfileIntW(L"Window", L"Borderless", 1, path) == 1;
    Video::Configure(path);
    if (GetPrivateProfileIntW(L"Graphics", L"PerformanceLog", 1, path) == 1)
        Video::performanceLog = WriteLog;
    InterfaceScale::Configure(path);
    const auto* graphics = Compatibility::FindGraphicsBuild(activeBuild);
    if (graphics) SelectInterfaceScaleBuild(*graphics);
    LogPath("Settings INI", path);
    WriteLog("Settings: Borderless=%u (missing key/file defaults to 1)", static_cast<unsigned>(borderless));
    Water::Configure(path);
    if (Water::Options() || graphics) {
        const UINT duration = GetPrivateProfileIntW(L"Graphics", L"WaveDuration", 8, path);
        if (duration >= 3 && duration <= 30) Water::waveDuration = duration;
        const UINT strength = GetPrivateProfileIntW(L"Graphics", L"WaveStrength", 125, path);
        if (strength >= 10 && strength <= 200) Water::waveStrength = static_cast<int>(strength);
        const auto* renderer = activeBuild ? activeBuild->map : nullptr;
        const bool installed = renderer && Water::Install(gameBase, gameImageSize, *renderer);
        WriteLog("Settings: AnimatedWater=%d, MapClouds=%d, %s", Water::effects[0].enabled, Water::effects[3].enabled,
                 installed ? "enabled" : "unsupported map renderer");
    }
    if (graphics && gameImageSize) {
        const bool installed = InstallInterfaceScale(gameBase, gameImageSize);
        WriteLog("UI scale: %s", installed ? "hooks installed" : GraphicsInstallError());
        const UINT requested = GetPrivateProfileIntW(L"Graphics", L"FrameDelayMs", 1, path);
        frameDelayMs = FrameDelay(requested, true);
        if (installed && frameDelayMs < 10) {
            const auto wait = BindGraphicsPatch(graphics->frameWait, Compatibility::steamImageBase,
                PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(WaitBeforeMessages));
            if (InstallFrameWait(gameBase, gameImageSize, wait))
                WriteLog("Frame delay: %lu ms in foreground single-player campaign", frameDelayMs);
            else
                WriteLog("Frame delay: original 10 ms retained, unsupported wait site");
        }
    }
    return TRUE;
}

HWND WINAPI CreateGameWindow(DWORD extendedStyle, LPCSTR className, LPCSTR title,
                            DWORD style, int left, int top, int width, int height,
                            HWND parent, HMENU menu, HINSTANCE instance, LPVOID parameter) {
    InitOnceExecuteOnce(&settingsOnce, ReadSettings, nullptr, nullptr);
    if (borderless && gameBase[activeBuild->windowedRva] != 0 &&
        (patchesApplied || WritePatches(true))) {
        width = *reinterpret_cast<const int*>(gameBase + activeBuild->widthRva);
        height = *reinterpret_cast<const int*>(gameBase + activeBuild->heightRva);
        left = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
        top = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
        style = WS_POPUP | WS_VISIBLE;
    }
    HWND window = originalCreateWindow(extendedStyle, className, title, style, left, top,
                                       width, height, parent, menu, instance, parameter);
    if (window && !parent && !gameWindow) gameWindow = window;
    if (window != nullptr && parent == nullptr && InterfaceScale::ready) {
        AttachExtenderInput(window);
    }
    WriteLog("CreateWindowExA: windowed=%u borderless=%u patches=%u style=0x%08lX position=%d,%d size=%dx%d window=%p error=%lu",
             static_cast<unsigned>(gameBase[activeBuild->windowedRva] != 0), static_cast<unsigned>(borderless),
             static_cast<unsigned>(patchesApplied), style, left, top, width, height,
             window, window == nullptr ? GetLastError() : ERROR_SUCCESS);
    return window;
}

bool ReplaceWindowImport(CreateWindowFunction replacement) {
    DWORD protection = 0;
    if (!VirtualProtect(windowImport, sizeof(*windowImport), PAGE_READWRITE, &protection)) {
        WriteLog("Window import: VirtualProtect failed; error=%lu", GetLastError());
        return false;
    }
    CreateWindowFunction previous = *windowImport;
    *windowImport = replacement;
    DWORD ignored = 0;
    if (!VirtualProtect(windowImport, sizeof(*windowImport), protection, &ignored)) {
        WriteLog("Window import: protection restore failed; rolling back; error=%lu", GetLastError());
        *windowImport = previous;
        VirtualProtect(windowImport, sizeof(*windowImport), protection, &ignored);
        return false;
    }
    return true;
}

void InstallWindowHook() {
    gameBase = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (reinterpret_cast<ULONG_PTR>(gameBase) != 0x400000) {
        WriteLog("Window hook disabled: unsupported executable base (expected 0x00400000)");
        return;
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(gameBase);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) {
        WriteLog("Window hook disabled: unsupported DOS/PE header");
        return;
    }
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS32*>(gameBase + dos->e_lfanew);
    if (headers->Signature != IMAGE_NT_SIGNATURE ||
        headers->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        headers->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        OutputDebugStringW(L"FTGWindow: unsupported or already patched executable; window hook disabled.\n");
        WriteLog("Window hook disabled: unsupported or already patched executable; architecture/size/signature check failed");
        return;
    }
    activeBuild = nullptr;
    for (const auto& graphics : Compatibility::graphicsBuilds) {
        const auto* build = &graphics.build;
        if (MatchesBuild(gameBase, headers->OptionalHeader.SizeOfImage, *build)) {
            activeBuild = build;
            break;
        }
    }
    if (activeBuild == nullptr) {
        WriteLog("Window hook disabled: unsupported or already patched executable; no build profile matched");
        return;
    }
    gameImageSize = headers->OptionalHeader.SizeOfImage;
    WriteLog("Executable profile matched: %s", activeBuild->name);
    windowImport = reinterpret_cast<CreateWindowFunction*>(gameBase + activeBuild->importRva);
    originalCreateWindow = *windowImport;
    const auto* expected = GetProcAddress(GetModuleHandleW(L"user32.dll"), "CreateWindowExA");
    if (reinterpret_cast<FARPROC>(originalCreateWindow) != expected) {
        WriteLog("Window hook disabled: CreateWindowExA import already replaced or unavailable");
        windowImport = nullptr;
        return;
    }
    if (!ReplaceWindowImport(CreateGameWindow)) {
        WriteLog("Window hook disabled: failed to replace CreateWindowExA import");
        windowImport = nullptr;
    } else {
        WriteLog("Window hook installed: CreateWindowExA import replaced; executable signatures matched");
    }
}

BOOL CALLBACK LoadSystemDirectDraw(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t systemPath[MAX_PATH] = {};
    UINT directoryLength = GetSystemDirectoryW(systemPath, _countof(systemPath));
    if (directoryLength == 0 || directoryLength >= _countof(systemPath) ||
        wcscat_s(systemPath, L"\\ddraw.dll") != 0) {
        WriteLog("System DirectDraw: system path unavailable; error=%lu", GetLastError());
        return TRUE;
    }
    HMODULE library = LoadLibraryExW(systemPath, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (library == nullptr) {
        WriteLog("System DirectDraw: LoadLibraryExW failed; error=%lu", GetLastError());
        return TRUE;
    }
    FARPROC function = GetProcAddress(library, "DirectDrawCreate");
    wchar_t path[MAX_PATH] = {};
    DWORD length = GetModuleFileNameW(library, path, _countof(path));
    HMODULE pinned = nullptr;
    if (function != nullptr && length > 0 && length < _countof(path) &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN, path, &pinned)) {
        systemDirectDraw = reinterpret_cast<DirectDrawFunction>(function);
        LogPath("System DirectDraw", path);
        WriteLog("System DirectDraw: DirectDrawCreate forwarding ready");
    } else {
        WriteLog("System DirectDraw: export lookup/path/module pin failed; error=%lu", GetLastError());
    }
    FreeLibrary(library);
    return TRUE;
}
}

extern "C" HRESULT WINAPI FTGDirectDrawCreate(GUID* guid, LPDIRECTDRAW* draw, IUnknown* outer) {
    InitOnceExecuteOnce(&settingsOnce, ReadSettings, nullptr, nullptr);
    InitOnceExecuteOnce(&drawOnce, LoadSystemDirectDraw, nullptr, nullptr);
    if (systemDirectDraw == nullptr) {
        WriteLog("DirectDrawCreate: forwarding unavailable; returning E_FAIL");
        if (draw != nullptr) {
            *draw = nullptr;
        }
        return E_FAIL;
    }
    HRESULT result = systemDirectDraw(guid, draw, outer);
    WriteLog("DirectDrawCreate: HRESULT=0x%08lX", static_cast<unsigned long>(result));
    using Video::Renderer;
    const bool windowed = activeBuild && gameWindow && gameBase[activeBuild->windowedRva];
    if (SUCCEEDED(result) && draw && *draw && !outer && !Video::presenting) {
        if (Video::startup == Renderer::DirectDraw) {
            if (windowed && borderless && patchesApplied && Video::directDraw16) {
                const HRESULT status = Video::Enable(Renderer::DirectDraw, gameWindow, true, draw, WriteLog);
                if (status == S_OK) WriteLog("DirectDraw: borderless RGB565 with GDI presentation");
                else if (status == S_FALSE) WriteLog("DirectDraw: native 16-bit mode");
                else WriteLog("DirectDraw: RGB565 unavailable (0x%08lX), using native mode", status);
            }
        } else if (windowed) {
            for (auto mode = Video::startup; mode != Renderer::DirectDraw;
                 mode = mode == Renderer::Vulkan ? Renderer::DX11 : Renderer::DirectDraw) {
                const HRESULT status = Video::Enable(mode, gameWindow, patchesApplied, draw, WriteLog);
                if (SUCCEEDED(status)) {
                    Video::active = mode;
                    break;
                }
                WriteLog("%s unavailable (0x%08lX), trying fallback", Video::Name(mode), status);
            }
        } else {
            WriteLog("Renderer override requires a supported windowed game.");
        }
    }
    WriteLog("Renderer: %s", Video::Name(Video::active));
    return result;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        InitializeLog(instance);
        InstallWindowHook();
    } else if (reason == DLL_PROCESS_DETACH) {
        if (reserved == nullptr) {
            if (!Water::Restore()) {
                WriteLog("Animated water: failed to restore map renderer");
            }
            if (!RestoreGraphics()) {
                WriteLog("Extender hooks: %s", GraphicsInstallError());
            }
            if (windowImport != nullptr && *windowImport == CreateGameWindow) {
                ReplaceWindowImport(originalCreateWindow);
            }
            if (patchesApplied) {
                WritePatches(false);
            }
        }
        WriteLog("=== DLL_PROCESS_DETACH: %s ===", reserved == nullptr ? "explicit unload" : "process shutdown");
    }
    return TRUE;
}

#ifdef FTG_WINDOW_PROXY_TEST

namespace {
struct CapturedWindow {
    DWORD style;
    int left;
    int top;
    int width;
    int height;
} captured = {};

HWND WINAPI CaptureWindow(DWORD, LPCSTR, LPCSTR, DWORD style, int left, int top,
                          int width, int height, HWND, HMENU, HINSTANCE, LPVOID) {
    captured = {style, left, top, width, height};
    return reinterpret_cast<HWND>(1);
}

static_assert(FrameDelay(1, true) == 1 && FrameDelay(1, false) == 10);
static_assert(FrameDelay(0, true) == 10 && FrameDelay(10, true) == 10 && FrameDelay(11, true) == 10);
static_assert(Water::MapFrames::ScrollDelta(18940, 18944) == -4);
static_assert(Water::MapFrames::ScrollDelta(-18940, 18944) == 4);
static_assert(Water::MapFrames::ScrollDelta(32, 18944) == 32);
static_assert(Water::VisibleSpan(0, 1088, 1080) == 1080);
static_assert(Water::VisibleSpan(224, 1376, 1366) == 1142);
static_assert(Water::VisibleSpan(30, 800, 900) == 770);
static_assert(Water::VisibleSpan(1080, 1088, 1080) == 0);
static_assert(Water::VisibleSpan(-1, 800, 800) == 0);
static_assert(Water::Landscape::AutumnWeight(9, 15) > Water::Landscape::AutumnWeight(8, 15));
static_assert(Water::Landscape::AutumnWeight(0, 1) == 0);
static_assert(Water::GradeFor(Water::Player, Water::OldAtlas) == Water::OldAtlas);
static_assert(Water::GradeFor(Water::Natural, Water::OldAtlas) == Water::Natural);
static_assert(Video::ZoneStride(2560) * sizeof(WORD) == 2560);
static_assert(Video::ZoneStride(1) == 2 && Video::ZoneStride(4) == 2 && Video::ZoneStride(5) == 4);
static_assert(Video::SeaStride(32) == 2 && Video::SeaStride(33) == 4);
static_assert(Water::Landscape::Band::IsSea(Water::Landscape::ocean));
static_assert(Water::Landscape::Band::IsSea(1) && !Water::Landscape::Band::IsSea(0));
static_assert(!Water::Landscape::Band::IsSea(Water::Landscape::river));
static_assert(!Water::Landscape::Band::IsSea(Water::Landscape::land | Water::Landscape::woods));
static_assert(Water::Landscape::Snowpack::Weight(0) == 0);
static_assert(Water::Landscape::Snowpack::Weight(9000) == 128);
static_assert(Water::Landscape::Snowpack::Weight(18000) == 256);
static_assert(Water::pages[Water::pageCount - 1].first + Water::pages[Water::pageCount - 1].count == Water::effectCount);

bool TestRegionalWeather() {
    using Map = Water::Landscape;
    Map map;
    map.climates.resize(4);
    map.ParseClimates(R"(province={id=1 region="North America" area="West" climate=ncontinental
        history={id=2 climate=desertic} } # ignore the nested climate
        province={id=2 region="North America" area="East" climate=desertic}
        province={id=3 region="North America" area="West" climate=scontinental})");
    const auto& north = map.climates[1];
    const auto& south = map.climates[3];
    if (north.region != Map::Climate::Seed("North America") || north.region != south.region ||
        north.area != south.area || north.area == map.climates[2].area) return false;
    bool dry = false, rain = false, heavy = false, seasonal = false;
    for (int day = 0; day < 720; ++day) {
        const int strength = north.Intensity(day);
        if (strength > 14 || map.climates[2].Intensity(day) != 0) return false;
        dry |= strength == 0;
        rain |= strength > 0 && strength < 10;
        heavy |= strength >= 10;
        seasonal |= strength != south.Intensity(day);
    }
    return dry && rain && heavy && seasonal && Map::Snowpack::Zone(0, 256) == 3 &&
           Map::Snowpack::Zone(14, 256) == 242 && Map::Snowpack::Zone(1, 0) == 19;
}

bool TestThaw() {
    Water::Landscape::Snowpack snow;
    snow.SetWinter(true, 359, true);
    snow.Advance(0, 359);
    snow.SetWinter(false, 360, false);
    snow.Advance(10000, 360);
    if (snow.weight < 248 || snow.weight >= 256) return false;
    const int first = snow.weight;
    snow.Advance(10000, 360);
    if (snow.weight != first) return false;
    snow.Advance(10000, 368);
    if (snow.weight != 128) return false;
    Water::WaterMask mask{};
    constexpr int shade = 46 * 64 + 32;
    mask.terrainIndex[0x001f] = shade + 2;
    mask.previous[shade + 4] = 0xf800;
    snow.winterScale = 4;
    snow.terrainScale = 2;
    if (snow.ThawColor(0x001f, mask, false, 128) != 0x8010) return false;
    snow.terrainScale = 3;
    if (snow.ThawColor(0x001f, mask, false, 128) != 0x001f) return false;
    snow.Advance(10000, 377);
    return snow.weight == 0;
}

bool TestOriginalSnapshot() {
    Water::MapFrames frames;
    WORD before[] = {1, 2, 3, 4};
    WORD after[] = {1, 2, 3, 4};
    frames.ready.view = frames.job.view = {0, 0, 4, 1, 32, 0, false, 1, 123, false, false, true};
    frames.ready.original = before;
    frames.ready.originalGeneration = 7;
    frames.job.original = after;
    frames.job.generation = 8;
    frames.job.rows.resize(1);
    frames.PrepareOriginal();
    if (frames.job.originalGeneration != 7 || !frames.job.rows[0].unchanged) return false;
    frames.shiftX = 1;
    after[0] = 2;
    after[1] = 3;
    after[2] = 4;
    after[3] = 5;
    frames.PrepareOriginal();
    if (frames.job.originalGeneration != 8 || !frames.job.rows[0].unchanged) return false;
    after[1] = 9;
    frames.PrepareOriginal();
    return !frames.job.rows[0].unchanged;
}

bool TestMapCapture() {
    // Eight SIMD lanes plus a scalar tail. Protect changes in both.
    WORD source[10]{}, output[10]{}, row[10]{}, saved[10]{};
    for (int i = 0; i < 10; ++i) output[i] = WORD(20 + i);
    row[1] = 4;
    row[9] = 7;
    const bool equal = Water::MapFrames::CompositeRow<true>(row, source, output, 10, saved);
    if (equal || saved[1] != 4 || saved[9] != 7 || row[1] != 4 || row[9] != 7 ||
        row[2] != 22 || row[8] != 28 || saved[2] || saved[8]) return false;
    return Water::MapFrames::CompositeRow<true>(row, row, output, 10, saved) &&
        saved[1] == 4 && saved[9] == 7 && !std::memcmp(row, output, sizeof(row));
}

bool TestMapProfile(const BuildProfile& build, BYTE* image, SIZE_T size) {
    if (!build.map) return false;
    const bool steam = build.id == BuildId::SteamX86;
    const auto& renderer = *build.map;
    if (renderer.copyCallRva != (steam ? 0x124983UL : 0x120C43UL) ||
        renderer.copyMapRva != (steam ? 0x13AC50UL : 0x136EB0UL)) return false;
    const BYTE original[] = {0xE8, static_cast<BYTE>(steam ? 0xC8 : 0x68), 0x62, 0x01, 0x00};
    BYTE* call = image + renderer.copyCallRva;
    std::memcpy(call, original, sizeof(original));
    if (!Water::MatchesRenderer(image, size, renderer) ||
        Water::MatchesRenderer(image, renderer.viewBottomRva + 3, renderer)) return false;
    call[1] ^= 1;
    if (Water::MatchesRenderer(image, size, renderer)) return false;
    call[1] ^= 1;
    call[0] = 0xE9;
    return !Water::MatchesRenderer(image, size, renderer);
}

struct PopupTestSurface {
    const DWORD* methods;
    int width = 8;
    int height = 5;
    int bytesPerPixel = sizeof(WORD);
    int pitch = 10 * sizeof(WORD);
    WORD pixels[5][10]{};
};

WORD* __fastcall LockPopupTestSurface(PopupTestSurface* surface, void*) {
    return surface->pixels[0];
}

void __fastcall UnlockPopupTestSurface(PopupTestSurface*, void*) {}

bool TestPopupCaptionOcclusion() {
    using namespace InterfaceScale;
    const DWORD methods[]{reinterpret_cast<DWORD>(LockPopupTestSurface), reinterpret_cast<DWORD>(UnlockPopupTestSurface)};
    PopupTestSurface buffer{methods};
    auto* surface = reinterpret_cast<BYTE*>(&buffer);
    constexpr MapRenderProfile::Surface geometry{offsetof(PopupTestSurface, methods), offsetof(PopupTestSurface, width),
        offsetof(PopupTestSurface, height), offsetof(PopupTestSurface, bytesPerPixel), offsetof(PopupTestSurface, pitch), 0, 1};
    constexpr PopupLayout layout{{0, 0, 2, 2}, {2, 1, 8, 5}};
    const std::vector<RECT> covered{{0, 1, 4, 3}, {6, 2, 9, 5}};
    const std::vector<RECT> stack{{4, 1, 7, 4}, {1, 2, 5, 3}, {5, 3, 10, 5}, {-1, 0, 1, 5}};
    for (int y = 0; y < buffer.height; ++y) {
        for (int x = 0; x < buffer.width;) {
            bool hidden;
            const int end = NextPopupEdge(stack, x, y, buffer.width, hidden);
            if (end <= x || end > buffer.width) return false;
            for (; x < end; ++x) {
                if (hidden != std::any_of(stack.begin(), stack.end(),
                    [&](const RECT& r) { return Contains(r, {x, y}); })) return false;
            }
        }
    }
    const auto face = [&](int x, int y) -> WORD {
        if (Contains(covered[0], {x, y})) return 0x1111;
        if (Contains(covered[1], {x, y})) return 0x2222;
        return 0;
    };
    for (int y = 0; y < buffer.height; ++y) {
        for (int x = 0; x < buffer.width; ++x) buffer.pixels[y][x] = face(x, y);
    }
    PopupComposite compositor;
    if (!compositor.Capture(surface, geometry, layout.native) || !compositor.ProtectFrontWindows(layout.visible, covered)) return false;
    for (int y = 0; y < 2; ++y) std::fill_n(buffer.pixels[y], 2, static_cast<WORD>(0x3333));
    if (!compositor.Finish(surface, geometry, layout, 0, &covered, true)) return false;

    for (int y = layout.visible.top; y < layout.visible.bottom; ++y) {
        std::fill(buffer.pixels[y] + layout.visible.left, buffer.pixels[y] + layout.visible.right, static_cast<WORD>(0xFFFF));
    }
    compositor.RestoreFrontWindows(surface, geometry);
    for (int y = 0; y < buffer.height; ++y) {
        for (int x = 0; x < buffer.width; ++x) {
            const WORD expected = Contains(layout.visible, {x, y}) && !face(x, y) ? 0xFFFF : face(x, y);
            if (buffer.pixels[y][x] != expected) return false;
        }
    }
    return true;
}
}

bool TestInterfaceScale() {
    using namespace InterfaceScale;
    if (Normalize(113) != 110 || Normalize(300) != 200 || Normalize(0) != 100 ||
        Fit(200, 224, 600, 604, 704) != 110 || Fit(150, 520, 490, 780, 735) != 150) return false;

    WORD pixels[4 * 3] = {1, 2, 0, 0, 3, 4};
    constexpr WORD expected[] = {1, 1, 2, 0, 1, 1, 2, 0, 3, 3, 4, 0};
    Stretch(pixels, pixels, 4, 2, 2, 3, 3);
    const auto area = Bounds(10, 20, 2, 2, 150);
    const auto last = ToLocal({12, 22}, area, 2, 2);
    const auto outside = ToLocal({9, 19}, area, 2, 2);
    if (std::memcmp(pixels, expected, sizeof(expected)) != 0 ||
        !Contains(area, {12, 22}) || Contains(area, {13, 23}) ||
        last.x != 1 || last.y != 1 || outside.x != -1 || outside.y != -1) return false;

    const RECT scaledSidebar = Bounds(0, 0, 224, 600, 180);
    if (SidebarPoint({100, 114}, scaledSidebar, 224).y != 63 ||
        SidebarPoint({100, 115}, scaledSidebar, 224).y != 64 ||
        SidebarPoint({426, 1080}, scaledSidebar, 224).y != 600) return false;

    const auto bar = StatusBarLayout(1024, 224, 224, 130);
    if (bar.bounds.bottom != 38 || StatusBarLayout(800, 224, 224, 150).bounds.bottom != 0 ||
        StatusBarLayout(1024, 224, 224, 100).bounds.bottom != 0) return false;
    const auto wideBar = StatusBarLayout(2560, 224, 448, 170);
    if (wideBar.percent != 170 || wideBar.groups[2].right - wideBar.groups[2].left != toolbarMaxGroupWidth) return false;
    const auto shifted = StatusBarLayout(1024, 224, 336, 100);
    if (shifted.bounds.left != 336 || shifted.bounds.bottom != 32 ||
        shifted.groups.front().left != bar.groups.front().left ||
        shifted.ToGamePoint({336, 0}).x != 224) return false;
    int previous = 224;
    for (const auto& group : bar.groups) {
        if (group.scaledLeft <= previous || group.scaledRight > 1024) return false;
        const auto first = bar.ToGamePoint({group.scaledLeft, 0});
        const auto end = bar.ToGamePoint({group.scaledRight - 1, bar.bounds.bottom - 1});
        if (first.x != group.left || end.x != group.right - 1 || end.y != toolbarHeight - 1) return false;
        previous = group.scaledRight;
    }
    const auto gap = bar.ToGamePoint({previous, 20});
    constexpr RECT nativeViewport{224, 0, 2560, 1440};
    constexpr RECT scaledViewport{407, 58, 2556, 1436};
    for (int scale = minimum; scale <= maximum; scale += step) {
        const RECT dialog{600, 300, 920, 476};
        const auto frame = PlacePopup(dialog, nativeViewport, scaledViewport, scale);
        const auto& box = frame.visible;
        const auto origin = PopupDragOrigin({box.left + 30, box.top + 10}, {30, 10}, frame);
        const auto button = ToLocal({box.right - 1, box.bottom - 1}, box, 320, 176);
        if (box.right - box.left != 320 * scale / 100 || box.bottom - box.top != 176 * scale / 100 ||
            std::abs(origin.x - dialog.left) > 1 || std::abs(origin.y - dialog.top) > 1 ||
            button.x != 319 || button.y != 175) return false;
    }
    const auto popup = PlacePopup({224, 0, 544, 176}, nativeViewport, scaledViewport, 180);
    if (popup.visible.left != 407 || popup.visible.top != 58 ||
        popup.visible.right != 983 || popup.visible.bottom != 374) return false;
    const RECT movedWindow{272, 26, 592, 202};
    const auto moved = PlacePopup(movedWindow, nativeViewport, scaledViewport, 180);
    if (moved.visible.left <= popup.visible.left || moved.visible.top <= popup.visible.top) return false;
    const POINT grab{16, 8};
    const auto dragged = PopupDragPoint({moved.visible.left + grab.x, moved.visible.top + grab.y}, grab, popup);
    if (std::abs(dragged.x - movedWindow.left - 8) > 1 || std::abs(dragged.y - movedWindow.top - 4) > 1) return false;
    const auto unscaled = PlacePopup(movedWindow, nativeViewport, scaledViewport, 100);
    const auto nativeDrag = PopupDragOrigin({320, 80}, grab, unscaled);
    if (!EqualRect(&unscaled.visible, &movedWindow) || nativeDrag.x != 304 || nativeDrag.y != 72) return false;
    constexpr WORD tintMask = 0x39E7;
    constexpr WORD brightMap = 0xFFFF;
    if (CompositePopupPixel(0, 0, brightMap, tintMask, true) != tintMask ||
        CompositePopupPixel(0, 0, brightMap, tintMask, false) != brightMap ||
        CompositePopupPixel(brightMap, brightMap, brightMap, tintMask, true) != tintMask ||
        CompositePopupPixel(0x7FE0, 0, brightMap, tintMask, true) != 0x7FE0 ||
        !TestPopupCaptionOcclusion()) return false;
    const auto sample = TooltipPixelCenter(1, 2, 4);
    constexpr TooltipSample half{0, 1, 128};
    constexpr WORD backing[]{0, 0, 0, 0};
    constexpr WORD backingBorder[]{0, 0xFFFF, 0, 0xFFFF};
    constexpr WORD rgb565[]{0, 0xFFFF, 0, 0xFFFF};
    constexpr WORD rgb555[]{0, 0x7FFF, 0, 0x7FFF};
    constexpr WORD texturedBackdrop[]{0, 0xF800, 0, 0xF800};
    if (FilterRecordedInk(0, rgb565, texturedBackdrop, 2, half, half, 6, 0) != 0x8410 ||
        FilterRecordedInk(0, texturedBackdrop, texturedBackdrop, 2, half, half, 6, 0) != 0 ||
        FilterRecordedInk(0xF800, texturedBackdrop, texturedBackdrop, 2, half, half, 6, 1) != 0xF800) return false;
    if (sample.first != 0 || sample.second != 1 || sample.weight != 64 ||
        FilterTooltipText(0, rgb565, backing, 2, half, half, 6) != 0x8410 ||
        FilterTooltipText(0, rgb555, backing, 2, half, half, 5) != 0x4210 ||
        FilterTooltipText(0xFFFF, rgb565, backingBorder, 2, half, half, 6) != 0xFFFF) return false;

    const RECT edge = PlaceTooltip({900, 695}, 360, 140, 1024, 768, 150);
    const RECT limited = PlaceTooltip({-20, -40}, 360, 584, 1024, 768, 200);
    return gap.x == 224 && gap.y == 0 &&
           edge.left == 480 && edge.top == 554 && edge.right == 1020 && edge.bottom == 764 &&
           limited.left == 4 && limited.top == 4 && limited.right == 472 && limited.bottom == 763;
}

// Each invocation checks a single executable so static patch lists are bound
// to the same profile for the lifetime of the process, just as in the game.
bool VerifyGraphicsImage(BYTE* base, const wchar_t* expected) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC || nt->OptionalHeader.ImageBase != 0x400000 ||
        (nt->FileHeader.Characteristics & IMAGE_FILE_DLL)) return false;
    const SIZE_T size = nt->OptionalHeader.SizeOfImage;
    for (const auto& graphics : Compatibility::graphicsBuilds) {
        const auto& build = graphics.build;
        if (!MatchesBuild(base, size, build)) continue;
        if (expected && !((build.id == BuildId::SteamX86 && !_wcsicmp(expected, L"Steam")) ||
                          (build.id == BuildId::GogX86 && !_wcsicmp(expected, L"GOG")))) {
            std::printf("FAIL: wrong edition, actual profile %s\n", build.name);
            return false;
        }
        if (!build.map || !Water::MatchesRenderer(base, size, *build.map) || !build.interfaceScale) {
            std::puts("FAIL: incompatible graphics profile or map renderer");
            return false;
        }
        SelectInterfaceScaleBuild(graphics);
        SIZE_T count = 0;
        if (!ValidateInterfaceScale(base, size, count)) {
            std::printf("FAIL: %s\n", GraphicsInstallError());
            return false;
        }
        std::printf("PASS: %s, borderless, map renderer and %zu UI sites verified against EXE\n", build.name, count);
        return true;
    }
    return false;
}

int wmain(int argumentCount, wchar_t* arguments[]) {
    if (argumentCount > 1) {
        if (argumentCount > 3) return 1;
        // Map by RVA without running entry points, resolving imports or writing any patches.
        HMODULE module = LoadLibraryExW(arguments[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        const auto address = reinterpret_cast<ULONG_PTR>(module);
        const bool ok = (address & 2) && VerifyGraphicsImage(reinterpret_cast<BYTE*>(address & ~ULONG_PTR(3)),
                                                             argumentCount == 3 ? arguments[2] : nullptr);
        if (module) FreeLibrary(module);
        if (!ok) std::puts("FAIL: supplied executable is not a supported FTG graphics build");
        return ok ? 0 : 1;
    }
    int scale = 150;
    bool waves = false;
    wcscpy_s(InterfaceScale::iniPath, L"?:\\invalid\\settings.ini");
    const bool failedWriteSafe = !InterfaceScale::ChangePercent(scale, L"UIScale", 10) && scale == 150 &&
        !Water::ToggleEffect(waves, L"AnimatedWater", InterfaceScale::iniPath) && !waves &&
        !Video::Toggle(InterfaceScale::iniPath) && Video::requested == Video::Renderer::DirectDraw;
    std::puts(failedWriteSafe ? "PASS: failed INI write leaves settings intact" : "FAIL: INI rollback");
    const bool scalePassed = TestInterfaceScale() && failedWriteSafe;
    std::puts(scalePassed ? "PASS: UI scale steps, bounds, pixel scaling and pointer mapping" : "FAIL: UI scale geometry");
    const bool mapPassed = TestMapCapture() && TestOriginalSnapshot() && TestThaw() && TestRegionalWeather();
    if (!mapPassed) WriteLog("FAIL: map capture and composition");
    bool passed = scalePassed && mapPassed;
    for (const auto& graphics : Compatibility::graphicsBuilds) {
    const auto& build = graphics.build;
    activeBuild = &build;
    std::printf("Testing profile: %s\n", build.name);
    gameBase = static_cast<BYTE*>(VirtualAlloc(nullptr, 0x500000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (gameBase == nullptr) {
        return 1;
    }
    for (SIZE_T index = 0; index < build.patchCount; ++index) {
        const auto& patch = build.patches[index];
        std::memcpy(gameBase + patch.rva, patch.original, patch.size);
    }
    std::memcpy(gameBase + build.windowRva, build.windowBytes, build.windowSize);
    const BYTE flagPrefix[] = {0x0f,0xb6,0x05};
    std::memcpy(gameBase + build.flagInstructionRva, flagPrefix, sizeof(flagPrefix));
    DWORD flagAddress = 0x400000 + build.windowedRva;
    std::memcpy(gameBase + build.flagInstructionRva + 3, &flagAddress, sizeof(flagAddress));
    passed = MatchesBuild(gameBase, 0x500000, build) &&
             !MatchesBuild(gameBase, build.windowedRva, build) && passed;
    const bool mapPassed = TestMapProfile(build, gameBase, 0x500000);
    std::puts(mapPassed ? "PASS: renderer profile and original call validation" : "FAIL: renderer profile");
    passed = mapPassed && passed;
    originalCreateWindow = CaptureWindow;
    InitOnceExecuteOnce(&settingsOnce, ReadSettings, nullptr, nullptr);
    passed = borderless && passed;
    *reinterpret_cast<int*>(gameBase + build.widthRva) = 800;
    *reinterpret_cast<int*>(gameBase + build.heightRva) = 600;
    gameBase[build.windowedRva] = 1;
    borderless = false;
    CreateGameWindow(0, "FTG", "FTG", 0x10000000, 0, 0, 808, 632, nullptr, nullptr, nullptr, nullptr);
    passed = passed && !patchesApplied && MatchPatches(false) &&
             captured.style == 0x10000000 && captured.width == 808 && captured.height == 632;
    std::puts(passed ? "PASS: Borderless=0 preserves framed window and code" : "FAIL: framed mode");
    borderless = true;
    gameBase[build.windowedRva] = 0;
    CreateGameWindow(0, "FTG", "FTG", 0x90000000, 0, 0, 2560, 1440, nullptr, nullptr, nullptr, nullptr);
    passed = passed && !patchesApplied && MatchPatches(false) &&
             captured.left == 0 && captured.top == 0 && captured.width == 2560 && captured.height == 1440;
    std::puts(passed ? "PASS: fullscreen bypasses borderless changes" : "FAIL: fullscreen");
    gameBase[build.windowedRva] = 1;
    CreateGameWindow(0, "FTG", "FTG", 0x10000000, 0, 0, 808, 632, nullptr, nullptr, nullptr, nullptr);
    passed = passed && patchesApplied && MatchPatches(true) && captured.style == 0x90000000 &&
             captured.width == 800 && captured.height == 600 &&
             captured.left == (GetSystemMetrics(SM_CXSCREEN) - 800) / 2 &&
             captured.top == (GetSystemMetrics(SM_CYSCREEN) - 600) / 2;
    std::puts(passed ? "PASS: borderless centers client size and updates drawing/cursor offsets" : "FAIL: borderless");
    passed = WritePatches(false) && passed && MatchPatches(false);
    gameBase[build.patches[0].rva] = 0;
    passed = passed && !WritePatches(true) && !patchesApplied && !MatchesBuild(gameBase, 0x500000, build);
    std::puts(passed ? "PASS: patches reversible; mismatched bytes rejected" : "FAIL: patch safety");
    VirtualFree(gameBase, 0, MEM_RELEASE);
    gameBase = nullptr;
    }
    VS_FIXEDFILEINFO version = {};
    passed = ReadVersionResource(GetModuleHandleW(L"kernel32.dll"), version) && passed;
    std::puts(passed ? "PASS: PE version resource read without version.dll" : "FAIL: version resource");
    WIN32_FILE_ATTRIBUTE_DATA logAttributes = {};
    DWORD logStart = GetFileAttributesExW(L"FTGWindow.log", GetFileExInfoStandard, &logAttributes)
                     ? logAttributes.nFileSizeLow : 0;
    HMODULE proxy = LoadLibraryW(L"ddraw.dll");
    if (proxy == nullptr) {
        return 1;
    }
    auto createDraw = reinterpret_cast<DirectDrawFunction>(GetProcAddress(proxy, "DirectDrawCreate"));
    LPDIRECTDRAW draw = nullptr;
    HRESULT result = createDraw != nullptr ? createDraw(nullptr, &draw, nullptr) : E_FAIL;
    passed = passed && SUCCEEDED(result) && draw != nullptr;
    if (draw != nullptr) {
        const bool rendererPassed = Video::TestRenderer(draw, WriteLog);
        std::puts(rendererPassed ? "PASS: DX11 RGB565, window offset, frame upload and bitmap format" : "FAIL: DX11");
        passed = passed && rendererPassed;
        draw->Release();
    }
    FreeLibrary(proxy);
    std::puts(passed ? "PASS: built DLL forwards DirectDrawCreate to system DirectDraw" : "FAIL: proxy forwarding");
    HANDLE log = CreateFileW(L"FTGWindow.log", GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    char session[8192] = {};
    DWORD read = 0;
    bool logRead = false;
    if (log != INVALID_HANDLE_VALUE) {
        if (SetFilePointer(log, static_cast<LONG>(logStart), nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER) {
            logRead = ReadFile(log, session, sizeof(session) - 1, &read, nullptr) != FALSE;
        }
        CloseHandle(log);
    }
    passed = passed && logRead && read > 0 && std::strstr(session, "DLL_PROCESS_ATTACH") != nullptr &&
             std::strstr(session, proxyVersion) != nullptr && std::strstr(session, "Game executable:") != nullptr &&
             std::strstr(session, "Game file version=") != nullptr &&
             std::strstr(session, "Window hook disabled: unsupported") != nullptr &&
             std::strstr(session, "System DirectDraw: DirectDrawCreate forwarding ready") != nullptr &&
             std::strstr(session, "DirectDrawCreate: HRESULT=0x00000000") != nullptr &&
             std::strstr(session, "DLL_PROCESS_DETACH") != nullptr;
    std::puts(passed ? "PASS: fresh DLL session logs version, host, hook rejection, forwarding and unload" : "FAIL: startup log");
    return passed ? 0 : 1;
}
#endif
