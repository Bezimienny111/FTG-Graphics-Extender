#pragma once
#include <windows.h>
#include <cstring>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <charconv>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <execution>
#include <atomic>
#include <emmintrin.h>
#include "../../Compatibility/MapRenderProfile.h"
#include "../renderer.h"

namespace Water {
// Keep each option's bit in the same position in the UI and the render snapshot.
enum Option : unsigned {
    Waves = 1u << 0,
    Glints = 1u << 1,
    Coast = 1u << 2,
    CloudLayer = 1u << 3,
    Shadows = 1u << 4,
    Paper = 1u << 5,
    Relief = 1u << 6,
    Snow = 1u << 7,
    Rivers = 1u << 8,
    Depth = 1u << 9,
    Mist = 1u << 10,
    Autumn = 1u << 11,
    Dust = 1u << 12,
    Storms = 1u << 13,
    Ice = 1u << 14,
    Borders = 1u << 15,
    Home = 1u << 16,
    War = 1u << 17,
    Occupied = 1u << 18,
    Selected = 1u << 19,
    Raised = 1u << 20,
    Smoke = 1u << 21,
    Lights = 1u << 22,
    March = 1u << 23,
    Wake = 1u << 24,
    Siege = 1u << 25,
    Battle = 1u << 26,
    Loot = 1u << 27,
    Birds = 1u << 28,
    Land = Paper | Relief | Snow,
    Atmosphere = Mist | Dust | Storms,
    Weather = Atmosphere | Autumn | Ice,
    Politics = Borders | Home | War | Occupied | Selected | Raised,
    Activity = Smoke | Lights | March | Wake | Siege | Battle | Loot | Birds
};
struct Effect {
    const wchar_t* key;
    const char* label;
    bool initial;
    const char* hint;
    bool enabled = initial;
};
inline Effect effects[] = {
    {L"AnimatedWater", "WATER WAVES", false, "Animates small waves across open water."},
    {L"SunGlints", "SUN GLINTS", true, "Adds brief reflections of sunlight on the sea."},
    {L"CoastFoam", "SHALLOWS", true, "Lightens coastal water and adds breaking foam."},
    {L"MapClouds", "CLOUDS", false, "Moves a layer of clouds across the map."},
    {L"CloudShadows", "SHADOWS", true, "Moves soft shadows over the ground, even with clouds off."},
    {L"Parchment", "PARCHMENT", true, "Adds a fine paper texture to land."},
    {L"Relief", "RELIEF", true, "Shades hills and mountains to show slopes."},
    {L"SeasonalSnow", "SNOW & FROST", true, "Snow melts over 18 campaign days on the terrain map."},
    {L"RiverFlow", "RIVERS", true, "Adds moving highlights to river provinces."},
    {L"OceanDepth", "SEA DEPTH", true, "Darkens the sea away from the coast."},
    {L"MorningMist", "MIST", false, "Adds patches of drifting morning mist."},
    {L"AutumnWoods", "AUTUMN", false, "Warms forest colors in autumn using the campaign date."},
    {L"Sandstorms", "SANDSTORMS", false, "Blows clouds of sand across desert provinces."},
    {L"Precipitation", "RAIN / SNOW", false, "Regional showers, downpours and snow follow the campaign date."},
    {L"SeaIce", "SEA ICE", false, "Adds ice near snowy coasts as winter sets in."},
    {L"BorderShade", "BORDERS", true, "Shades the inner edges of national borders."},
    {L"HomeGlow", "HOME GLOW", false, "Traces your country's borders in gold."},
    {L"WarFront", "WAR FRONT", false, "Marks visible fighting, sieges and contested borders in red."},
    {L"Occupation", "OCCUPIED", false, "Hatches visible provinces held by another country."},
    {L"Selection", "SELECTED", false, "Highlights the selected province with a pale outline."},
    {L"RaisedRealm", "EMBOSS", false, "Adds light and shade along borders to raise the land."},
    {L"CitySmoke", "CITY SMOKE", true, "Adds rising chimney smoke to visible towns."},
    {L"CityLights", "CITY LIGHTS", false, "Adds warm flickering lights around visible towns."},
    {L"MarchDust", "ARMY DUST", false, "Leaves dust after a visible army changes province."},
    {L"FleetWake", "WAKE", true, "Leaves a short wake after a visible fleet changes sea zone."},
    {L"SiegeFire", "SIEGES", false, "Shows fire and smoke at visible sieges and assaults."},
    {L"BattleFlash", "BATTLES", false, "Adds brief flashes where a battle is visible."},
    {L"LootFire", "FIRES", true, "Shows fires in visible looted provinces."},
    {L"PortBirds", "GULLS", false, "Animates gulls near visible ports."},
    {L"SunLight", "LIGHTING", false, "Adds directional sunlight to the map."},
    {L"Bloom", "BLOOM", false, "Adds a soft glow to bright parts of the map."},
    {L"Sharpen", "SHARPEN", false, "Sharpens fine details and edges on the map."},
    {L"HighClouds", "HIGH CLOUDS", false, "Adds a second layer of moving high clouds."},
    {L"OceanLight", "OCEAN LIGHT", false, "Adds moving light only to sea provinces."},
};
inline constexpr int effectCount = _countof(effects);
inline constexpr int gpuFirst = 29;
struct Page { const char* title; int first, count; };
inline constexpr Page pages[] = {
    {"MAP", 0, 8}, {"NATURE", 8, 7}, {"BORDERS", 15, 6}, {"LIFE", 21, 8}, {"STYLE", gpuFirst, 5}
};
inline constexpr int pageCount = _countof(pages);
enum Style : unsigned { Classic, Enhanced, OldAtlas, Royal, Natural, Player };
struct Preset { const char* name; unsigned flags, gpu; };
inline constexpr Preset presets[] = {
    {"CLASSIC", 0, 0},
    {"ENHANCED", Waves | Glints | Coast | CloudLayer | Shadows | Land | Rivers | Depth | Borders | Smoke | Loot | Wake, 0},
    {"OLD ATLAS", Paper | Relief | Borders | Raised | Selected | Occupied | Depth, 4},
    {"ROYAL", Borders | Home | War | Selected | Raised | Occupied | Smoke | Siege | Loot | Battle | Lights | March | Wake | Glints | Coast, 6},
    {"NATURAL", Waves | Glints | Coast | CloudLayer | Shadows | Relief | Snow | Weather | Rivers | Depth | Activity, 31},
    {"PLAYER", 0, 0},
};
inline unsigned style = Player;
inline unsigned playerGrade = Enhanced;
inline constexpr const wchar_t* presetSection = L"MapPreset";

inline constexpr unsigned GradeFor(unsigned current, unsigned saved) {
    return current == Player ? saved : current;
}

inline unsigned GpuOptions() {
    unsigned flags = 0;
    for (int i = gpuFirst; i < effectCount; ++i)
        if (effects[i].enabled) flags |= 1u << (i - gpuFirst);
    return flags;
}

inline unsigned Options() {
    unsigned flags = 0;
    for (int i = 0; i < gpuFirst; ++i)
        if (effects[i].enabled) flags |= 1u << i;
    const auto grade = GradeFor(style, playerGrade);
    if (grade >= OldAtlas) flags |= grade << gpuFirst;
    if (!flags && Video::active != Video::Renderer::DirectDraw && GpuOptions()) flags = 1u << gpuFirst;
    return flags;
}

// Keep the original [Graphics] keys as the player's personal profile, including upgrades.
inline void Configure(const wchar_t* path) {
    style = GetPrivateProfileIntW(presetSection, L"Active", Player, path);
    if (style > Player) style = Player;
    playerGrade = GetPrivateProfileIntW(L"Graphics", L"MapStyle", Enhanced, path);
    if (playerGrade >= Player) playerGrade = Enhanced;
    const auto& preset = presets[style];
    for (int i = 0; i < effectCount; ++i) {
        auto& e = effects[i];
        const unsigned bits = i < gpuFirst ? preset.flags : preset.gpu;
        const bool fallback = style == Player ? e.initial :
            (bits & (1u << (i < gpuFirst ? i : i - gpuFirst))) != 0;
        e.enabled = GetPrivateProfileIntW(style == Player ? L"Graphics" : presetSection,
                                           e.key, fallback ? 1 : 0, path) == 1;
    }
}

inline bool CyclePreset(const wchar_t* path) {
    const auto next = (style + 1) % _countof(presets);
    // Replace only the temporary overrides. The double null terminates the INI section.
    wchar_t entry[] = L"Active=0\0";
    entry[7] = static_cast<wchar_t>(L'0' + next);
    if (!WritePrivateProfileSectionW(presetSection, entry, path)) return false;
    Configure(path);
    return style == next;
}

inline bool ToggleEffect(bool& enabled, const wchar_t* key, const wchar_t* path,
                         const wchar_t* section = L"Graphics") {
    if (!WritePrivateProfileStringW(section, key, enabled ? L"0" : L"1", path)) return false;
    enabled = !enabled;
    return true;
}
inline int waveStrength = 125;
inline unsigned waveDuration = 8;

// FTG indexes the live RGB palette by (shade << 6) | scale.
// 27 is Water and bit 5 selects the dimmed version under fog of war.
struct WaterMask {
    BYTE strength[65536];
    BYTE land[65536];
    static constexpr int paletteSize = 128 * 64;
    WORD previous[paletteSize]{};
    WORD terrainIndex[65536]{};

