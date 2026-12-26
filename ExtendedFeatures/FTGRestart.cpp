#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cwchar>
#include <string>

namespace {
int Error(HWND owner, const wchar_t* message) {
    MessageBoxW(owner, message, L"FTG Graphics Extender", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    return 1;
}

// Only the FTG window in this installation can be restarted. Keep a handle
// to the original process so a recycled PID cannot satisfy the wait.
int Restart(HWND window, HANDLE game, wchar_t* command) {
    wchar_t path[MAX_PATH]{};
    DWORD size = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!size || size >= MAX_PATH) return 1;
    const auto* slash = wcsrchr(path, L'\\');
    if (!slash) return 1;
    const std::wstring directory(path, slash - path);
    const auto exe = directory + L"\\FTG.exe";
    size = MAX_PATH;
    if (!QueryFullProcessImageNameW(game, 0, path, &size) || _wcsicmp(path, exe.c_str()))
        return Error(nullptr, L"Restart requires FTGRestart.exe beside FTG.exe.");

    if (!PostMessageW(window, WM_CLOSE, 0, 0))
        return Error(window, L"Could not request a normal game exit.");
    if (WaitForSingleObject(game, 15000) != WAIT_OBJECT_0)
        return Error(nullptr, L"The game did not close in time. Restart cancelled.");

    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    std::wstring original(command);
    if (!CreateProcessW(exe.c_str(), original.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        directory.c_str(), &startup, &process))
        return Error(nullptr, L"Could not reopen FTG.exe. Please start it manually.");
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    // The part after the window ID is the original, unmodified game command line.
    wchar_t* tail = nullptr;
    const auto id = wcstoul(args, &tail, 10);
    if (!id || !tail || *tail != L' ' || !tail[1]) return 1;
    const auto window = reinterpret_cast<HWND>(id);
    DWORD pid = 0;
    if (!GetWindowThreadProcessId(window, &pid) || !pid) return 1;
    HANDLE game = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!game) return Error(window, L"Could not wait for the game to close.");
    const int result = Restart(window, game, tail + 1);
    CloseHandle(game);
    return result;
}
