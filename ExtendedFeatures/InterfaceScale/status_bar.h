#pragma once
#include "interface_scale.h"
#include <array>

namespace InterfaceScale {

constexpr int toolbarHeight = 32;
constexpr int toolbarGap = 9;
constexpr int toolbarMargin = 8;
constexpr int toolbarGroupCount = 5;
constexpr int toolbarMaxGroupWidth = 232;

struct ToolbarGroup {
    int left = 0;
    int right = 0;
    int scaledLeft = 0;
    int scaledRight = 0;
};

struct ToolbarLayout {
    RECT bounds{};
    int percent = minimum;
    int nativeLeft = 0;
    std::array<ToolbarGroup, toolbarGroupCount> groups{};

    POINT ToGamePoint(POINT physical) const {
        for (const auto& group : groups) {
            if (physical.x >= group.scaledLeft && physical.x < group.scaledRight) {
                const auto x = (physical.x - group.scaledLeft) * (group.right - group.left) /
                               (group.scaledRight - group.scaledLeft);
                return {group.left + x, physical.y * toolbarHeight / bounds.bottom};
            }
        }
        // Empty parts of the bar intercept the underlying map as at 100%.
        return {nativeLeft, 0};
    }
};

using ToolbarGroups = std::array<ToolbarGroup, toolbarGroupCount>;

inline ToolbarGroups NativeToolbarGroups(int screenWidth, int nativeLeft) {
    // These are the native positions calculated by the country controller in its status-bar pass.
    const int center = (screenWidth - nativeLeft) / 2 + nativeLeft;
    const int margin = (screenWidth - 800) / 2;
    const int agents = center - margin / 2 - 288;
    const int stability = center - margin / 4 - 112;
    const int clock = center - 60;
    const int manpower = center + margin / 4 + 114;
    const int treasury = center + margin / 2 + 182;
    return {{
        {agents, (std::min)(agents + 176, stability)},
        {stability, (std::min)(stability + 62, clock)},
        // Reserve the entire date slot so the other fields keep their positions as the date changes.
        {clock, (std::min)(clock + toolbarMaxGroupWidth, manpower)},
        {manpower, (std::min)(manpower + 64, treasury)},
        {treasury, (std::min)(treasury + 92, screenWidth)},
    }};
}

inline int ToolbarContentWidth(const ToolbarGroups& groups, int nativeLeft) {
    int contentWidth = toolbarGap * (toolbarGroupCount - 1);
    for (const auto& group : groups) {
        const int width = group.right - group.left;
        if (group.left < nativeLeft || width <= 0 || width > toolbarMaxGroupWidth) return 0;
        contentWidth += width;
    }
    return contentWidth;
}

inline ToolbarLayout StatusBarLayout(int screenWidth, int nativeLeft, int visibleLeft, int percent) {
    if (screenWidth < 800 || (percent == minimum && visibleLeft == nativeLeft)) return {};

    ToolbarLayout layout;
    layout.groups = NativeToolbarGroups(screenWidth, nativeLeft);
    const int contentWidth = ToolbarContentWidth(layout.groups, nativeLeft);
    const int available = screenWidth - visibleLeft;
    const int usable = available - 2 * toolbarMargin;
    if (!contentWidth || usable < contentWidth) return {};
    const int scale = Normalize((std::min)(percent, usable * 100 / contentWidth));
    if (scale == minimum && visibleLeft == nativeLeft) return {};
    layout.percent = scale;
    layout.nativeLeft = nativeLeft;
    layout.bounds = {visibleLeft, 0, screenWidth, toolbarHeight * scale / 100};

    const int gap = toolbarGap * scale / 100;
    int scaledWidth = gap * (toolbarGroupCount - 1);
    for (auto& group : layout.groups) {
        group.scaledRight = (group.right - group.left) * scale / 100;
        scaledWidth += group.scaledRight;
    }
    int x = visibleLeft + (available - scaledWidth) / 2;
    for (auto& group : layout.groups) {
        group.scaledLeft = x;
        group.scaledRight += x;
        x = group.scaledRight + gap;
    }
    return layout;
}

inline ToolbarLayout toolbar;
inline bool toolbarReady = false;

inline void PaintToolbar(WORD* pixels, int pitch, const ToolbarLayout& layout) {
    // Capture the complete original bands before painting any destination region.
    static std::array<std::array<WORD, toolbarHeight * toolbarMaxGroupWidth>, toolbarGroupCount> source{};
    WORD background[toolbarHeight]{};
    for (int y = 0; y < toolbarHeight; ++y) {
        background[y] = pixels[y * pitch + layout.bounds.right - 1];
        for (size_t i = 0; i < layout.groups.size(); ++i) {
            const auto& group = layout.groups[i];
            std::copy_n(pixels + y * pitch + group.left, group.right - group.left,
                        source[i].data() + y * toolbarMaxGroupWidth);
        }
    }

    for (int y = 0; y < layout.bounds.bottom; ++y) {
        const int sourceY = y * toolbarHeight / layout.bounds.bottom;
        auto* row = pixels + y * pitch;
        std::fill(row + layout.bounds.left, row + layout.bounds.right, background[sourceY]);
        for (size_t i = 0; i < layout.groups.size(); ++i) {
            const auto& group = layout.groups[i];
            const auto* original = source[i].data() + sourceY * toolbarMaxGroupWidth;
            const int width = group.right - group.left;
            const int scaled = group.scaledRight - group.scaledLeft;
            for (int x = 0; x < scaled; ++x) row[group.scaledLeft + x] = original[x * width / scaled];
        }
    }
}

inline bool ComposeToolbar(BYTE* surface, const MapRenderProfile::Surface& geometry, const ToolbarLayout& layout) {
    return PaintSurface(surface, geometry, {0, 0, layout.bounds.right, layout.bounds.bottom},
                        [&](WORD* pixels, int pitch) { PaintToolbar(pixels, pitch, layout); });
}

} // namespace InterfaceScale
