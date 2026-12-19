#pragma once
#include <windows.h>
#include <cstring>
#include "../../Compatibility/MapRenderProfile.h"

namespace Water {
inline bool wavesEnabled = false;
inline bool cloudsEnabled = false;

inline bool ToggleEffect(bool& enabled, const wchar_t* key, const wchar_t* path) {
    if (!WritePrivateProfileStringW(L"Graphics", key, enabled ? L"0" : L"1", path)) return false;
    enabled = !enabled;
    return true;
}
inline int waveStrength = 125;
inline unsigned waveDuration = 8;

// FTG indexes the live RGB palette by (shade << 6) | scale.
// 27 is Water and bit 5 selects the dimmed version under fog of war.
struct WaterMask {
    BYTE strength[65536];

    void Refresh(const WORD* palette) {
        std::memset(strength, 0, sizeof(strength));
        // Skip the pale transition into terra incognita and the deepest outlines.
        for (int shade = 24; shade < 61; ++shade) {
            strength[palette[shade * 64 + 27]] = static_cast<BYTE>((12 * waveStrength + 50) / 100);
            strength[palette[shade * 64 + 59]] = static_cast<BYTE>((6 * waveStrength + 50) / 100);
        }
        // Some themes use a shade of blue for land too. Reject ambiguous pixels.
        for (int i = 0; i < 64 * 64; ++i) {
            if ((i & 31) != 27) strength[palette[i]] = 0;
        }
        strength[0] = 0;
    }
};

inline unsigned Mix(unsigned n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

// Blend toward pale sea foam or a darker trough without crossing channel bits.
inline WORD Tint(WORD pixel, int amount, bool rgb555) {
    const int shift = rgb555 ? 10 : 11;
    const int r = (pixel >> shift) & 31;
    const int g = (pixel >> 5) & (rgb555 ? 31 : 63);
    const int b = pixel & 31;
    const int weight = amount > 0 ? amount : -amount;
    const int red = r + ((amount > 0 ? 28 : 0) - r) * weight / 32;
    const int green = g + ((amount > 0 ? (rgb555 ? 30 : 60) : 0) - g) * weight / 32;
    const int blue = b + ((amount > 0 ? 31 : 0) - b) * weight / 32;
    return static_cast<WORD>((red << shift) | (green << 5) | blue);
}

inline void DrawWaves(WORD* pixels, int pitch, int width, int height, int left, int top,
                 int worldWidth, DWORD ticks, bool rgb555, const WaterMask& mask) {
    // One small wave per jittered cell. Both the seed and the phase are independent
    // of the camera and of the game's random generator.
    for (int row = top / 16; row * 16 < top + height; ++row) {
        for (int col = left / 32 - 1; col * 32 < left + width + 32; ++col) {
            const unsigned cell = static_cast<unsigned>((col + worldWidth / 32) % (worldWidth / 32));
            const unsigned seed = Mix(cell + static_cast<unsigned>(row) * 65537u);
            const unsigned period = waveDuration * (800 + ((seed >> 3) % 401));
            const float phase = ((ticks + seed) % period) * 2.0f / period - 1.0f;
            const float envelope = 1.0f - phase * phase;
            const float fade = envelope * envelope * (3 - 2 * envelope);
            if (fade < 0.015f) continue;
            const float cx = col * 32 - left + 3 + static_cast<int>((seed >> 12) % 27) + phase * 12;
            const float cy = row * 16 - top + 2 + static_cast<int>((seed >> 18) % 13) + phase * 5;
            const int radius = 6 + ((seed >> 25) & 7);
            const int x = static_cast<int>(cx);
            const auto& water = mask.strength;

            // Split the moving highlight between adjacent scanlines so it doesn't
            // jump by one pixel. A shorter broken reflection trails some crests.
            const float bend = (seed & 0x80000000u) ? 1.35f : -1.35f;
            const float tilt = (static_cast<int>(seed >> 28) - 8) * 0.12f;
            for (int i = -radius + 1; i <= radius; ++i) {
                const int px = x + i;
                if (px < 0 || px >= width) continue;
                const float u = (px - cx) / radius;
                const float curve = cy + bend * u * u + tilt * u;
                if (curve < 4 || curve >= height - 4) continue;
                const int line = static_cast<int>(curve);
                WORD* ridge = pixels + line * pitch + px;
                // Clip each column separately. A shoreline, border or another crest
                // crossing the wave must never switch the entire ripple off.
                const float amplitude = fade * (1.0f - u * u);
                const float fraction = curve - line;
                auto apply = [&](int dy, float weight) {
                    WORD* pixel = ridge + dy * pitch;
                    const int strength = water[*pixel];
                    if (!strength) return;
                    const float light = amplitude * strength * weight;
                    const int amount = static_cast<int>(light + (light > 0 ? 0.5f : -0.5f));
                    if (amount) *pixel = Tint(*pixel, amount, rgb555);
                };
                if (water[ridge[-4 * pitch]] && water[ridge[4 * pitch]]) {
                    apply(0, 1 - fraction);
                    apply(1, fraction - (1 - fraction) / 3);
                    apply(2, -fraction / 3);
                    if (seed & 1) {
                        const float trail = (u + 0.3f) * 2.2f;
                        const float glint = 0.5f * (1 - trail * trail);
                        if (glint > 0) {
                            apply(-3, glint * (1 - fraction));
                            apply(-2, glint * fraction);
                        }
                    }
                }
            }
        }
    }
}

// Periodic value noise. Bake light, shadow and runs of transparent sky
// once so drawing the map only costs work where clouds are visible.
struct Clouds {
    static constexpr int width = 2048;
    static constexpr int height = 1024;
    BYTE texture[height][width];
    BYTE wind[height / 8][width / 8];

    static float Smooth(float t) { return t * t * (3 - 2 * t); }

    Clouds() {
        std::memset(texture, 0, sizeof(texture));
        for (int size = 128, weight = 94; size >= 4; size /= 2, weight = weight * 2 / 3) {
            const int stepY = size / 2;
            auto sample = [=](int x, int y) {
                const unsigned key = (x % width) + (y % height) * width + size * width * height;
                return (Mix(key) & 255) * (weight / 255.0f);
            };
            for (int y = 0; y < height; ++y) {
                const int base = y - y % stepY;
                const float t = Smooth(static_cast<float>(y - base) / stepY);
                auto column = [=](int x) {
                    return sample(x, base) * (1 - t) + sample(x, base + stepY) * t;
                };
                float a = column(0);
                for (int x = 0; x < width; x += size) {
                    const float b = column(x + size);
                    for (int i = 0; i < size; ++i) {
                        const float u = Smooth(static_cast<float>(i) / size);
                        texture[y][x + i] += static_cast<BYTE>(a + (b - a) * u);
                    }
                    a = b;
                }
            }
        }
        // A slower, coarser layer modulates the opacity over time.
        for (int y = 0; y < height / 8; ++y)
            for (int x = 0; x < width / 8; ++x)
                wind[y][x] = static_cast<BYTE>(texture[y * 8][x * 8] / 8);

        BYTE wrap[9][width];
        std::memcpy(wrap, texture + height - 9, sizeof(wrap));
        for (int y = height - 1; y >= 0; --y) {
            const auto* shadow = y < 9 ? wrap[y] : texture[y - 9];
            int gap = 0;
            for (int x = width - 1; x >= 0; --x) {
                const int sky = texture[y][x] - 151;
                const int shade = shadow[(x - 12) & (width - 1)] - 156;
                const int light = sky > 0 ? (sky > 40 ? 12 : sky * 3 / 10) : 0;
                const int dark = shade > 0 ? (shade > 40 ? 5 : shade / 8) : 0;
                if (light == dark) {
                    if (gap < 127) ++gap;
                    texture[y][x] = static_cast<BYTE>(128 + gap);
                } else {
                    texture[y][x] = static_cast<BYTE>(light - dark + 16);
                    gap = 0;
                }
            }
        }
    }

    void Draw(WORD* pixels, int pitch, int w, int h, int left, int top, DWORD tick, bool rgb555) const {
        const int offset = left - static_cast<int>(tick / 80);
        const int detail = left - static_cast<int>(tick / 59);
        const int shift = rgb555 ? 10 : 11;
        for (int y = 0; y < h; ++y) {
            auto* row = pixels + y * pitch;
            const int v = top + y + static_cast<int>(tick / 360);
            const auto* sky = texture[v & (height - 1)];
            const auto* windRow = wind[((v + 421) & (height - 1)) / 8];
            for (int x = 0; x < w;) {
                const int sample = sky[(x + offset) & (width - 1)];
                if (sample >= 128) {
                    x += sample - 128;
                    continue;
                }
                const int r = (row[x] >> shift) & 31;
                const int b = row[x] & 31;
                // Keep black ink and unexplored parchment clear.
                if (r + b >= 7 && !(r >= 30 && b >= 26)) {
                    const int drift = windRow[((x + detail) & (width - 1)) / 8];
                    const int opacity = (sample - 16) * (drift + 16) / 32;
                    row[x] = Tint(row[x], r > b ? opacity / 2 : opacity, rgb555);
                }
                ++x;
            }
        }
    }
};

template<typename T>
inline T Read(const BYTE* ptr, DWORD offset) {
    return *reinterpret_cast<const T*>(ptr + offset);
}

inline BYTE* gameImage = nullptr;
inline const MapRenderProfile* activeRenderer = nullptr;

// FTG rounds the map bounds up to whole tiles (e.g. 1088 rows at 1080p).
inline constexpr int VisibleSpan(int start, int mapEnd, int surfaceEnd) {
    const int end = mapEnd < surfaceEnd ? mapEnd : surfaceEnd;
    return start >= 0 && start < end ? end - start : 0;
}

// Map pass 2. Modify the destination only, never FTG's scrolling
// terrain cache. The normal sprite, map label and interface passes follow.
inline void __stdcall CopyMap(int x, int y, int scrollX, int scrollY, BYTE* target) {
    const auto& renderer = *activeRenderer;
    const auto& surface = renderer.surface;
    using Copy = void (__stdcall*)(int, int, int, int, BYTE*);
    reinterpret_cast<Copy>(gameImage + renderer.copyMapRva)(x, y, scrollX, scrollY, target);
    if ((!wavesEnabled && !cloudsEnabled) || !target || target != Read<BYTE*>(gameImage, renderer.destinationRva) ||
        Read<int>(target, surface.bytesPerPixelOffset) != 2) return;
    const int width = VisibleSpan(x, Read<int>(gameImage, renderer.viewRightRva), Read<int>(target, surface.widthOffset));
    const int height = VisibleSpan(y, Read<int>(gameImage, renderer.viewBottomRva), Read<int>(target, surface.heightOffset));
    const int zoom = Read<int>(gameImage, renderer.zoomRva);
    const int format = Read<int>(gameImage, renderer.pixelFormatRva);
    if (zoom < 0 || zoom > 4 || (format != 0 && format != 1) ||
        width == 0 || height == 0) return;

    const int left = Read<int>(gameImage, renderer.worldLeftRva) >> zoom;
    const int top = Read<int>(gameImage, renderer.worldTopRva) >> zoom;
    const int worldWidth = Read<int>(gameImage, renderer.worldWidthRva) >> zoom;
    const int worldHeight = Read<int>(gameImage, renderer.worldHeightRva) >> zoom;
    if (worldWidth < 32 || left < 0 || worldHeight <= 0) return;
    // At either pole the camera can be centered on the last row of the
    // world. Only the out-of-map strip should be left untouched.
    const int first = top < 0 ? -top : 0;
    const int end = top + height > worldHeight ? worldHeight - top : height;
    if (first >= end) return;
    static WaterMask mask;
    if (wavesEnabled) mask.Refresh(reinterpret_cast<const WORD*>(gameImage + renderer.paletteRva));
    const Clouds* clouds = nullptr;
    if (cloudsEnabled) {
        static const Clouds sky;
        clouds = &sky;
    }
    const auto methods = Read<const DWORD*>(target, surface.vtableOffset);
    auto* pixels = reinterpret_cast<WORD* (__thiscall*)(BYTE*)>(methods[surface.lockSlot])(target);
    if (!pixels) return;
    const int pitch = Read<int>(target, surface.pitchOffset) / 2;
    if (pitch >= x + width) {
        WORD* map = pixels + (y + first) * pitch + x;
        const DWORD tick = GetTickCount();
        if (wavesEnabled) {
            DrawWaves(map, pitch, width, end - first, left, top + first, worldWidth, tick, format == 1, mask);
        }
        if (clouds) clouds->Draw(map, pitch, width, end - first, left, top + first, tick, format == 1);
    }
    reinterpret_cast<void (__thiscall*)(BYTE*)>(methods[surface.unlockSlot])(target);
}

inline constexpr DWORD callSize = 1 + sizeof(DWORD);

inline DWORD OriginalDisplacement(const MapRenderProfile& renderer) {
    return renderer.copyMapRva - (renderer.copyCallRva + callSize);
}

inline bool MatchesCall(const BYTE* call, DWORD displacement) {
    return *call == 0xE8 && std::memcmp(call + 1, &displacement, sizeof(displacement)) == 0;
}

inline bool MatchesRenderer(const BYTE* image, SIZE_T size, const MapRenderProfile& renderer) {
    const auto fits = [size](DWORD rva, SIZE_T length) {
        return rva < size && length <= size - rva;
    };
    const DWORD globals[] = {renderer.destinationRva, renderer.viewRightRva, renderer.viewBottomRva,
                             renderer.zoomRva, renderer.pixelFormatRva, renderer.worldLeftRva,
                             renderer.worldTopRva, renderer.worldWidthRva, renderer.worldHeightRva};
    for (DWORD rva : globals) {
        if (!fits(rva, sizeof(DWORD))) return false;
    }
    return fits(renderer.copyCallRva, callSize) && fits(renderer.copyMapRva, 1) &&
           fits(renderer.paletteRva, 64 * 64 * sizeof(WORD)) &&
           MatchesCall(image + renderer.copyCallRva, OriginalDisplacement(renderer));
}

inline DWORD HookDisplacement(const BYTE* call) {
    return reinterpret_cast<DWORD>(&CopyMap) - reinterpret_cast<DWORD>(call + callSize);
}

inline bool WriteCall(BYTE* call, DWORD displacement, const DWORD* rollback) {
    DWORD protection = 0;
    if (!VirtualProtect(call, callSize, PAGE_EXECUTE_READWRITE, &protection)) return false;
    std::memcpy(call + 1, &displacement, sizeof(displacement));
    FlushInstructionCache(GetCurrentProcess(), call, callSize);
    DWORD ignored = 0;
    if (!VirtualProtect(call, callSize, protection, &ignored)) {
        if (rollback) {
            std::memcpy(call + 1, rollback, sizeof(*rollback));
            FlushInstructionCache(GetCurrentProcess(), call, callSize);
        }
        VirtualProtect(call, callSize, protection, &ignored);
        return false;
    }
    return true;
}

inline bool Install(BYTE* image, SIZE_T size, const MapRenderProfile& renderer) {
    if (activeRenderer) return activeRenderer == &renderer && gameImage == image;
    if (reinterpret_cast<DWORD>(image) != 0x400000 || !MatchesRenderer(image, size, renderer)) return false;
    auto* call = image + renderer.copyCallRva;
    const DWORD original = OriginalDisplacement(renderer);
    gameImage = image;
    activeRenderer = &renderer;
    if (WriteCall(call, HookDisplacement(call), &original)) return true;
    activeRenderer = nullptr;
    gameImage = nullptr;
    return false;
}

inline bool Restore() {
    if (!activeRenderer) return true;
    auto* call = gameImage + activeRenderer->copyCallRva;
    if (!MatchesCall(call, HookDisplacement(call)) ||
        !WriteCall(call, OriginalDisplacement(*activeRenderer), nullptr)) return false;
    activeRenderer = nullptr;
    gameImage = nullptr;
    return true;
}
}
