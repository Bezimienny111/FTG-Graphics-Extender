#pragma once

#include "../../Compatibility/GraphicsBuild.h"
#include "../../Compatibility/BuildProfile.h"

enum class PatchEncoding { Call, Jump, Pointer, Bytes };

struct GraphicsPatch {
    DWORD address;
    const char* original;
    PatchEncoding encoding;
    ULONG_PTR destination;
};

inline GraphicsPatch BindGraphicsPatch(const Compatibility::PatchSite& site, DWORD imageBase,
                              PatchEncoding encoding, ULONG_PTR destination) {
    return {imageBase + site.rva, site.original, encoding, destination};
}

struct GraphicsPatchList {
    const GraphicsPatch* patches;
    SIZE_T count;
};

GraphicsPatchList InterfaceOverlayPatches();
GraphicsPatchList InterfaceScalePatches();
GraphicsPatchList StatusBarPatches();
GraphicsPatchList TooltipScalePatches();
bool ProcessInterfaceScaleInput(HWND window, UINT message, LPARAM lParam);
bool InterfaceScaleUsesNativeCoordinates(POINT point);
POINT InterfaceScaleGamePoint(POINT physical);
void AttachExtenderInput(HWND window);
void SelectInterfaceScaleBuild(const Compatibility::GraphicsBuild& graphics);
bool InstallInterfaceScale(BYTE* image, SIZE_T imageSize);
const char* GraphicsInstallError();
bool InstallFrameWait(BYTE* image, SIZE_T imageSize, const GraphicsPatch& wait);
bool RestoreGraphics();
#ifdef FTG_WINDOW_PROXY_TEST
bool ValidateInterfaceScale(BYTE* image, SIZE_T imageSize, SIZE_T& count);
#endif
