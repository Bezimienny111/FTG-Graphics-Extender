#pragma once
#include "../BuildProfile.h"
#include "../MapRenderProfile.h"
#include "../InterfaceScaleProfile.h"
#include "../GameUiProfile.h"
#include "../UiLayoutProfile.h"

namespace Compatibility {
inline constexpr WindowPatch gogWindowPatches[] = {
    {0x2275BD, 16,
     {0x8b,0x35,0x18,0x61,0x65,0x00,0x6a,0x08,0xff,0xd6,0x6a,0x04,0x8b,0xf8,0xff,0xd6},
     {0x33,0xc0,0x33,0xff,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
    {0x2275DB, 3, {0x83,0xc2,0x04}, {0x83,0xc2,0x00}},
    {0x2276EF, 16,
     {0x8b,0x35,0x18,0x61,0x65,0x00,0x6a,0x08,0xff,0xd6,0x6a,0x04,0x8b,0xf8,0xff,0xd6},
     {0x33,0xc0,0x33,0xff,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
    {0x22770B, 3, {0x83,0xc3,0x04}, {0x83,0xc3,0x00}},
    {0x232603, 18,
     {0x6a,0x04,0xff,0x15,0x18,0x61,0x65,0x00,0x8b,0xf0,0x6a,0x08,0xff,0x15,0x18,0x61,0x65,0x00},
     {0x33,0xc0,0x33,0xf6,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
    {0x23263B, 3, {0x83,0xc2,0x04}, {0x83,0xc2,0x00}},
};
inline constexpr BYTE gogWindowSignature[] = {
    0x6a,0x04,0xff,0x15,0x18,0x61,0x65,0x00,0x8b,0x0d,0xfc,0xe0,0x6b,0x00,
    0x8d,0x54,0x01,0x08,0x52,0x6a,0x07,0xff,0x15,0x18,0x61,0x65,0x00,
    0x8b,0x0d,0xf8,0xe0,0x6b,0x00,0x8d,0x14,0x41,0x52,0x6a,0x00,0x6a,0x00,
    0x68,0x00,0x00,0x00,0x10,0xa1,0x28,0xb9,0x6c,0x00,0x50,0x8b,0x0d,0x28,0xb9,0x6c,0x00,0x51,0x6a,0x00
};

inline constexpr MapRenderProfile gogMap{
    0x120C43, // Map pass 2 call.
    0x136EB0, // Native map copy.
    0x49B764, // Destination surface.
    0x4A7888, // View right.
    0x4A788C, // View bottom.
    0x48CAC0, // Zoom.
    0x2CA5D4, // Pixel format.
    0x2BE0E0, // World left.
    0x2BE0E4, // World top.
    0x48CAB4, // World width.
    0x48CAB0, // World height.
    0x484A90, // Map palette.
    {0, 4, 8, 0x0C, 0x18, 2, 3},
    0x497190, 0x2BE0F4, 0x3F5A80, // Province array, count and terrain table.
    0x65C, 0xDC, 0x594, // Province size, terrain index and winter flag.
    0x5A2794, 0x5A27B0, // Mod name and prefix.
    0x48CAA4, 0x2BE0DC, 0x48CACC, 0x49A048, // Layers, selection, player, clock.
};

inline constexpr GameSessionProfile gogSession{
    0x48CACC, // Player country pointer RVA
    0x497F60, // Network session pointer RVA
    0xAFB,    // Network game flag in the session
};

inline constexpr GameUiProfile gogUi{
    0x13AF10, // Resolve asset path (__fastcall)
    0x234DAA, // Allocate a native control (__cdecl)
    0x1FD350, // Construct an image control (__thiscall)
    0x1FDD40, // Set image transparency (__thiscall)
    0x0E7660, // Draw font text (__thiscall)
    0x227850, // Convert RGB to the surface color (__stdcall)
    0x497E34, // Caption color table pointer
    0x20B360, // Localize a key (__thiscall)
    0x5A28A4, // Localization object
    0x49B8E8, // Language name
    0x497F68, // Interface country pointer
    0x4D14,   // Confirmation dialog on the country controller
    0x80,     // Native image control size
};

inline constexpr UiLayoutProfile gogUiLayout{
    {
        {0x1AE843, "80bb544d000000"},   // Map tooltip.
        {0x1AEAA5, "e856580000"},       // Draw notification flags.
        0x1AE84A, // Resume map tooltip.
        0x1AF04D, // Suppress map tooltip under the panel.
    },
    {
        0x49B7D0, // Surface availability check
        0x1BDF10, // Resize native tooltip (__thiscall)
        0x1355C0, // Blit native tooltip (__thiscall)
        0x4D38,   // Tooltip window on the controller
        0x10,     // Window surface
        0x4D54,   // Map tooltip flag on the controller
    },
    {
        0x497E30, // Native interface pointer
        0x18,     // First entry in the front-to-back drawing list
        0x04,     // Next entry
        0x00,     // Window pointer in an entry
        7,        // Vtable slot used to identify report windows
        0x19BA20, // Report window draw method
        0x27051C, // Native dialog vtable
        0x28205C, // Alternate native dialog vtable
        0x20,     // Window X
        0x24,     // Window Y
        0x18,     // Window width
        0x1C,     // Window height
    },
    {
        0x4A79A4, // Map view pointer
        0x31BC,   // View hides notifiers
        0x3FFAAA, // Global notifier disable flag
        0x1B4300, // Draw native notifiers (__thiscall)
        0x4C18,   // Toolbar on the controller
        0x198,    // Pause button in the toolbar
        0x14,     // Pause button X
        0x18,     // Pause button Y
        {236, 32, 276, 74}, // First map notifier bounds
        224,      // Province sidebar width
    },
    {
        0x400748, // Font manager pointer
        0x49BF28, // Active font theme name
        0x0E6D10, // Measure bitmap text (__thiscall)
        0x04,     // Font manager load method vtable offset
        0x24C,    // First component of the green used by budget bars
    },
    0x64,     // Image bitmap pointer
    0x40,     // Image drawing clip rectangle
    0x49A048, // Game clock pointer
    0x15,     // Zero-based month byte in the packed game date
    0x16,     // Calendar year in the packed game date
};

inline constexpr InterfaceScaleProfile gogInterfaceScale{
    {0x1B4267, "6a208b038d04808d04c5ec000000"},
    {0x1B42BF, "6a208d04808d04c5ec000000"},
    {0x13ADC1, "89701889781c"}, // Coordinates in the native mouse movement event.
    {0x13AE35, "803d1672890000"}, // After the polled client cursor is clamped.
    0x497216,
    {0x1AEA94, "e8f728f1ff"}, // Sidebar pass before the branch that hides notifications.
    0x0C1390,
    {0x0E65C0, "558bec81ec84000000"}, // Common bitmap text renderer.
    {
        {0x174F27, "e83427f7ff"}, {0x174FB6, "e8a526f7ff"}, {0x175045, "e81626f7ff"},
        {0x1750D7, "e88425f7ff"}, {0x175169, "e8f224f7ff"}, {0x1751FB, "e86024f7ff"},
    }, // Budget labels painted into its backing bitmap during construction.
    {
        {0x2794AC, "306c5500"},                  // Refresh the province information bitmap.
        {{0x147200, "e8fb030000"}, {0x147243, "e8b8030000"}, {0x1475DC, "e81f000000"}},
        {0x144CE2, "e899bbffff"},                // Construct the settler panel and paint its instructions.
        {0x1456EE, "8b8b8c0000006a008b01ff500c"}, // Draw the settler help image when needed.
        0x156C30, 0x147600, 0x140880, 0x8C,
        4, 10, 15, 21, 24,
    },
    {0x1AE13A, "8b83084c0000"},     // Before the native navigation and status-bar draw.
    0x10, 0x414, 0x08, 0x14,        // Bitmap height, shadow, glyph table, and inline images.
    0x0E77A1, 0x0E785C,             // Returns from the centered and right-aligned font wrappers.
    {
        {0x1AF009, "8b8b244d00006a008b01ff500c"}, // Foreign pane background before its controls.
        0x4D24, 0x8E38, 0x8D74, 0x278EF0,
        0x14, 0x18, 0x58, 0x10, 0x08,
    },
    {
        {0x1FE190, "558bec568b7108"},             // Draw the registered windows, front to back.
        {0x1FE0C2, "8bcfff75088b76048b07ff5004"}, // Dispatch input to one registered window.
        {0x22AFEA, "ff7604e8b39d00008b4de483c404891eba080000008b5dd443897e04"},
        {0x19BA20, "558bec6aff"},
        {0x1E59E0, "558bec83e4f8"},
        {0x1C1F30, "558bec83e4f8"},
        0x234DA5,   // Release the game's scanline clip spans.
        0xB0,       // The request is shown as a notifier in its collapsed state.
        0x283FAC,   // Right-click command menu window.
        0x5C,       // Menu window on the item renderer.
        0x276810,   // Beginner hints window.
        {{0x1BAD54, "e8770ff8ff"}, {0x1BB4F4, "e8d707f8ff"}},
        {{0x1BAD2E, "e82d0ff8ff"}, {0x1BB4CD, "e88e07f8ff"}},
        {{0x1BAD1E, "e82d10f8ff"}, {0x1BB4BD, "e88e08f8ff"}},
        0x13BCD0, 0x13BC60, 0x13BD50,
        0x275C9C,   // Campaign briefing window vtable.
        0x10,       // Window backing surface.
        0x5C,       // Enables native-size border clip strips after drawing.
        0x48,       // Native drag in progress.
        0x2DC,      // RGB mask applied after the native 16-bit shadow shift.
        0x2730D4,   // Mouse and keyboard event vtable.
    },
    {
        {0x059707, "8b53048b4a18"}, // Native list box wheel bounds check.
        0x059745, 0x05989A, // Handled and unhandled branches.
        0x058F10, 0x059030, 0x0583C0, // Up, down and scrollable.
        0x30, 0x34, 0x2C, 0x28, // Item area.
        0x50, 0x14, 0x18, 0x1C, // Track pointer, position and height.
        0x18, 0x14, // Event position and signed wheel detents.
    },
    {0x274C50, "d0c45000"}, // Options draw vtable entry.
    {0x274C44, "e0c05000"}, // Options destructor vtable entry.
    0x10C4D0,
    0x10C0E0,
    0x0C,
    0x10,
    0x418,
    0x1C,
    {0x1AE753, "8b3548078000"}, // Status icons and date have been drawn, before the tooltip.
    0x400748,
    {{0x1A834C, "e8aff3f3ff"}, {0x1A8438, "e8c3f2f3ff"}, {0x1A84B5, "e846f2f3ff"}},
    0x0E7700,
    {0x1AEA5F, "e85c6bf8ff"}, // Tooltip background blit before text is painted.
    {0x1AEA82, "e9c1050000"}, // Tail call to the tooltip text drawing method.
    0x1AF04D,
    0x5018B8, // Client cursor before the game hit-testing transformation.
    {
        {0x128770, "558bec6aff"},         // Construct all states of a localized button.
        {0x1FDEE0, "558bec83e4f8"},       // Remove a bitmap from the native cache.
        {0x1FD800, "56578bf9807f0c00"},   // Draw an image using its current source frame.
        {0x1AB92B, "e820e1eaff"},       // Paint the main view's introductory text.
        {0x279BB4, "e0b65500"},          // Refresh the land military panel.
        {0x27A028, "80f95500"},          // Refresh the naval military panel.
        {0x149D50, "558bec83e4f8"},      // Refresh the country information panel.
        0x059A50, 0x15B6E0, 0x15F980,
        {0x10A76A, "e8e1920100"}, // Compose the Game Objective Summary bitmap.
        0x123A50,
        0x0E764A, // The two labels on the sidebar ribbon.
        {0x1D9A42, "e879030000"}, // Paint the confirmation before it is first shown.
        0x1D9DC0, 0x2834D0,
        {0x15134F, "e8cce4ffff"}, // Compose only the foreign action pane's cached heading.
        0x14F820,
        {0x27B2C0, "300c5700"}, 0x170C30, // Religion panel refresh vtable slot.
        {{0x15326D, "e8ee43f9ff"}, {0x153313, "e8a844f9ff"}}, // Domestic policy labels at construction.
        {0x0E7660, 0x0E77C0},
        0x84, 0x4D34, // Foreign diplomacy panel owner and heading image.
        {0x140C3C, "e82f85f1ff"}, // Lay out the missionary placement instructions.
        {0x140C4B, "8b57148d4f146a00ff520c"}, // Blit the missionary placement instructions.
        0x059170, 0x14,
    },
    {0x0C, 0x10, 0x1C, 0x20, 0x70, 0x74, 0x2C}, // Native button image.
    0x38,   // Paragraph backing surface.
    0x18,   // Point in the native cursor event.
    0x4C08, // Status text controller.
    0x08,   // First registered popup entry.
    0x04,   // Pointer event payload.
};

inline constexpr DWORD gogCursorRva = 0x5018C0;

inline constexpr BuildProfile gogBuild{
    BuildId::GogX86, "FTG older GOG (8b889c71)", gogWindowPatches, _countof(gogWindowPatches),
    0x22D8B7, // Window creation signature RVA
    gogWindowSignature, sizeof(gogWindowSignature),
    0x2560F0, // CreateWindowExA import RVA
    0x2BE0F8, // Width RVA
    0x2BE0FC, // Height RVA
    0x497E2B, // Windowed flag RVA
    0x22D7A6, // Instruction reading the windowed flag
    &gogMap,
    &gogInterfaceScale,
};
}
