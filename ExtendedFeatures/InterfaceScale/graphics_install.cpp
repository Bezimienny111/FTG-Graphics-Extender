#include "graphics_hooks.h"
#include "status_bar.h"
#include "tooltip_scale.h"
#include "../../Compatibility/Builds/Steam_4ddc08b9.h"
#include <cstdio>
#include <cstring>

namespace {
using Compatibility::steamImageBase;
struct PreparedPatch {
    BYTE* site;
    SIZE_T size;
    const char* group;
    DWORD address;
    DWORD firstProtection;
    DWORD secondProtection;
    BYTE original[32];
    BYTE replacement[32];
};

PreparedPatch edits[208] = {};
SIZE_T installedCount = 0;
char installError[224] = {};

int HexDigit(char digit) {
    if (digit >= '0' && digit <= '9') {
        return digit - '0';
    }
    if (digit >= 'A' && digit <= 'F') {
        return digit - 'A' + 10;
    }
    return digit >= 'a' && digit <= 'f' ? digit - 'a' + 10 : -1;
}

bool PreparePatch(BYTE* image, SIZE_T imageSize, const GraphicsPatch& patch, const char* group, PreparedPatch& edit) {
    edit = {};
    edit.group = group;
    edit.address = patch.address;
    const SIZE_T hexLength = std::strlen(patch.original);
    if (patch.address < steamImageBase || hexLength == 0 || hexLength % 2 != 0) {
        return false;
    }
    const DWORD offset = patch.address - steamImageBase;
    edit.size = hexLength / 2;
    if (offset >= imageSize || edit.size > imageSize - offset || edit.size > sizeof(edit.original)) {
        return false;
    }
    edit.site = image + offset;
    for (SIZE_T index = 0; index < edit.size; ++index) {
        const int high = HexDigit(patch.original[index * 2]);
        const int low = HexDigit(patch.original[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        edit.original[index] = static_cast<BYTE>(high * 16 + low);
    }
    if (std::memcmp(edit.site, edit.original, edit.size) != 0) {
        return false;
    }
    if (patch.encoding == PatchEncoding::Pointer || patch.encoding == PatchEncoding::Bytes) {
        if (edit.size > sizeof(DWORD) || (patch.encoding == PatchEncoding::Pointer && edit.size != sizeof(DWORD))) {
            return false;
        }
        const DWORD raw = static_cast<DWORD>(patch.destination);
        std::memcpy(edit.replacement, &raw, edit.size);
    } else {
        constexpr SIZE_T jumpSize = 5;
        if (edit.size < jumpSize) {
            return false;
        }
        std::memset(edit.replacement, 0x90, edit.size);
        edit.replacement[0] = patch.encoding == PatchEncoding::Call ? 0xE8 : 0xE9;
        const DWORD displacement = static_cast<DWORD>(patch.destination - patch.address - jumpSize);
        std::memcpy(edit.replacement + 1, &displacement, sizeof(displacement));
    }
    return true;
}

#ifdef FTG_WINDOW_PROXY_TEST
BYTE* failProtectionAt = nullptr;
DWORD failProtectionRequested = 0;
#endif

bool ProtectPatchPage(BYTE* address, SIZE_T size, DWORD protection, DWORD& previous) {
#ifdef FTG_WINDOW_PROXY_TEST
    if (address == failProtectionAt && protection == failProtectionRequested) {
        failProtectionAt = nullptr;
        return false;
    }
#endif
    return VirtualProtect(address, size, protection, &previous) != FALSE;
}

bool RestorePatchProtection(const PreparedPatch& edit, SIZE_T firstSize) {
    DWORD ignored = 0;
    const bool first = ProtectPatchPage(edit.site, firstSize, edit.firstProtection, ignored);
    const bool second = edit.secondProtection == 0 ||
        ProtectPatchPage(edit.site + firstSize, edit.size - firstSize, edit.secondProtection, ignored);
    return first && second;
}

bool WritePatch(PreparedPatch& edit, bool apply) {
    const BYTE* from = apply ? edit.original : edit.replacement;
    const BYTE* to = apply ? edit.replacement : edit.original;
    const bool alreadyRestored = !apply && std::memcmp(edit.site, to, edit.size) == 0;
    if (!alreadyRestored && std::memcmp(edit.site, from, edit.size) != 0) {
        return false;
    }

    // Treat pages independently so text and read-only pointer tables keep their
    // own protection, including when an instruction crosses a page boundary.
    SYSTEM_INFO system = {};
    GetSystemInfo(&system);
    const SIZE_T pageRemainder = system.dwPageSize -
        reinterpret_cast<ULONG_PTR>(edit.site) % system.dwPageSize;
    const SIZE_T firstSize = edit.size < pageRemainder ? edit.size : pageRemainder;
    const SIZE_T secondSize = edit.size - firstSize;
    if (alreadyRestored) {
        return RestorePatchProtection(edit, firstSize);
    }
    DWORD firstProtection = 0;
    DWORD secondProtection = 0;
    if (!ProtectPatchPage(edit.site, firstSize, PAGE_EXECUTE_READWRITE, firstProtection)) {
        return false;
    }
    if (apply) edit.firstProtection = firstProtection;
    if (secondSize != 0 &&
        !ProtectPatchPage(edit.site + firstSize, secondSize, PAGE_EXECUTE_READWRITE, secondProtection)) {
        DWORD ignored = 0;
        if (ProtectPatchPage(edit.site, firstSize, edit.firstProtection, ignored) && apply) {
            edit.firstProtection = 0;
        }
        return false;
    }
    if (apply) edit.secondProtection = secondProtection;

    std::memcpy(edit.site, to, edit.size);
    FlushInstructionCache(GetCurrentProcess(), edit.site, edit.size);
    return RestorePatchProtection(edit, firstSize);
}

struct PatchGroup {
    const char* name;
    GraphicsPatchList (*list)();
};

const char* RestorePreparedPatches(SIZE_T first, DWORD& failedAddress) {
    const char* failedGroup = nullptr;
    SIZE_T pending = installedCount;
    for (SIZE_T index = installedCount; index > first;) {
        auto& edit = edits[--index];
        if (!WritePatch(edit, false)) {
            if (!failedGroup) {
                failedGroup = edit.group;
                failedAddress = edit.address;
            }
            edits[--pending] = edit;
        }
    }
    const SIZE_T remaining = installedCount - pending;
    std::memmove(edits + first, edits + pending, remaining * sizeof(edits[0]));
    installedCount = first + remaining;
    return failedGroup;
}

bool PreparePatchGroups(BYTE* image, SIZE_T imageSize, const PatchGroup* groups,
                        SIZE_T groupCount, SIZE_T& count) {
    for (SIZE_T groupIndex = 0; groupIndex < groupCount; ++groupIndex) {
        const auto& group = groups[groupIndex];
        const auto list = group.list();
        if (list.count > _countof(edits) - count) {
            sprintf_s(installError, "validation failed [%s]: patch table capacity exceeded", group.name);
            return false;
        }
        for (SIZE_T index = 0; index < list.count; ++index) {
            const auto& patch = list.patches[index];
            auto& candidate = edits[count];
            if (!PreparePatch(image, imageSize, patch, group.name, candidate)) {
                sprintf_s(installError, "validation failed [%s] at 0x%08lX: invalid site or original bytes",
                          group.name, patch.address);
                return false;
            }
            for (SIZE_T i = 0; i < count; ++i) {
                const auto& prepared = edits[i];
                if (candidate.site < prepared.site + prepared.size &&
                    prepared.site < candidate.site + candidate.size) {
                    sprintf_s(installError, "validation failed [%s] at 0x%08lX: overlaps [%s] at 0x%08lX",
                              group.name, candidate.address, prepared.group, prepared.address);
                    return false;
                }
            }
            ++count;
        }
    }

    return true;
}

bool ApplyPreparedPatches(SIZE_T count) {
    const SIZE_T first = installedCount;
    for (SIZE_T index = first; index < count; ++index) {
        auto& edit = edits[index];
        if (!WritePatch(edit, true)) {
            const char* group = edit.group;
            const DWORD address = edit.address;
            installedCount = index + (edit.firstProtection != 0 ? 1 : 0);
            DWORD failedAddress = 0;
            if (const char* failedGroup = RestorePreparedPatches(first, failedAddress)) {
                sprintf_s(installError, "write failed [%s] at 0x%08lX; rollback failed [%s] at 0x%08lX",
                          group, address, failedGroup, failedAddress);
            } else {
                sprintf_s(installError, "write failed [%s] at 0x%08lX; changes rolled back", group, address);
            }
            return false;
        }
        installedCount = index + 1;
    }
    return true;
}
} // namespace

const char* GraphicsInstallError() {
    return installError;
}

static bool PrepareInterfaceScale(BYTE* image, SIZE_T imageSize, SIZE_T& count) {
    constexpr PatchGroup nativeOverlay{"native-notifiers", InterfaceOverlayPatches};
    constexpr PatchGroup scaling[] = {
        {"interface-scale", InterfaceScalePatches},
        {"top-bar-scale", StatusBarPatches},
        {"tooltip-scale", TooltipScalePatches},
    };
    return PreparePatchGroups(image, imageSize, &nativeOverlay, 1, count) &&
        PreparePatchGroups(image, imageSize, scaling, _countof(scaling), count);
}

#ifdef FTG_WINDOW_PROXY_TEST
bool ValidateInterfaceScale(BYTE* image, SIZE_T imageSize, SIZE_T& count) {
    count = 0;
    return PrepareInterfaceScale(image, imageSize, count);
}
#endif

bool InstallInterfaceScale(BYTE* image, SIZE_T imageSize) {
    SIZE_T count = installedCount;
    if (!PrepareInterfaceScale(image, imageSize, count) || !ApplyPreparedPatches(count)) return false;
    InterfaceScale::ready = InterfaceScale::toolbarReady = InterfaceScale::tooltipReady = true;
    return true;
}

// Optional: a mismatched wait site must not disable the display or UI hooks.
bool InstallFrameWait(BYTE* image, SIZE_T imageSize, const GraphicsPatch& wait) {
    if (installedCount >= _countof(edits) ||
        !PreparePatch(image, imageSize, wait, "frame-wait", edits[installedCount])) return false;
    return ApplyPreparedPatches(installedCount + 1);
}

bool RestoreGraphics() {
    InterfaceScale::ready = false;
    InterfaceScale::toolbarReady = false;
    InterfaceScale::tooltipReady = false;
    DWORD failedAddress = 0;
    if (const char* group = RestorePreparedPatches(0, failedAddress)) {
        sprintf_s(installError, "restore failed [%s] at 0x%08lX", group, failedAddress);
        return false;
    }
    return true;
}
