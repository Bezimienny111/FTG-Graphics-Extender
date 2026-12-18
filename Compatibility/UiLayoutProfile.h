#pragma once
#include "BuildProfile.h"

namespace Compatibility {
struct UiLayoutProfile {
    struct {
        PatchSite mapTooltip;
        PatchSite draw;
        DWORD resumeMapTooltipRva;
        DWORD skipMapTooltipRva;
    } hooks;

    struct {
        DWORD availableSurfaceRva;
        DWORD resizeRva;
        DWORD blitRva;
        DWORD windowOffset;
        DWORD windowSurfaceOffset;
        DWORD mapTooltipFlagOffset;
    } tooltip;

    struct {
        DWORD interfaceRva;
        DWORD listOffset;
        DWORD nextOffset;
        DWORD windowOffset;
        DWORD reportVtableSlot;
        DWORD reportDrawRva;
        DWORD eventVtableRva;
        DWORD secondEventVtableRva;
        DWORD xOffset;
        DWORD yOffset;
        DWORD widthOffset;
        DWORD heightOffset;
    } dialogs;

    struct {
        DWORD viewRva;
        DWORD notifiersHiddenOffset;
        DWORD notifiersDisabledRva;
        DWORD drawRva;
        DWORD toolbarOffset;
        DWORD pauseButtonOffset;
        DWORD buttonXOffset;
        DWORD buttonYOffset;
        RECT firstNotifierBounds;
        int sidebarWidth;
    } toolbar;

    struct {
        DWORD managerRva;
        DWORD themeRva;
        DWORD measureRva;
        DWORD loadMethod;
        DWORD progressGreenOffset;
    } font;

    DWORD imageBitmapOffset;
    DWORD imageClipRectOffset;
    DWORD clockRva;
    DWORD clockMonthOffset;
    DWORD clockYearOffset;
};
}
