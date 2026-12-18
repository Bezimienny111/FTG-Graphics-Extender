#pragma once
#include "interface_scale.h"
#include <array>

namespace InterfaceScale {

struct NotifierStrip {
    static constexpr int slotWidth = 40;
    static constexpr int height = 42;
    static constexpr int maxSlots = 16;
    static constexpr int maxWidth = maxSlots * slotWidth;

    RECT bounds{};

    bool Capture(BYTE* surface, const MapRenderProfile::Surface& geometry, POINT origin) {
        const int room = Read<int>(surface, geometry.widthOffset) - origin.x;
        const RECT region{origin.x, origin.y, origin.x + (std::min)(room, maxWidth), origin.y + height};
        return PaintSurface(surface, geometry, region, [&](WORD* pixels, int pitch) {
            for (int y = 0; y < height; ++y) {
                std::copy_n(pixels + y * pitch, region.right - region.left, background.data() + y * maxWidth);
            }
        });
    }

    bool Enlarge(BYTE* surface, const MapRenderProfile::Surface& geometry, const RECT& scaled, int slots) {
        const int width = slots * slotWidth;
        const bool drawn = PaintSurface(surface, geometry, scaled, [&](WORD* pixels, int pitch) {
            Paint(pixels, pitch, width, scaled.right - scaled.left, scaled.bottom - scaled.top);
        });
        if (drawn) {
            bounds = scaled;
            sourceWidth = width;
        }
        return drawn;
    }

    POINT ToGamePoint(POINT physical) const {
        const auto local = ToLocal(physical, bounds, sourceWidth, height);
        return {bounds.left + local.x, bounds.top + local.y};
    }

private:
    // The sprites have transparent pixels. Restore the original sea or land
    // under the strip, then place just the painted flag pixels at the new scale.
    void Paint(WORD* pixels, int pitch, int width, int targetWidth, int targetHeight) {
        for (int y = 0; y < height; ++y) {
            auto* row = pixels + y * pitch;
            auto* original = background.data() + y * maxWidth;
            std::copy_n(row, width, flags.data() + y * maxWidth);
            std::copy_n(original, width, row);
        }
        for (int y = 0; y < targetHeight; ++y) {
            auto* row = pixels + y * pitch;
            const int sourceRow = y * height / targetHeight * maxWidth;
            for (int x = 0; x < targetWidth; ++x) {
                const int source = sourceRow + x * width / targetWidth;
                if (flags[source] != background[source]) row[x] = flags[source];
            }
        }
    }

    int sourceWidth = 0;
    std::array<WORD, maxWidth * height> background{};
    std::array<WORD, maxWidth * height> flags{};
};

inline NotifierStrip notifiers;

} // namespace InterfaceScale
