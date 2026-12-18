#pragma once
#include "interface_scale.h"
#include <array>

namespace InterfaceScale {

constexpr int tooltipMargin = 4;
constexpr int tooltipSourceWidth = 368;
constexpr int tooltipSourceHeight = 600;

inline bool tooltipReady = false;

inline RECT PlaceTooltip(POINT origin, int width, int height, int screenWidth, int screenHeight, int percent) {
    const int scale = Fit(percent, width, height, screenWidth - 2 * tooltipMargin, screenHeight - 2 * tooltipMargin);
    const int placedWidth = width * scale / 100;
    const int placedHeight = height * scale / 100;
    const int left = std::clamp(int(origin.x), tooltipMargin,
        (std::max)(tooltipMargin, screenWidth - placedWidth - tooltipMargin));
    const int top = std::clamp(int(origin.y), tooltipMargin,
        (std::max)(tooltipMargin, screenHeight - placedHeight - tooltipMargin));
    return {left, top, left + placedWidth, top + placedHeight};
}

struct TooltipSample {
    int first;
    int second;
    int weight;
};

inline TooltipSample TooltipPixelCenter(int destination, int sourceSize, int targetSize) {
    constexpr int unit = 256;
    const int center = std::clamp((2 * destination + 1) * sourceSize * (unit / 2) / targetSize - unit / 2,
                                  0, (sourceSize - 1) * unit);
    const int first = center / unit;
    return {first, (std::min)(first + 1, sourceSize - 1), center % unit};
}

inline WORD InterpolateTextColors(const WORD* colors, TooltipSample column, TooltipSample row, int greenBits) {
    constexpr int unit = 256;
    const int left = unit - column.weight;
    const int top = unit - row.weight;
    const int weights[]{left * top, column.weight * top, left * row.weight, column.weight * row.weight};
    const auto channel = [&](int shift, int mask) {
        int value = unit * unit / 2;
        for (int i = 0; i < 4; ++i) value += ((colors[i] >> shift) & mask) * weights[i];
        return (value / (unit * unit)) << shift;
    };
    return static_cast<WORD>(channel(greenBits + 5, 31) | channel(5, (1 << greenBits) - 1) | channel(0, 31));
}

inline WORD FilterTooltipText(WORD nearest, const WORD* text, const WORD* caption, int pitch,
                              TooltipSample column, TooltipSample row, int greenBits) {
    const int index[]{
        row.first * pitch + column.first, row.first * pitch + column.second,
        row.second * pitch + column.first, row.second * pitch + column.second,
    };
    const WORD paper = caption[index[0]];
    const WORD colors[]{text[index[0]], text[index[1]], text[index[2]], text[index[3]]};
    const int ink = (colors[0] != paper) + (colors[1] != paper) + (colors[2] != paper) + (colors[3] != paper);
    // Keep borders, separators in the backing art and fully painted glyph pixels sharp.
    if (!ink || ink == 4 || caption[index[1]] != paper || caption[index[2]] != paper ||
        caption[index[3]] != paper) return nearest;
    return InterpolateTextColors(colors, column, row, greenBits);
}

inline WORD FilterRecordedInk(WORD nearest, const WORD* text, const WORD* backdrop, int pitch,
                              TooltipSample column, TooltipSample row, int greenBits, int source) {
    const int index[]{
        row.first * pitch + column.first, row.first * pitch + column.second,
        row.second * pitch + column.first, row.second * pitch + column.second,
    };
    WORD colors[4]{};
    int ink = 0;
    for (int i = 0; i < 4; ++i) {
        const int pixel = index[i];
        const bool painted = text[pixel] != backdrop[pixel];
        colors[i] = painted ? text[pixel] : backdrop[source];
        ink += painted;
    }
    // Interpolate the glyph coverage while keeping the texture underneath it in place.
    return ink != 0 && ink != 4 ? InterpolateTextColors(colors, column, row, greenBits) : nearest;
}

class TooltipComposite {
public:
    void Begin(BYTE* target, const MapRenderProfile::Surface& layout, const RECT& source, POINT cursorOffset, int percent) {
        surface = nullptr;
        captionCaptured = false;
        if (!target || Read<int>(target, layout.bytesPerPixelOffset) != 2) return;

        const int width = source.right - source.left;
        const int height = source.bottom - source.top;
        const int screenWidth = Read<int>(target, layout.widthOffset);
        const int screenHeight = Read<int>(target, layout.heightOffset);
        if (width <= 0 || height <= 0 || width > tooltipSourceWidth || height > tooltipSourceHeight ||
            source.left < 0 || source.top < 0 || source.right > screenWidth || source.bottom > screenHeight) return;
        if (percent == minimum && cursorOffset.x == 0 && cursorOffset.y == 0) return;

        const auto bounds = PlaceTooltip({source.left + cursorOffset.x, source.top + cursorOffset.y},
            width, height, screenWidth, screenHeight, percent);
        if (bounds.right > screenWidth || bounds.bottom > screenHeight || EqualRect(&bounds, &source)) return;

        const auto* methods = Read<const DWORD*>(target, layout.vtableOffset);
        auto* pixels = reinterpret_cast<Lock>(methods[layout.lockSlot])(target);
        if (!pixels) return;
        const int pitch = Read<int>(target, layout.pitchOffset) / static_cast<int>(sizeof(WORD));
        if (pitch >= (std::max)(source.right, bounds.right)) {
            CopyFrom(pixels, pitch, source, background.data());
            original = source;
            placed = bounds;
            surface = target;
        }
        reinterpret_cast<Unlock>(methods[layout.unlockSlot])(target);
    }