    bool Refresh(const WORD* palette) {
        if (!std::memcmp(previous, palette, sizeof(previous))) return false;
        std::memcpy(previous, palette, sizeof(previous));
        std::memset(strength, 0, sizeof(strength));
        std::memset(land, 0, sizeof(land));
        // Recover the terrain shade and fog bit from the original 16-bit pixel.
        // Prefer central shades when several shades round to the same color.
        std::memset(terrainIndex, 0xff, sizeof(terrainIndex));
        for (int d = 63; d >= 0; --d) {
            for (int shade : {63 - d, 64 + d}) {
                for (int slot = 0; slot < 64; ++slot) {
                    if ((slot & 31) >= 27) continue;
                    const WORD index = static_cast<WORD>(shade * 64 + slot);
                    terrainIndex[palette[index]] = index;
                }
            }
        }
        terrainIndex[0] = terrainIndex[0xffff] = 0xffff;
        // Skip the pale transition into terra incognita and the deepest outlines.
        for (int shade = 24; shade < 61; ++shade) {
            strength[palette[shade * 64 + 27]] = static_cast<BYTE>((12 * waveStrength + 50) / 100);
            strength[palette[shade * 64 + 59]] = static_cast<BYTE>((6 * waveStrength + 50) / 100);
        }
        // Some themes use a shade of blue for land too. Reject ambiguous pixels.
        for (int i = 0; i < 64 * 64; ++i) {
            if ((i & 31) == 27) continue;
            strength[palette[i]] = 0;
            const int shade = i >> 6;
            if (shade >= 4 && shade < 61) land[palette[i]] = (i & 32) ? 1 : 2;
        }
        strength[0] = land[0] = 0;
        for (int shade = 0; shade < 64; ++shade) {
            land[palette[shade * 64 + 27]] = 0;
            land[palette[shade * 64 + 59]] = 0;
        }
        return true;
    }
};

inline unsigned Mix(unsigned n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

// Target channels are 5-bit. Weight runs from 0 to 32.
inline WORD Blend(WORD pixel, int red, int green, int blue, int weight, bool rgb555) {
    const int shift = rgb555 ? 10 : 11;
    const int base = 32 - weight;
    const int r = (((pixel >> shift) & 31) * base + red * weight + 16) >> 5;
    const int g = (((pixel >> 5) & (rgb555 ? 31 : 63)) * base +
                   (rgb555 ? green : green * 2) * weight + 16) >> 5;
    const int b = ((pixel & 31) * base + blue * weight + 16) >> 5;
    return static_cast<WORD>((r << shift) | (g << 5) | b);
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

struct InputRow {
    const WORD* pixels = nullptr;
    bool unchanged = false;
};

inline void DrawWaves(const InputRow* source, WORD* pixels, int pitch, int width, int height, int left, int top,
                 int worldWidth, DWORD ticks, bool rgb555, const WaterMask& mask, int first, int end, unsigned options) {
    // One small wave per jittered cell. Both the seed and the phase are independent
    // of the camera and of the game's random generator.
    // Include crests crossing a band boundary, but only touch this band's rows.
    const int firstCell = first > 16 ? (top + first - 16) / 16 : top / 16;
    for (int row = firstCell; row * 16 < top + end + 16 && row * 16 < top + height; ++row) {
        for (int col = left / 32 - 1; col * 32 < left + width + 32; ++col) {
            const unsigned cell = static_cast<unsigned>((col + worldWidth / 32) % (worldWidth / 32));
            const unsigned seed = Mix(cell + static_cast<unsigned>(row) * 65537u);
            const unsigned period = waveDuration * (800 + ((seed >> 3) % 401));
            const float phase = ((ticks + seed) % period) * 2.0f / period - 1.0f;
            const float envelope = 1.0f - phase * phase;
            const float fade = envelope * envelope * (3 - 2 * envelope);
            if (fade < 0.015f) continue;
            const float flash = ((ticks + (seed >> 5)) % 2400) / 1200.0f - 1.0f;
            const float sparkle = (options & Glints) ? 1.0f - 5.0f * flash * flash : 0.0f;
            if (!(options & Waves) && sparkle <= 0) continue;
            const float cx = col * 32 - left + 3 + static_cast<int>((seed >> 12) % 27) + phase * 12;
            const float cy = row * 16 - top + 2 + static_cast<int>((seed >> 18) % 13) + phase * 5;
            // Even the longest tilted crest and its reflection stay inside this range.
            if (cy < first - 6 || cy >= end + 7) continue;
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
                if (line + 2 < first || line - 3 >= end) continue;
                WORD* ridge = pixels + line * pitch + px;
                // Clip each column separately. A shoreline, border or another crest
                // crossing the wave must never switch the entire ripple off.
                const float amplitude = fade * (1.0f - u * u);
                const float fraction = curve - line;
                auto apply = [&](int dy, float weight) {
                    if (line + dy < first || line + dy >= end) return;
                    WORD* pixel = ridge + dy * pitch;
                    const int strength = water[source[line + dy].pixels[px]];
                    if (!strength) return;
                    const float light = amplitude * strength * weight;
                    const int amount = static_cast<int>(light + (light > 0 ? 0.5f : -0.5f));
                    if ((options & Waves) && amount) *pixel = Tint(*pixel, amount, rgb555);
                    const float spot = 1.0f - 6.0f * (u - flash) * (u - flash);
                    if (sparkle > 0 && spot > 0 && light > 0) {
                        const int glow = static_cast<int>(light * sparkle * spot * 1.6f + 0.5f);
                        *pixel = Blend(*pixel, 31, 30, 21, glow > 27 ? 27 : glow, rgb555);
                    }
                };
                if ((line - 4 < first || water[source[line - 4].pixels[px]]) &&
                    (line + 4 >= end || water[source[line + 4].pixels[px]])) {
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
    BYTE shadows[height][width];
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

        // Blur the density before encoding either layer, wrapping at tile edges.
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                int sum = 0;
                for (int dy = -6; dy <= 6; dy += 6)
                    for (int dx = -6; dx <= 6; dx += 6)
                        sum += texture[(y + dy) & (height - 1)][(x + dx) & (width - 1)];
                shadows[y][x] = static_cast<BYTE>(sum / 9);
            }
        }
        for (int y = 0; y < height; ++y) {
            Encode(texture[y], 12);
            Encode(shadows[y], -6);
        }
    }

    static void Encode(BYTE* row, int peak) {
        int gap = 0;
        for (int x = width - 1; x >= 0; --x) {
            const int density = row[x] - 151;
            const int amount = density <= 0 ? 0 : (density >= 40 ? peak : density * peak / 40);
            if (!amount) {
                if (gap < 127) ++gap;
                row[x] = static_cast<BYTE>(128 + gap);
            } else {
                row[x] = static_cast<BYTE>(16 + amount);
                gap = 0;
            }
        }
    }

    void Draw(const BYTE layer[][width], WORD* pixels, int pitch, int w, int h,
              int left, int top, DWORD tick, bool rgb555) const {
        const int offset = left - static_cast<int>(tick / 80);
        const int detail = left - static_cast<int>(tick / 59);
        const int shift = rgb555 ? 10 : 11;
        for (int y = 0; y < h; ++y) {
            auto* row = pixels + y * pitch;
            const int v = top + y + static_cast<int>(tick / 360);
            const auto* sky = layer[v & (height - 1)];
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
                    const int amount = r > b ? opacity / 2 : opacity;
                    if (amount) row[x] = Tint(row[x], amount, rgb555);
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

#include "landscape.inl"
#include "map_frames.inl"

// Map pass 2. Modify the destination only, never FTG's scrolling
// terrain cache. The normal sprite, map label and interface passes follow.
inline void __stdcall CopyMap(int x, int y, int scrollX, int scrollY, BYTE* target) {
    Video::mapFilter = {};
    const auto& renderer = *activeRenderer;
    const auto& surface = renderer.surface;
    using Copy = void (__stdcall*)(int, int, int, int, BYTE*);
    const auto began = Video::performanceLog ? Video::MapTiming::Now() : 0;
    reinterpret_cast<Copy>(gameImage + renderer.copyMapRva)(x, y, scrollX, scrollY, target);
    const auto copied = Video::performanceLog ? Video::MapTiming::Now() : 0;
    const unsigned options = Options();
    int gpu = Video::active == Video::Renderer::DirectDraw ? 0 : static_cast<int>(GpuOptions());
    if (!options && Video::performanceLog)
        Video::timing.Record(0, began, copied, Video::performanceLog);
    if (!options || !target || target != Read<BYTE*>(gameImage, renderer.destinationRva) ||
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
    static MapFrames frames;
    const bool weather = (options & Atmosphere) && !format && Video::active != Video::Renderer::DirectDraw &&
                         width <= Video::weatherWidth && end - first <= Video::weatherHeight;
    if (weather) {
        if (options & Mist) gpu |= 32;
        if (options & Dust) gpu |= 64;
        if (options & Storms) gpu |= 128;
    }
    const bool compose = gpu && !format && Video::gpuComposite && Video::canComposite &&
                         width <= Video::weatherWidth && end - first <= Video::weatherHeight;
    const MapView view{left, top + first, width, end - first, worldWidth, zoom, format == 1, options, GetTickCount(),
                       (gpu & 16) != 0 && format == 0, weather, compose};
    const bool capture = frames.Begin(view, reinterpret_cast<const WORD*>(gameImage + renderer.paletteRva));
    const auto prepared = Video::performanceLog ? Video::MapTiming::Now() : 0;
    if (!compose || capture) {
        const auto methods = Read<const DWORD*>(target, surface.vtableOffset);
        auto* pixels = reinterpret_cast<WORD* (__thiscall*)(BYTE*)>(methods[surface.lockSlot])(target);
        if (!pixels) return;
        const int pitch = Read<int>(target, surface.pitchOffset) / 2;
        if (pitch >= x + width)
            frames.Composite(view, pixels + (y + first) * pitch + x, pitch, capture);
        reinterpret_cast<void (__thiscall*)(BYTE*)>(methods[surface.unlockSlot])(target);
        if (pitch < x + width) return;
    }
    const auto& ready = frames.ready;
    const auto& old = ready.view;
    const auto* zones = ready.zones.empty() ? nullptr : ready.zones.data();
    const int filters = (zones ? gpu : gpu & 15) | (compose ? Video::composeFlag : 0);
    if (filters && !view.rgb555 && view.Compatible(old) && view.tick - old.tick <= 1000) {
        const int dx = MapFrames::ScrollDelta(left - old.left, worldWidth);
        const int dy = view.top - old.top;
        Video::mapFilter = {{x - dx, y + first - dy, old.width, old.height,
            old.left, old.top, static_cast<int>(view.tick), filters, 0, 0, 0, 1 << zoom,
            x, y + first, x + width, y + end},
            ready.output.data(), zones, weather && zones ? Landscape::Textures().wind : nullptr,
            ready.generation, ready.zoneGeneration, ready.original, ready.originalGeneration};
    }
    if (Video::performanceLog) {
        if (compose && !capture) ++Video::timing.skippedLocks;
        Video::timing.prepare.Add(prepared - copied);
        Video::timing.composite.Add(Video::MapTiming::Now() - prepared);
    }
    if (capture) frames.Submit();
    if (Video::performanceLog) Video::timing.Record(options, began, copied, Video::performanceLog, gpu);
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
                             renderer.worldTopRva, renderer.worldWidthRva, renderer.worldHeightRva,
                             renderer.provincesRva, renderer.provinceCountRva, renderer.terrainsRva,
                             renderer.terrainsRva + 8, renderer.modNameRva + 0x18, renderer.modPrefixRva + 0x18,
                             renderer.layerFlagsRva, renderer.selectedProvinceRva, renderer.playerRva, renderer.clockRva};
    for (DWORD rva : globals) {
        if (!fits(rva, sizeof(DWORD))) return false;
    }
    return fits(renderer.copyCallRva, callSize) && fits(renderer.copyMapRva, 1) &&
           fits(renderer.layerFlagsRva - sizeof(DWORD), sizeof(DWORD)) &&
           fits(renderer.paletteRva, WaterMask::paletteSize * sizeof(WORD)) &&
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
