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
};

inline constexpr GraphicsBuild graphicsBuilds[] = {
    {steamBuild, steamUi, steamSession, steamUiLayout, steamCursorRva},
    {gogBuild, gogUi, gogSession, gogUiLayout, gogCursorRva},
};

inline const GraphicsBuild* FindGraphicsBuild(const BuildProfile* build) {
    for (const auto& graphics : graphicsBuilds) {
        if (&graphics.build == build) return &graphics;
    }
    return nullptr;
}
}
