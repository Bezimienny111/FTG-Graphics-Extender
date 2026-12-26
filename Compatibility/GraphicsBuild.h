#pragma once
#include "Builds/GOG_8b889c71.h"
#include "Builds/Steam_4ddc08b9.h"

namespace Compatibility {
struct GraphicsBuild {
    const BuildProfile& build;
    const GameUiProfile& ui;
    const GameSessionProfile& session;
    const UiLayoutProfile& layout;
    DWORD cursorRva;
    PatchSite frameWait; // Message loop's push 10 and call Sleep.
};

inline constexpr GraphicsBuild graphicsBuilds[] = {
    {steamBuild, steamUi, steamSession, steamUiLayout, steamCursorRva, {0x238BDF, "6a0aff1560b06500"}},
    {gogBuild, gogUi, gogSession, gogUiLayout, gogCursorRva, {0x2337E4, "6a0aff1560606500"}},
};

inline const GraphicsBuild* FindGraphicsBuild(const BuildProfile* build) {
    for (const auto& graphics : graphicsBuilds) {
        if (&graphics.build == build) return &graphics;
    }
    return nullptr;
}
}
