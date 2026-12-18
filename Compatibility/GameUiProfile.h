#pragma once
#include "BuildProfile.h"

namespace Compatibility {
struct GameUiProfile {
    DWORD resolveGraphicRva;
    DWORD allocateRva;
    DWORD constructImageRva;
    DWORD setTransparencyRva;
    DWORD drawTextRva;
    DWORD rgbColorRva;
    DWORD captionColorTableRva;
    DWORD localizeRva;
    DWORD localizationRva;
    DWORD languageRva;
    DWORD interfaceCountryRva;
    DWORD confirmationDialogOffset;
    DWORD imageControlSize;
};

// These image offsets and virtual methods are shared by both x86 builds.
struct ImageControl {
    DWORD surfaceOffset, sourceRectOffset, drawMethod, setPositionMethod;
};
inline constexpr ImageControl imageControl{0x2C, 0x30, 0x0C, 0x10};
}
