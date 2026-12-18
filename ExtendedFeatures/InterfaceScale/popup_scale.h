#pragma once
#include "interface_scale.h"
#include <new>
#include <vector>

namespace InterfaceScale {

struct PopupLayout {
    RECT native{};
    RECT visible{};
    RECT nativeOrigins{};
    RECT visibleOrigins{};
};

inline long MapPopupOrigin(long position, long fromMin, long fromMax, long toMin, long toMax) {
    if (fromMax <= fromMin) return toMin;
    return toMin + MulDiv(std::clamp(position, fromMin, fromMax) - fromMin, toMax - toMin, fromMax - fromMin);
}

inline PopupLayout PlacePopup(RECT native, const RECT& nativeViewport, const RECT& viewport, int percent) {
    PopupLayout layout{native, native};
    const int width = native.right - native.left;
    const int height = native.bottom - native.top;
    if (width <= 0 || height <= 0 || width > viewport.right - viewport.left ||
        height > viewport.bottom - viewport.top || percent <= minimum) return layout;

    const int scale = Fit(percent, width, height, viewport.right - viewport.left, viewport.bottom - viewport.top);
    const int targetWidth = width * scale / 100;
    const int targetHeight = height * scale / 100;
    // Keep the relative positions of stacked native windows near the viewport edges.
    const auto& from = layout.nativeOrigins = {nativeViewport.left, nativeViewport.top,
        nativeViewport.right - width, nativeViewport.bottom - height};
    const auto& to = layout.visibleOrigins = {viewport.left, viewport.top,
        viewport.right - targetWidth, viewport.bottom - targetHeight};
    const long x = MapPopupOrigin(native.left, from.left, from.right, to.left, to.right);
    const long y = MapPopupOrigin(native.top, from.top, from.bottom, to.top, to.bottom);
    layout.visible = {x, y, x + targetWidth, y + targetHeight};
    return layout;
}

inline POINT PopupDragOrigin(POINT physical, POINT grabOffset, const PopupLayout& layout) {
    const POINT desired{physical.x - grabOffset.x, physical.y - grabOffset.y};
    if (EqualRect(&layout.native, &layout.visible)) return desired;
    const auto& from = layout.visibleOrigins;
    const auto& to = layout.nativeOrigins;
    return {MapPopupOrigin(desired.x, from.left, from.right, to.left, to.right),
            MapPopupOrigin(desired.y, from.top, from.bottom, to.top, to.bottom)};
}

inline POINT PopupDragPoint(POINT physical, POINT grabOffset, const PopupLayout& layout) {
    const RECT frame{0, 0, layout.visible.right - layout.visible.left, layout.visible.bottom - layout.visible.top};
    const auto grab = ToLocal(grabOffset, frame, layout.native.right - layout.native.left,
                              layout.native.bottom - layout.native.top);
    const auto origin = PopupDragOrigin(physical, grabOffset, layout);
    return {origin.x + grab.x, origin.y + grab.y};
}

inline WORD CompositePopupPixel(WORD foreground, WORD original, WORD destination, WORD tintMask, bool insideFrame) {
    // Native clipping can leave the original pixel inside an overlapping window.
    const bool usesBackground = foreground == original ? insideFrame :
        foreground == ((original >> 2) & tintMask);
    if (tintMask && usesBackground) {
        return static_cast<WORD>((destination >> 2) & tintMask);
    }
    return foreground != original ? foreground : destination;
}

// Skip covered intervals in one step. Recheck only at the next window edge,
// including when several foreground windows overlap one another.
inline long NextPopupEdge(const std::vector<RECT>& covered, long x, long y, long right, bool& hidden) {
    long next = right;
    hidden = false;
    for (const auto& box : covered) {
        if (y < box.top || y >= box.bottom || x >= box.right) continue;
        if (x >= box.left) {
            hidden = true;
            return (std::min)(box.right, right);
        }
        next = (std::min)(next, box.left);
    }
    return next;
}

class PopupComposite {
public:
    bool Capture(BYTE* surface, const MapRenderProfile::Surface& geometry, const RECT& native, int padding = 0) {
        solidRegions.clear();
        frontRegions.clear();
        frontBounds = {};
        if (!surface || IsRectEmpty(&native)) return false;
        const RECT screen{0, 0, Read<int>(surface, geometry.widthOffset), Read<int>(surface, geometry.heightOffset)};
        if (native.left < 0 || native.top < 0 || native.right > screen.right || native.bottom > screen.bottom) return false;
        RECT padded = native;
        InflateRect(&padded, padding, padding);
        if (!IntersectRect(&captureBounds, &padded, &screen)) return false;
        const int captureWidth = captureBounds.right - captureBounds.left;
        const int captureHeight = captureBounds.bottom - captureBounds.top;
        try {
            background.resize(size_t(captureWidth) * captureHeight);
            foreground.resize(size_t(native.right - native.left) * (native.bottom - native.top));
        } catch (const std::bad_alloc&) {
            return false;
        }
        return PaintSurface(surface, geometry, captureBounds, [&](WORD* pixels, int pitch) {
            for (int y = 0; y < captureHeight; ++y) {
                std::copy_n(pixels + y * pitch, captureWidth, background.data() + y * captureWidth);
            }
        });
    }

