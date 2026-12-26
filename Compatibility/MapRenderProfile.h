#pragma once
#include <windows.h>

struct MapRenderProfile {
    DWORD copyCallRva;
    DWORD copyMapRva;
    DWORD destinationRva;
    DWORD viewRightRva;
    DWORD viewBottomRva;
    DWORD zoomRva;
    DWORD pixelFormatRva;
    DWORD worldLeftRva;
    DWORD worldTopRva;
    DWORD worldWidthRva;
    DWORD worldHeightRva;
    DWORD paletteRva;
    struct Surface {
        DWORD vtableOffset;
        DWORD widthOffset;
        DWORD heightOffset;
        DWORD bytesPerPixelOffset;
        DWORD pitchOffset;
        unsigned lockSlot;
        unsigned unlockSlot;
    } surface;
    DWORD provincesRva;
    DWORD provinceCountRva;
    DWORD terrainsRva;
    DWORD provinceSize;
    DWORD terrainOffset;
    DWORD winterOffset;
    DWORD modNameRva;
    DWORD modPrefixRva;
    DWORD layerFlagsRva;
    DWORD selectedProvinceRva;
    DWORD playerRva;
    DWORD clockRva;
};
