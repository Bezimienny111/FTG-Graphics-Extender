#pragma once
#include <windows.h>
#include <cstdlib>

struct MapRenderProfile;

namespace Compatibility {
struct InterfaceScaleProfile;
struct WindowPatch {
    DWORD rva;
    SIZE_T size;
    BYTE original[18];
    BYTE replacement[18];
};

struct PatchSite {
    DWORD rva;
    const char* original;

    constexpr DWORD EndRva() const {
        DWORD size = 0;
        for (const char* byte = original; *byte; byte += 2) ++size;
        return rva + size;
    }
};

enum class BuildId { SteamX86, GogX86 };

struct GameSessionProfile {
    DWORD playerCountryRva;
    DWORD networkSessionRva;
    DWORD networkGameOffset;

    BYTE* PlayerCountry(const BYTE* image) const {
        return *reinterpret_cast<BYTE* const*>(image + playerCountryRva);
    }

    bool SinglePlayer(const BYTE* image) const {
        const auto* session = *reinterpret_cast<const BYTE* const*>(image + networkSessionRva);
        return !session || session[networkGameOffset] == 0;
    }
};

struct BuildProfile {
    BuildId id;
    const char* name;
    const WindowPatch* patches;
    SIZE_T patchCount;
    DWORD windowRva;
    const BYTE* windowBytes;
    SIZE_T windowSize;
    DWORD importRva;
    DWORD widthRva;
    DWORD heightRva;
    DWORD windowedRva;
    DWORD flagInstructionRva;
    const MapRenderProfile* map;
    const InterfaceScaleProfile* interfaceScale = nullptr;
};
}
