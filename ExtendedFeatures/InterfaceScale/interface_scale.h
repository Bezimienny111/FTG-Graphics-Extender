#pragma once
#include <windows.h>
#include <algorithm>
#include <cwchar>
#include "../../Compatibility/MapRenderProfile.h"

namespace InterfaceScale {

constexpr int minimum = 100;
constexpr int maximum = 200;
constexpr int step = 10;
constexpr int sidebarNavigationHeight = 64;
constexpr int sidebarBottom = 600;
constexpr int minimumMapWidth = 420;

inline int requested = minimum;
inline int toolbarRequested = minimum;
inline wchar_t iniPath[MAX_PATH] = {};
inline RECT sidebar = {};
inline int sidebarWidth = 0;
inline bool ready = false;
inline bool sidebarDrag = false;

inline int Normalize(int percent) {
    return std::clamp(percent, minimum, maximum) / step * step;
}

inline void Configure(const wchar_t* path) {
    wcscpy_s(iniPath, path);
    requested = Normalize(static_cast<int>(GetPrivateProfileIntW(L"Window", L"UIScale", minimum, path)));
    toolbarRequested = Normalize(static_cast<int>(GetPrivateProfileIntW(L"Window", L"TopBarScale", minimum, path)));
}

inline bool ChangePercent(int& setting, const wchar_t* key, int by) {
    const int next = Normalize(setting + by);
    wchar_t buffer[8]{};
    swprintf_s(buffer, L"%d", next);
    if (!WritePrivateProfileStringW(L"Window", key, buffer, iniPath)) return false;
    setting = next;
    return true;
}

inline int Fit(int percent, int logicalWidth, int logicalHeight, int width, int height) {
    if (width < logicalWidth || height < logicalHeight) return minimum;
    return Normalize((std::min)({percent, width * 100 / logicalWidth, height * 100 / logicalHeight}));
}

inline bool Contains(const RECT& box, POINT point) {
    return point.x >= box.left && point.y >= box.top && point.x < box.right && point.y < box.bottom;
}

inline POINT ToLocal(POINT point, const RECT& scaled, int width, int height) {
    const auto convert = [](long delta, long source, long target) {
        return delta < 0 ? -1 - (-1 - delta) * source / target : delta * source / target;
    };
    return {convert(point.x - scaled.left, width, scaled.right - scaled.left),
            convert(point.y - scaled.top, height, scaled.bottom - scaled.top)};
}

inline POINT SidebarPoint(POINT physical, const RECT& scaled, int width) {
    auto logical = ToLocal(physical, scaled, width, sidebarBottom - scaled.top);
    if (scaled.top) {
        logical.y += scaled.top;
    } else {
        const long navBottom = sidebarNavigationHeight * scaled.bottom / sidebarBottom;
        if (physical.y >= navBottom) {
            logical.y = sidebarNavigationHeight + (physical.y - navBottom) *
                (sidebarBottom - sidebarNavigationHeight) / (scaled.bottom - navBottom);
        } else {
            logical.y = ToLocal(physical, {scaled.left, 0, scaled.right, navBottom}, width, sidebarNavigationHeight).y;
        }
    }
    return logical;
}

inline RECT Bounds(int x, int y, int width, int height, int percent) {
    return {x, y, x + width * percent / 100, y + height * percent / 100};
}

template<class T>
inline T Read(const BYTE* object, DWORD offset) {
    return *reinterpret_cast<const T*>(object + offset);
}

// The destination starts at or below the source. Copy from the bottom right
// so overlapping rows remain readable until they have been enlarged.
inline void Stretch(WORD* destination, const WORD* original, int pitch,
                    int width, int height, int targetWidth, int targetHeight) {
    for (int y = targetHeight - 1; y >= 0; --y) {
        const auto* source = original + y * height / targetHeight * pitch;
        auto* target = destination + y * pitch;
        for (int x = targetWidth - 1; x >= 0; --x) {
            target[x] = source[x * width / targetWidth];
        }
    }
}

template<class Draw>
inline bool PaintSurface(BYTE* surface, const MapRenderProfile::Surface& layout, const RECT& bounds, Draw draw) {
    if (!surface || bounds.left < 0 || bounds.top < 0 || bounds.right <= bounds.left || bounds.bottom <= bounds.top ||
        Read<int>(surface, layout.bytesPerPixelOffset) != 2 ||
        bounds.right > Read<int>(surface, layout.widthOffset) ||
        bounds.bottom > Read<int>(surface, layout.heightOffset)) return false;

    const auto* methods = Read<const DWORD*>(surface, layout.vtableOffset);
    using Lock = WORD* (__thiscall*)(BYTE*);
    using Unlock = void (__thiscall*)(BYTE*);
    auto* pixels = reinterpret_cast<Lock>(methods[layout.lockSlot])(surface);
    if (!pixels) return false;
    const int pitch = Read<int>(surface, layout.pitchOffset) / static_cast<int>(sizeof(WORD));
    if (pitch >= bounds.right) draw(pixels + bounds.top * pitch + bounds.left, pitch);
    reinterpret_cast<Unlock>(methods[layout.unlockSlot])(surface);
    return pitch >= bounds.right;
}

inline bool Enlarge(BYTE* surface, const MapRenderProfile::Surface& layout, const RECT& scaled,
                    int width, int height) {
    const int targetWidth = scaled.right - scaled.left;
    const int targetHeight = scaled.bottom - scaled.top;
    if (targetWidth == width && targetHeight == height) return true;
    if (targetWidth < width || targetHeight < height) return false;
    return PaintSurface(surface, layout, scaled, [&](WORD* pixels, int pitch) {
        Stretch(pixels, pixels, pitch, width, height, targetWidth, targetHeight);
    });
}

inline void ClearSidebar(int width) {
    sidebar = {};
    sidebarWidth = width;
}

} // namespace InterfaceScale