    void MarkSolid(RECT box) {
        if (!IsRectEmpty(&box)) solidRegions.push_back(box);
    }

    bool ProtectFrontWindows(const RECT& visible, const std::vector<RECT>& covered) {
        try {
            for (const auto& box : covered) {
                RECT intersection{};
                if (!IntersectRect(&intersection, &visible, &box)) continue;
                frontRegions.push_back(intersection);
                RECT bounds{};
                UnionRect(&bounds, &frontBounds, &intersection);
                frontBounds = bounds;
            }
            if (!frontRegions.empty()) {
                frontPixels.resize(size_t(frontBounds.right - frontBounds.left) * (frontBounds.bottom - frontBounds.top));
            }
        } catch (const std::bad_alloc&) {
            frontRegions.clear();
            frontBounds = {};
            return false;
        }
        return true;
    }

    bool Finish(BYTE* surface, const MapRenderProfile::Surface& geometry, const PopupLayout& layout,
                WORD tintMask, const std::vector<RECT>* covered = nullptr, bool opaque = false) {
        const auto& original = layout.native;
        const auto& visible = layout.visible;
        const int width = original.right - original.left;
        const int height = original.bottom - original.top;
        const int targetWidth = visible.right - visible.left;
        const int targetHeight = visible.bottom - visible.top;
        const int captureWidth = captureBounds.right - captureBounds.left;
        const RECT extent{0, 0, (std::max)(captureBounds.right, visible.right),
            (std::max)(captureBounds.bottom, visible.bottom)};
        return PaintSurface(surface, geometry, extent, [&](WORD* pixels, int pitch) {
            for (int y = 0; y < height; ++y) {
                auto* row = pixels + (original.top + y) * pitch + original.left;
                std::copy_n(row, width, foreground.data() + y * width);
            }
            // Native dialog decorations can paint a few pixels beyond the window rectangle.
            for (int y = 0; y < captureBounds.bottom - captureBounds.top; ++y) {
                auto* row = pixels + (captureBounds.top + y) * pitch + captureBounds.left;
                std::copy_n(background.data() + y * captureWidth, captureWidth, row);
            }
            if (!frontRegions.empty()) {
                const int frontWidth = frontBounds.right - frontBounds.left;
                for (int y = 0; y < frontBounds.bottom - frontBounds.top; ++y) {
                    const auto* row = pixels + (frontBounds.top + y) * pitch + frontBounds.left;
                    std::copy_n(row, frontWidth, frontPixels.data() + y * frontWidth);
                }
            }

            // The game's translucent fill darkens underlying 16-bit pixels.
            // Apply that tint to the map at the enlarged window's destination.
            for (int y = 0; y < targetHeight; ++y) {
                auto* row = pixels + (visible.top + y) * pitch + visible.left;
                const int sourceY = y * height / targetHeight;
                constexpr int frameWidth = 8;
                const bool insideRow = sourceY >= frameWidth && sourceY < height - frameWidth;
                long edge = covered ? visible.left : visible.right;
                for (int x = 0; x < targetWidth; ++x) {
                    if (visible.left + x == edge) {
                        bool hidden;
                        edge = NextPopupEdge(*covered, edge, visible.top + y, visible.right, hidden);
                        if (hidden) {
                            x = edge - visible.left - 1;
                            continue;
                        }
                    }
                    const int sourceX = x * width / targetWidth;
                    const int source = sourceY * width + sourceX;
                    const bool insideFrame = insideRow && sourceX >= frameWidth && sourceX < width - frameWidth;
                    const POINT sourcePoint{original.left + sourceX, original.top + sourceY};
                    const bool solid = opaque || std::any_of(solidRegions.begin(), solidRegions.end(),
                        [&](const RECT& box) { return Contains(box, sourcePoint); });
                    const int captured = (sourcePoint.y - captureBounds.top) * captureWidth + sourcePoint.x - captureBounds.left;
                    row[x] = solid ? foreground[source] :
                        CompositePopupPixel(foreground[source], background[captured], row[x], tintMask, insideFrame);
                }
            }
        });
    }

    void RestoreFrontWindows(BYTE* surface, const MapRenderProfile::Surface& geometry) {
        if (frontRegions.empty()) return;
        PaintSurface(surface, geometry, frontBounds, [&](WORD* pixels, int pitch) {
            const int width = frontBounds.right - frontBounds.left;
            for (const auto& box : frontRegions) {
                const int x = box.left - frontBounds.left;
                const int first = box.top - frontBounds.top;
                const int last = box.bottom - frontBounds.top;
                for (int y = first; y < last; ++y) {
                    std::copy_n(frontPixels.data() + y * width + x, box.right - box.left, pixels + y * pitch + x);
                }
            }
        });
    }

private:
    RECT captureBounds{};
    std::vector<WORD> background;
    std::vector<WORD> foreground;
    std::vector<RECT> solidRegions;
    RECT frontBounds{};
    std::vector<RECT> frontRegions;
    std::vector<WORD> frontPixels;
};

inline PopupComposite popupComposite;

} // namespace InterfaceScale
