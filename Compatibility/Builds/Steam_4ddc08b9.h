#pragma once
#include "../BuildProfile.h"
#include "../InterfaceScaleProfile.h"
#include "../GameUiProfile.h"
#include "../MapRenderProfile.h"
#include "../UiLayoutProfile.h"

namespace Compatibility {
// Both verified x86 builds use this image base.
inline constexpr DWORD steamImageBase = 0x400000;
inline const BYTE* const steamImage = reinterpret_cast<const BYTE*>(steamImageBase);
inline constexpr GameSessionProfile steamSession{
    0x492ACC, // Player country pointer RVA
    0x49DF60, // Network session pointer RVA
    0xAFB,    // Network game flag in the session
};

inline constexpr GameUiProfile steamUi{
    0x13ECB0, // Resolve asset path (__fastcall)
    0x23A19A, // Allocate a native control (__cdecl)
    0x2016F0, // Construct an image control (__thiscall)
    0x2020E0, // Set image transparency (__thiscall)
    0x0EB280, // Draw font text (__thiscall)
    0x22C700, // Convert RGB to the surface color (__stdcall)
    0x49DE34, // Caption color table pointer
    0x20F860, // Localize a key (__thiscall)
    0x5A90B4, // Localization object
    0x4A18E8, // Language name
    0x49DF68, // Interface country pointer
    0x4D14,   // Confirmation dialog on the country controller
    0x80,     // Native image control size
};

inline constexpr DWORD steamCursorRva = 0x5078C8;

inline constexpr UiLayoutProfile steamUiLayout{
    {
        {0x1B2A43, "80bb544d000000"},   // Map tooltip.
        {0x1B2CA5, "e856580000"},       // Draw notification flags.
        0x1B2A4A, // Resume map tooltip.
        0x1B324D, // Suppress map tooltip under the panel.
    },
    {
        0x4A17E0, // Surface availability check
        0x1C2190, // Resize native tooltip (__thiscall)
        0x139360, // Blit native tooltip (__thiscall)
        0x4D38,   // Tooltip window on the controller
        0x10,     // Window surface
        0x4D54,   // Map tooltip flag on the controller
    },
    {
        0x49DE30, // Native interface pointer
        0x18,     // First entry in the front-to-back drawing list
        0x04,     // Next entry
        0x00,     // Window pointer in an entry
        7,        // Vtable slot used to identify report windows
        0x19FB80, // Report window draw method
        0x275A5C, // Native dialog vtable
        0x2875FC, // Alternate native dialog vtable
        0x20,     // Window X
        0x24,     // Window Y
        0x18,     // Window width
        0x1C,     // Window height
    },
    {
        0x4AD9B4, // Map view pointer
        0x31BC,   // View hides notifiers
        0x405AB1, // Global notifier disable flag
        0x1B8500, // Draw native notifiers (__thiscall)
        0x4C18,   // Toolbar on the controller
        0x198,    // Pause button in the toolbar
        0x14,     // Pause button X
        0x18,     // Pause button Y
        {236, 32, 276, 74}, // First map notifier bounds
        224,      // Province sidebar width
    },
    {
        0x406744, // Font manager pointer
        0x4A1E28, // Active font theme name
        0x0EA930, // Measure bitmap text (__thiscall)
        0x04,     // Font manager load method vtable offset
        0x24C,    // First component of the green used by budget bars
    },
    0x64,     // Image bitmap pointer
    0x40,     // Image drawing clip rectangle
    0x4A0048, // Game clock pointer
    0x15,     // Zero-based month byte in the packed game date
    0x16,     // Calendar year in the packed game date
};

inline constexpr InterfaceScaleProfile steamInterfaceScale{
    {0x1B8467, "6a208b038d04808d04c5ec000000"},
    {0x1B84BF, "6a208d04808d04c5ec000000"},
    {0x13EB61, "89701889781c"}, // Coordinates in the native mouse movement event.
    {0x13EBD5, "803d20de890000"}, // After the polled client cursor is clamped.
    0x49DE20,
    {0x1B2C94, "e80723f1ff"}, // Sidebar pass before the branch that hides notifications.
    0x0C4FA0,
    {0x0EA1E0, "558bec81ec84000000"}, // Common bitmap text renderer.
    {
        {0x178F07, "e87423f7ff"}, {0x178F96, "e8e522f7ff"}, {0x179025, "e85622f7ff"},
        {0x1790B7, "e8c421f7ff"}, {0x179149, "e83221f7ff"}, {0x1791DB, "e8a020f7ff"},
    }, // Budget labels painted into its backing bitmap during construction.
    {
        {0x27ED14, "00ab5500"},                  // Refresh the province information bitmap.
        {{0x14AFC0, "e8fb030000"}, {0x14B003, "e8b8030000"}, {0x14B39C, "e81f000000"}},
        {0x148A82, "e899bbffff"},                // Construct the settler panel and paint its instructions.
        {0x14948F, "8b8b8c0000006a008b01ff500c"}, // Draw the settler help image when needed.
        0x15AB00, 0x14B3C0, 0x144620, 0x8C,
        4, 10, 15, 21, 24,
    },
    {0x1B233A, "8b83084c0000"},     // Before the native navigation and status-bar draw.
    0x10, 0x414, 0x08, 0x14,        // Bitmap height, shadow, glyph table, and inline images.
    0x0EB3C1, 0x0EB47C,             // Returns from the centered and right-aligned font wrappers.
    {
        {0x1B3209, "8b8b244d00006a008b01ff500c"}, // Foreign pane background before its controls.
        0x4D24, 0x8E38, 0x8D74, 0x27E470,
        0x14, 0x18, 0x58, 0x10, 0x08,
    },
    {
        {0x202530, "558bec568b7108"},             // Draw the registered windows, front to back.
        {0x202462, "8bcfff75088b76048b07ff5004"}, // Dispatch input to one registered window.
        {0x22FE9A, "ff7604e8f3a200008b4de483c404891eba080000008b5dd443897e04"},
        {0x19FB80, "558bec6aff"},               // Compose the backing bitmap for reports and diplomatic messages.
        {0x1E9CD0, "558bec83e4f8"},             // Paint the right-click menu's items into its backing bitmap.
        {0x1C61B0, "558bec83e4f8"},             // Draw a request that needs a diplomatic answer.
        0x23A195,   // Release the game's scanline clip spans.
        0xB0,       // The request is shown as a notifier in its collapsed state.
        0x289598,   // Right-click command menu window.
        0x5C,       // Menu window on the item renderer.
        0x27BD90,   // Beginner hints window.
        {{0x1BEF64, "e8070bf8ff"}, {0x1BF704, "e86703f8ff"}},
        {{0x1BEF3E, "e8bd0af8ff"}, {0x1BF6DD, "e81e03f8ff"}},
        {{0x1BEF2E, "e8bd0bf8ff"}, {0x1BF6CD, "e81e04f8ff"}},
        0x13FA70, 0x13FA00, 0x13FAF0,
        0x27B21C,   // Campaign briefing window vtable.
        0x10,       // Window backing surface.
        0x5C,       // Enables native-size border clip strips after drawing.
        0x48,       // Native drag in progress.
        0x2DC,      // RGB mask applied after the native 16-bit shadow shift.
        0x278624,   // Mouse and keyboard event vtable.
    },
    {
        {0x05CCC7, "8b53048b4a18"}, // Native list box wheel bounds check.
        0x05CD05, 0x05CE5A, // Handled and unhandled branches.
        0x05C4D0, 0x05C5F0, 0x05B980, // Up, down and scrollable.
        0x30, 0x34, 0x2C, 0x28, // Item area.
        0x50, 0x14, 0x18, 0x1C, // Track pointer, position and height.
        0x18, 0x14, // Event position and signed wheel detents.
    },
    {0x27A1C4, "d0005100"}, // Options draw vtable entry.
    {0x27A1B8, "e0fc5000"}, // Options destructor vtable entry.
    0x1100D0,
    0x10FCE0,
    0x0C,
    0x10,
    0x418,
    0x1C,
    {0x1B2953, "8b3544678000"}, // Status icons and date have been drawn, before the tooltip.
    0x406744,
    {{0x1AC54C, "e8cfedf3ff"}, {0x1AC638, "e8e3ecf3ff"}, {0x1AC6B5, "e866ecf3ff"}},
    0x0EB320,
    {0x1B2C5F, "e8fc66f8ff"}, // Tooltip background blit before text is painted.
    {0x1B2C82, "e9c1050000"}, // Tail call to the tooltip text drawing method.
    0x1B324D,
    0x5078C0, // Client cursor before the game hit-testing transformation.
    {
        {0x12C4B0, "558bec6aff"},         // Construct all states of a localized button.
        {0x202280, "558bec83e4f8"},       // Remove a bitmap from the native cache.
        {0x201BA0, "56578bf9807f0c00"},   // Draw an image using its current source frame.
        {0x1AFB2B, "e8e0d4eaff"},       // Paint the main view's introductory text.
        {0x27F134, "e0f55500"},          // Refresh the land military panel.
        {0x27F5A8, "80385600"},          // Refresh the naval military panel.
        {0x14DB10, "558bec83e4f8"},      // Refresh the country information panel.
        0x05D010, 0x15F5E0, 0x163880,
        {0x10E36A, "e821940100"}, // Compose the Game Objective Summary bitmap.
        0x127790,
        0x0EB26A, // The two labels on the sidebar ribbon.
        {0x1DDB42, "e879030000"}, // Paint the confirmation before it is first shown.
        0x1DDEC0, 0x288A6C,
        {0x15510F, "e8cce4ffff"}, // Compose only the foreign action pane's cached heading.
        0x1535E0,
        {0x280854, "b04b5700"}, 0x174BB0, // Religion panel refresh vtable slot.
        {{0x15713D, "e83e41f9ff"}, {0x1571E3, "e8f841f9ff"}}, // Domestic policy labels at construction.
        {0x0EB280, 0x0EB3E0},
        0x84, 0x4D34, // Foreign diplomacy panel owner and heading image.
        {0x1449DC, "e84f7df1ff"}, // Lay out the missionary placement instructions.
        {0x1449EB, "8b57148d4f146a00ff520c"}, // Blit the missionary placement instructions.
        0x05C730, 0x14,
    },
    {0x0C, 0x10, 0x1C, 0x20, 0x70, 0x74, 0x2C}, // Native button image.
    0x38,   // Paragraph backing surface.
    0x18,   // Point in the native cursor event.
    0x4C08, // Status text controller.
    0x08,   // First registered popup entry.
    0x04,   // Pointer event payload.
};

inline constexpr MapRenderProfile steamMap{
    0x124983, // Map pass 2: E8 C8 62 01 00, calls the stdcall copy routine.
    0x13AC50, // copyMapRva
    0x4A1768, // destinationRva
    0x4AD898, // viewRightRva
    0x4AD89C, // viewBottomRva
    0x492AC0, // zoomRva
    0x2CD88C, // pixelFormatRva
    0x2C40E4, // worldLeftRva
    0x2C40E8, // worldTopRva
    0x492AB8, // worldWidthRva
    0x492AB0, // worldHeightRva
    0x48AA90, // paletteRva
    {0, 4, 8, 0x0C, 0x18, 2, 3}, // Surface fields and thiscall lock/unlock slots.
    0x49D190, 0x2C40F8, 0x3FBA80, // Province array, count and terrain table.
    0x660, 0xE0, 0x598, // Province size, terrain index and winter flag.
    0x5A8FA4, 0x5A8FC0, // Mod name and prefix.
    0x492AA4, 0x2C40E0, 0x492ACC, 0x4A0048, // Layers, selection, player, clock.
};

inline constexpr WindowPatch steamWindowPatches[] = {
    {0x22C46D, 16,
     {0x8b,0x35,0x1c,0xb1,0x65,0x00,0x6a,0x08,0xff,0xd6,0x6a,0x04,0x8b,0xf8,0xff,0xd6},
     {0x33,0xc0,0x33,0xff,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
    {0x22C48B, 3, {0x83,0xc2,0x04}, {0x83,0xc2,0x00}},
    {0x22C59F, 16,
     {0x8b,0x35,0x1c,0xb1,0x65,0x00,0x6a,0x08,0xff,0xd6,0x6a,0x04,0x8b,0xf8,0xff,0xd6},
     {0x33,0xc0,0x33,0xff,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
    {0x22C5BB, 3, {0x83,0xc3,0x04}, {0x83,0xc3,0x00}},
    {0x2378FA, 18,
     {0x6a,0x04,0xff,0x15,0x1c,0xb1,0x65,0x00,0x8b,0xf0,0x6a,0x08,0xff,0x15,0x1c,0xb1,0x65,0x00},
     {0x33,0xc0,0x33,0xf6,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
    {0x237932, 3, {0x83,0xc1,0x04}, {0x83,0xc1,0x00}},
};
inline constexpr BYTE steamWindowSignature[] = {
    0x6a,0x04,0xff,0x15,0x1c,0xb1,0x65,0x00,0x8b,0x0d,0x00,0x41,0x6c,0x00,
    0x8d,0x54,0x01,0x08,0x52,0x6a,0x07,0xff,0x15,0x1c,0xb1,0x65,0x00,
    0x8b,0x0d,0xfc,0x40,0x6c,0x00,0x8d,0x14,0x41,0x52,0x6a,0x00,0x6a,0x00,
    0x68,0x00,0x00,0x00,0x10,0xa1,0xdc,0x05,0x6d,0x00,0x50,0x8b,0x0d,0xdc,0x05,0x6d,0x00,0x51,0x6a,0x00
};

inline constexpr BuildProfile steamBuild{
    BuildId::SteamX86, "FTG newer (4ddc08b9)", steamWindowPatches, _countof(steamWindowPatches),
    0x232787, // Window creation signature RVA
    steamWindowSignature, sizeof(steamWindowSignature),
    0x25B0F4, // CreateWindowExA import RVA
    0x2C40FC, // Width RVA
    0x2C4100, // Height RVA
    0x49DE26, // Windowed flag RVA
    0x232676, // Instruction reading the windowed flag
    &steamMap,
    &steamInterfaceScale,
};
}