    void CaptureCaption(const MapRenderProfile::Surface& layout) {
        if (!surface || placed.right - placed.left <= original.right - original.left) return;
        const int width = original.right - original.left;
        captionCaptured = PaintSurface(surface, layout, original, [&](const WORD* pixels, int pitch) {
            for (int y = 0; y < original.bottom - original.top; ++y) {
                std::copy_n(pixels + y * pitch, width, caption.data() + y * width);
            }
        });
    }

    bool TextPlacement(RECT& source, RECT& destination) const {
        if (!surface) return false;
        source = original;
        destination = placed;
        return !EqualRect(&source, &destination);
    }

    bool Finish(const MapRenderProfile::Surface& layout, int pixelFormat) {
        auto* target = surface;
        surface = nullptr;
        if (!target) return false;
        const auto* methods = Read<const DWORD*>(target, layout.vtableOffset);
        auto* pixels = reinterpret_cast<Lock>(methods[layout.lockSlot])(target);
        if (!pixels) return false;
        const int pitch = Read<int>(target, layout.pitchOffset) / static_cast<int>(sizeof(WORD));
        const bool painted = pitch >= (std::max)(original.right, placed.right);
        if (painted) {
            CopyFrom(pixels, pitch, original, tooltip.data());
            const int width = original.right - original.left;
            const int height = original.bottom - original.top;
            for (int y = 0; y < height; ++y) {
                std::copy_n(background.data() + y * width, width,
                            pixels + (original.top + y) * pitch + original.left);
            }

            const int scaledWidth = placed.right - placed.left;
            const int scaledHeight = placed.bottom - placed.top;
            const bool smoothText = captionCaptured && (pixelFormat == 0 || pixelFormat == 1);
            std::array<TooltipSample, tooltipSourceWidth * maximum / 100> columns;
            if (smoothText) {
                for (int x = 0; x < scaledWidth; ++x) columns[x] = TooltipPixelCenter(x, width, scaledWidth);
            }
            for (int y = 0; y < scaledHeight; ++y) {
                const auto* row = tooltip.data() + y * height / scaledHeight * width;
                auto* destination = pixels + (placed.top + y) * pitch + placed.left;
                if (smoothText) {
                    const auto sample = TooltipPixelCenter(y, height, scaledHeight);
                    for (int x = 0; x < scaledWidth; ++x) {
                        destination[x] = FilterTooltipText(row[x * width / scaledWidth], tooltip.data(), caption.data(),
                                                           width, columns[x], sample, pixelFormat == 0 ? 6 : 5);
                    }
                } else {
                    for (int x = 0; x < scaledWidth; ++x) destination[x] = row[x * width / scaledWidth];
                }
            }
        }
        reinterpret_cast<Unlock>(methods[layout.unlockSlot])(target);
        return painted;
    }

private:
    using Lock = WORD* (__thiscall*)(BYTE*);
    using Unlock = void (__thiscall*)(BYTE*);

    static void CopyFrom(const WORD* pixels, int pitch, const RECT& source, WORD* copy) {
        const int width = source.right - source.left;
        for (long y = source.top; y < source.bottom; ++y, copy += width) {
            std::copy_n(pixels + y * pitch + source.left, width, copy);
        }
    }

    BYTE* surface = nullptr;
    bool captionCaptured = false;
    RECT original{};
    RECT placed{};
    std::array<WORD, tooltipSourceWidth * tooltipSourceHeight> background{};
    std::array<WORD, tooltipSourceWidth * tooltipSourceHeight> tooltip{};
    std::array<WORD, tooltipSourceWidth * tooltipSourceHeight> caption{};
};

inline TooltipComposite tooltipComposite;

} // namespace InterfaceScale
