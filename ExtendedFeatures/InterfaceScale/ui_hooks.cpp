#include "graphics_hooks.h"
#include "../renderer.h"
#include <array>
#include <string>
#include <vector>
#include "status_bar.h"
#include "notifier_scale.h"
#include "popup_scale.h"
#include "tooltip_scale.h"
#include "../Water/animated_water.h"
#include "../../Compatibility/GraphicsBuild.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <windowsx.h>

#pragma comment(lib, "gdi32.lib")

namespace {
using Compatibility::steamImage;
using Compatibility::steamImageBase;
auto nativeSession = Compatibility::steamSession;
auto nativeMap = *Compatibility::steamBuild.map;
auto nativeUi = Compatibility::steamUi;
auto profile = Compatibility::steamUiLayout;
DWORD cursorRva = Compatibility::steamCursorRva;
constexpr auto& controls = Compatibility::imageControl;
auto scaleProfile = *Compatibility::steamBuild.interfaceScale;
const auto& buttonImage = scaleProfile.buttonImage;
using ExtraTextProfile = decltype(scaleProfile.extraText);
constexpr auto& steamAbi = *Compatibility::steamBuild.interfaceScale;
constexpr auto& gogAbi = *Compatibility::gogBuild.interfaceScale;
// These offsets are encoded directly in the shared x86 hook instructions.
static_assert(steamAbi.buttonImage.hiddenOffset == gogAbi.buttonImage.hiddenOffset);
static_assert(steamAbi.mouseEventPointOffset == gogAbi.mouseEventPointOffset);
static_assert(steamAbi.topTextControllerOffset == gogAbi.topTextControllerOffset);
static_assert(steamAbi.eventDataOffset == gogAbi.eventDataOffset);
static_assert(steamAbi.diplomacy.backgroundOffset == gogAbi.diplomacy.backgroundOffset);
static_assert(steamAbi.extraText.paragraphImageOffset == gogAbi.extraText.paragraphImageOffset);
static_assert(steamAbi.sidebarText.helpImageOffset == gogAbi.sidebarText.helpImageOffset);
static_assert(Compatibility::steamUiLayout.tooltip.mapTooltipFlagOffset ==
              Compatibility::gogUiLayout.tooltip.mapTooltipFlagOffset);
enum : DWORD {
    imageHiddenOffset = steamAbi.buttonImage.hiddenOffset,
    mouseEventPointOffset = steamAbi.mouseEventPointOffset,
    topTextControllerOffset = steamAbi.topTextControllerOffset,
    popupEventDataOffset = steamAbi.eventDataOffset,
};

enum : DWORD {
    mapTooltipFlagOffset = Compatibility::steamUiLayout.tooltip.mapTooltipFlagOffset,
};
// The first native notifier slot is stationed at this point on the map toolbar.
const auto& notifierSlot = profile.toolbar.firstNotifierBounds;
DWORD scaleNotifierOrigin = notifierSlot.left;
DWORD scaleNotifierTop = notifierSlot.top;
int lastNotifierSlot = -1;
InterfaceScale::PopupLayout foreignDiplomacy;
InterfaceScale::PopupLayout pendingDiplomacy;
InterfaceScale::PopupComposite diplomacyComposite;
BYTE* draggedPopup = nullptr;
POINT popupGrabOffset{};
bool preservePopupClip = false;
bool drawingRegisteredWindows = false;
struct PopupHeaderDrag {
    BYTE* popup = nullptr;
    BYTE* surface = nullptr;
    HWND capture = nullptr;
    POINT grab{};
} popupHeaderDrag;

struct PanelArt {
    BYTE* heading;
    BYTE* options;
    BYTE* buttons[3][3];
};

PanelArt art{};
bool artLoaded = false;
constexpr int interfaceFontHeight = 14;
BYTE* font = nullptr;

struct InterfaceFont {
    int height;
    BYTE* face = nullptr;
    bool attempted = false;
};

InterfaceFont interfaceFonts[]{{24}, {20}, {18}, {14}};
InterfaceFont regularFonts[]{{14}, {10}};
BYTE* activeController = nullptr;
BYTE* activeCountry = nullptr;
BYTE* controllerSurface = nullptr;
BYTE* scaleOptions = nullptr;
enum OptionButton { UiMinus, UiPlus, BarMinus, BarPlus, RendererChoice, FpsCounter, EffectsPage,
                    RestartGame, RestartCancel, RestartConfirm, PreviousPage, NextPage, PickPreset,
                    FirstEffect, OptionButtonCount = FirstEffect + Water::effectCount };
bool showingEffects = false;
int effectPage = 0;
bool confirmRestart = false;
HANDLE restartProcess = nullptr;
const char* restartError = nullptr;

bool RestartPending() {
    if (!restartProcess) return false;
    if (WaitForSingleObject(restartProcess, 0) == WAIT_TIMEOUT) return true;
    CloseHandle(restartProcess);
    restartProcess = nullptr;
    restartError = "Restart cancelled";
    return false;
}

void RequestRestart(HWND window) {
    if (RestartPending()) return;
    wchar_t file[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, file, MAX_PATH);
    const auto* slash = length && length < MAX_PATH ? wcsrchr(file, L'\\') : nullptr;
    restartError = "Check FTGRestart.exe";
    if (!slash) return;
    const std::wstring directory(file, slash - file);
    const auto helper = directory + L"\\FTGRestart.exe";
    std::wstring command = L"\"" + helper + L"\" " + std::to_wstring(reinterpret_cast<UINT_PTR>(window))
                         + L" " + GetCommandLineW();
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        directory.c_str(), &startup, &process)) return;
    CloseHandle(process.hThread);
    restartProcess = process.hProcess;
    restartError = nullptr;
}
RECT graphicsPanel{};
RECT optionButtons[OptionButtonCount] = {};
int scalePress = -1;
bool scaleSaved = true;
POINT pointer = {-1, -1};
template<class T>
T& Field(BYTE* object, size_t offset) {
    return *reinterpret_cast<T*>(object + offset);
}

template<class T>
T Method(BYTE* object, size_t offset) {
    return Field<T>(Field<BYTE*>(object, 0), offset);
}

bool Inside(const RECT& box, POINT p) {
    return p.x >= box.left && p.x < box.right && p.y >= box.top && p.y < box.bottom;
}

RECT Offset(RECT rect, int x, int y) {
    OffsetRect(&rect, x, y);
    return rect;
}

BYTE* LoadImage(const char* path) {
    if (!path || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return nullptr;
    using Allocate = BYTE* (__cdecl*)(size_t);
    using Construct = BYTE* (__thiscall*)(BYTE*, const char*);
    auto* storage = reinterpret_cast<Allocate>(steamImage + nativeUi.allocateRva)(nativeUi.imageControlSize);
    return storage ? reinterpret_cast<Construct>(steamImage + nativeUi.constructImageRva)(storage, path) : nullptr;
}

const char* ThemePath(const char* name) {
    return reinterpret_cast<const char* (__fastcall*)(const char*, void*)>(steamImage + nativeUi.resolveGraphicRva)(name, nullptr);
}

BYTE* ThemeImage(const char* name, int minWidth, int minHeight, bool transparent = false) {
    auto* image = LoadImage(ThemePath(name));
    if (!image) return nullptr;
    const auto& bounds = Field<RECT>(image, controls.sourceRectOffset);
    if (bounds.right < minWidth || bounds.bottom < minHeight || !Field<BYTE*>(image, profile.imageBitmapOffset)) return nullptr;
    if (transparent) reinterpret_cast<void (__thiscall*)(BYTE*)>(steamImage + nativeUi.setTransparencyRva)(image);
    return image;
}

void LoadPanelArt() {
    art.options = ThemeImage("options\\bg_options.bmp", 352, 450);
    art.heading = ThemeImage("ibb\\btn_popupdialog.bmp", 40, 21);
    const char* states[]{"plain", "over", "down"};
    const char* pieces[]{"l", "c", "r"};
    for (int variant = 0; variant < 3; ++variant) {
        for (int part = 0; part < 3; ++part) {
            char path[40];
            snprintf(path, sizeof(path), "ibb\\tbsmall_%s_%s.bmp", states[variant], pieces[part]);
            art.buttons[variant][part] = ThemeImage(path, part == 1 ? 4 : 8, 20, true);
        }
    }
    artLoaded = true;
}

BYTE* GameSurface();

RECT SurfaceBounds(BYTE* surface) {
    const auto& layout = nativeMap.surface;
    return {0, 0, Field<int>(surface, layout.widthOffset), Field<int>(surface, layout.heightOffset)};
}

bool DrawPart(BYTE* image, const RECT& source, int x, int y) {
    auto* surface = GameSurface();
    if (!surface || !image || !Field<BYTE*>(image, profile.imageBitmapOffset)) return false;
    // The game can recreate its render surface when loading another country or scenario.
    Field<BYTE*>(image, controls.surfaceOffset) = surface;
    Field<RECT>(image, profile.imageClipRectOffset) = SurfaceBounds(surface);
    auto& frame = Field<RECT>(image, controls.sourceRectOffset);
    const RECT full = frame;
    frame = source;
    Method<void (__thiscall*)(BYTE*, int, int)>(image, controls.setPositionMethod)(image, x, y);
    Method<void (__thiscall*)(BYTE*, int)>(image, controls.drawMethod)(image, 4);
    frame = full;
    return true;
}

// Tile at full scale so the game keeps its original corners and border thickness.
void Tile(BYTE* image, const RECT& source, const RECT& box) {
    const long width = source.right - source.left;
    const long height = source.bottom - source.top;
    for (long y = box.top; y < box.bottom; y += height) {
        for (long x = box.left; x < box.right; x += width) {
            DrawPart(image, {source.left, source.top, source.left + (std::min)(width, box.right - x),
                             source.top + (std::min)(height, box.bottom - y)}, x, y);
        }
    }
}

void Frame(BYTE* image, const RECT& source, const RECT& box, int edge, bool fill = true) {
    const long sx[]{source.left, source.left + edge, source.right - edge, source.right};
    const long sy[]{source.top, source.top + edge, source.bottom - edge, source.bottom};
    // FTG rounds the horizontal blit coordinates down to even pixels.
    const long left = box.left & ~1L;
    const long right = box.right & ~1L;
    const long dx[]{left, left + edge, right - edge, right};
    const long dy[]{box.top, box.top + edge, box.bottom - edge, box.bottom};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (fill || row != 1 || col != 1) {
                Tile(image, {sx[col], sy[row], sx[col + 1], sy[row + 1]},
                     {dx[col], dy[row], dx[col + 1], dy[row + 1]});
            }
        }
    }
}

const char* LiteralFontText(const char* text, std::string& buffer) {
    if (!std::strpbrk(text, "%\\")) return text;
    for (const char* ch = text; *ch; ++ch) {
        if (*ch == '%' || *ch == '\\') buffer.push_back('\\');
        buffer.push_back(*ch);
    }
    return buffer.c_str();
}

BYTE* LoadInterfaceFont(int height, bool bold = true) {
    auto* fonts = *reinterpret_cast<BYTE* const*>(steamImage + profile.font.managerRva);
    const auto* theme = reinterpret_cast<const char*>(steamImage + profile.font.themeRva);
    if (!fonts || !*theme) return nullptr;

    char path[128];
    snprintf(path, sizeof(path), "gfx\\fonts\\%s\\%d%s.bmp", theme, height, bold ? "bold" : "");
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return nullptr;
    return Method<BYTE* (__thiscall*)(BYTE*, const char*)>(fonts, profile.font.loadMethod)(fonts, path);
}

BYTE* CachedInterfaceFont(InterfaceFont& candidate, bool bold = true) {
    if (!candidate.attempted) {
        candidate.face = LoadInterfaceFont(candidate.height, bold);
        candidate.attempted = true;
    }
    return candidate.face;
}

int TextWidth(const char* text) {
    std::string escaped;
    const auto measure = reinterpret_cast<int (__thiscall*)(BYTE*, const char*)>(steamImage + profile.font.measureRva);
    const int width = measure(font, LiteralFontText(text, escaped));
    return width;
}

void DrawBitmapText(BYTE* face, const char* text, const RECT& clip, unsigned color) {
    using Draw = void (__thiscall*)(BYTE*, const char*, int, int, BYTE*, unsigned, const RECT*);
    auto* surface = GameSurface();
    if (!surface || clip.left < 0 || clip.top < 0) return;
    const auto bounds = SurfaceBounds(surface);
    RECT bounded{};
    if (IntersectRect(&bounded, &clip, &bounds)) {
        reinterpret_cast<Draw>(steamImage + nativeUi.drawTextRva)(face, text, clip.left, clip.top,
                                                               surface, color, &bounded);
    }
}

void Text(const char* text, int x, int y, int width, bool muted = false, bool highlighted = false) {
    if (!font || width <= 0 || !*text) return;
    const auto color = reinterpret_cast<unsigned short (__stdcall*)(int, int, int)>(steamImage + nativeUi.rgbColorRva);
    const unsigned pixel = muted ? color(146, 136, 117) : highlighted ? color(255, 218, 45) : color(249, 218, 154);
    const RECT clip{x, y, x + width, y + 18};
    std::string escaped;
    const char* content = LiteralFontText(text, escaped);
    DrawBitmapText(font, content, clip, pixel);
}

#include "native_text.inl"

#include "bitmap_labels.inl"

void CenterText(const char* label, const RECT& box, bool highlighted = false) {
    if (!font) return;
    const int width = static_cast<int>(box.right - box.left);
    const int inset = (std::max)(0, (width - TextWidth(label)) / 2);
    Text(label, box.left + inset, box.top, width - inset, false, highlighted);
}

void DrawAction(const RECT& box, const char* label, bool hovered, bool down) {
    auto& pieces = art.buttons[hovered ? (down ? 2 : 1) : 0];
    const long x = box.left & ~1L;
    const long end = box.right & ~1L;
    if (pieces[0] && pieces[1] && pieces[2]) {
        DrawPart(pieces[0], {0, 0, 8, 20}, x, box.top);
        Tile(pieces[1], {0, 0, 4, 20}, {x + 8, box.top, end - 8, box.bottom});
        DrawPart(pieces[2], {0, 0, 8, 20}, end - 8, box.top);
    } else if (art.heading) {
        Frame(art.heading, {0, 0, 40, 21}, box, 6);
    }
    CenterText(label, {box.left + 6, box.top + 3, box.right - 6, box.bottom}, hovered);
}

#include "popup_windows.inl"

bool NativeDialogActive(const POINT* at = nullptr) {
    // The local player's confirmation lives on the player controller. Reports and events
    // are separate windows registered on CInterface's drawing list.
    const auto* country = nativeSession.PlayerCountry(steamImage);
    if (activeController && activeCountry == country && controllerSurface == GameSurface() &&
        Field<void*>(activeController, nativeUi.confirmationDialogOffset)) return true;
    if (at) return PopupAt(*at) != nullptr;
    for (auto* entry = FirstPopupEntry(); entry; entry = Field<BYTE*>(entry, profile.dialogs.nextOffset)) {
        if (IsNativePopup(Field<BYTE*>(entry, profile.dialogs.windowOffset))) return true;
    }
    return false;
}

void ClearActiveController() {
    activeController = activeCountry = controllerSurface = nullptr;
}

BYTE* GameSurface() {
    return *reinterpret_cast<BYTE* const*>(steamImage + nativeMap.destinationRva);
}

void PrepareInterfaceArt() {
    if (!artLoaded) LoadPanelArt();
    if (!font) font = LoadInterfaceFont(interfaceFontHeight);
}

bool ScaleOptionsOpen() {
    return scaleOptions && !scaleOptions[scaleProfile.optionsMessageSettingsOffset] &&
           !scaleOptions[scaleProfile.optionsClosedOffset];
}

int SidebarTop() {
    return InterfaceScale::toolbarReady ? 0 : InterfaceScale::sidebarNavigationHeight;
}

int SidebarScale(BYTE* surface) {
    const int width = profile.toolbar.sidebarWidth;
    const auto& geometry = nativeMap.surface;
    const int screenWidth = Field<int>(surface, geometry.widthOffset);
    int reserve = InterfaceScale::minimumMapWidth;
    if (InterfaceScale::toolbarReady) {
        const auto groups = InterfaceScale::NativeToolbarGroups(screenWidth, width);
        const int statusWidth = InterfaceScale::ToolbarContentWidth(groups, width);
        reserve = statusWidth ? statusWidth + 2 * InterfaceScale::toolbarMargin : screenWidth - width;
    }
    const int top = SidebarTop();
    return InterfaceScale::Fit(InterfaceScale::requested, width, InterfaceScale::sidebarBottom - top,
        screenWidth - reserve, Field<int>(surface, geometry.heightOffset) - top);
}

void DrawScaledSidebar(bool visible) {
    const int width = profile.toolbar.sidebarWidth;
    InterfaceScale::ClearSidebar(width);
    if (!visible || !InterfaceScale::ready || InterfaceScale::requested == InterfaceScale::minimum) return;
    auto* surface = GameSurface();
    if (!surface) return;

    const int percent = SidebarScale(surface);
    if (percent == InterfaceScale::minimum) return;
    const int top = SidebarTop();
    const int height = InterfaceScale::sidebarBottom - top;
    if (top) {
        const RECT scaled = InterfaceScale::Bounds(0, top, width, height, percent);
        if (InterfaceScale::Enlarge(surface, nativeMap.surface, scaled, width, height)) {
            InterfaceScale::sidebar = scaled;
        }
        return;
    }

    const RECT scaled = InterfaceScale::Bounds(0, 0, width, height, percent);
    constexpr int navigationHeight = InterfaceScale::sidebarNavigationHeight;
    const int destinationTop = navigationHeight * percent / 100;
    // Leave the native navigation pixels for the final status-bar pass.
    if (InterfaceScale::PaintSurface(surface, nativeMap.surface, scaled, [&](WORD* pixels, int pitch) {
        InterfaceScale::Stretch(pixels + destinationTop * pitch, pixels + navigationHeight * pitch, pitch,
            width, height - navigationHeight, scaled.right, scaled.bottom - destinationTop);
    })) InterfaceScale::sidebar = scaled;
}

InterfaceScale::ToolbarLayout LayoutStatusBar(BYTE* surface) {
    const int nativeLeft = profile.toolbar.sidebarWidth;
    const int visibleLeft = (std::max)(nativeLeft, static_cast<int>(InterfaceScale::sidebar.right));
    return InterfaceScale::StatusBarLayout(Field<int>(surface, nativeMap.surface.widthOffset),
        nativeLeft, visibleLeft, InterfaceScale::toolbarRequested);
}

void DrawScaleRow(const RECT& row, OptionButton item, const char* label, int percent) {
    auto& minus = optionButtons[item];
    auto& plus = optionButtons[item + 1];
    minus = {row.right - 94, row.top, row.right - 66, row.bottom};
    plus = {row.right - 28, row.top, row.right, row.bottom};
    char value[8]{};
    snprintf(value, sizeof(value), "%d%%", percent);
    Text(label, row.left, row.top + 3, minus.left - row.left);
    DrawAction(minus, "-", Inside(minus, pointer), scalePress == item);
    DrawAction(plus, "+", Inside(plus, pointer), scalePress == item + 1);
    CenterText(value, {minus.right, row.top + 3, plus.left, row.bottom}, true);
}

void DrawEffectOption(const RECT& row, int item, const char* label, bool enabled) {
    auto& button = optionButtons[item];
    button = {row.right - 50, row.top, row.right, row.bottom};
    Text(label, row.left, row.top + 3, button.left - row.left);
    DrawAction(button, enabled ? "ON" : "OFF", Inside(button, pointer), scalePress == item);
}

const char* OptionHelp(int id) {
    switch (id) {
    case UiMinus: case UiPlus: return "Changes the size of panels and menus without zooming the map.";
    case BarMinus: case BarPlus: return "Changes the size of the resource bar at the top of the screen.";
    case RendererChoice: return "Switches between DirectDraw, DX11 and Vulkan. Restart to apply.";
    case FpsCounter: return "Shows frames per second below the resource bar.";
    case EffectsPage: return showingEffects ? "Return to display and interface settings." :
        "Open the map effects and style pages.";
    case RestartGame: return "Open the restart confirmation. Save your campaign first.";
    case RestartConfirm: return "Close and reopen the game. Unsaved progress will be lost.";
    case RestartCancel: return "Keep playing without restarting.";
    case PreviousPage: return "Show the previous page of map effects.";
    case NextPage: return "Show the next page of map effects.";
    case PickPreset:
        return Water::style == Water::Player ?
            "Player remembers your choices. Click to try Classic without changing Player." :
            "Click for the next style. Return to Player to restore your own settings.";
    default: return Water::effects[id - FirstEffect].hint;
    }
}

void DrawOptionHelp(long labelLeft) {
    if (!Inside(graphicsPanel, pointer) || scalePress >= 0) return;
    for (int id = 0; id < OptionButtonCount; ++id) {
        RECT area = optionButtons[id];
        if (area.right <= area.left) continue;
        if (id >= FirstEffect || id == RendererChoice || id == FpsCounter || id == UiPlus || id == BarPlus)
            area.left = labelLeft;
        if (!Inside(area, pointer)) continue;

        // Draw inside the panel so the next native repaint also clears the hint.
        const long left = graphicsPanel.left + 12, right = graphicsPanel.right - 12;
        std::string help = OptionHelp(id);
        if (id >= FirstEffect + Water::gpuFirst && Video::active == Video::Renderer::DirectDraw)
            help += " Requires DX11 or Vulkan.";
        std::vector<std::string> lines;
        size_t start = 0;
        while (start < help.size()) {
            size_t end = help.size();
            while (TextWidth(help.substr(start, end - start).c_str()) > right - left - 22) {
                const auto space = help.rfind(' ', end - 1);
                if (space == std::string::npos || space <= start) break;
                end = space;
            }
            lines.push_back(help.substr(start, end - start));
            start = end + 1;
        }
        const long height = 18 * static_cast<long>(lines.size()) + 18;
        const long top = pointer.y < (graphicsPanel.top + graphicsPanel.bottom) / 2 ?
            graphicsPanel.bottom - height - 19 : graphicsPanel.top + 19;
        const RECT box{left, top, right, top + height};
        if (art.heading) Frame(art.heading, {0, 0, 40, 21}, box, 6);
        else Tile(art.options, {160, 200, 192, 220}, box);
        long y = top + 9;
        for (const auto& line : lines) {
            CenterText(line.c_str(), {left + 10, y, right - 10, y + 18});
            y += 18;
        }
        return;
    }
}

int __fastcall DrawScaleOptions(BYTE* option, void*, int pass) {
    using Draw = int (__thiscall*)(BYTE*, int);
    const int result = reinterpret_cast<Draw>(steamImage + scaleProfile.optionsDrawRva)(option, pass);
    scaleOptions = option;
    graphicsPanel = {};
    std::fill(std::begin(optionButtons), std::end(optionButtons), RECT{});
    if (!InterfaceScale::ready || !ScaleOptionsOpen()) return result;
    PrepareInterfaceArt();
    if (!font || (!art.options && !art.heading)) return result;
    auto* background = Field<BYTE*>(option, scaleProfile.optionsBackgroundOffset);
    if (!background) return result;
    POINT origin{};
    Method<void (__thiscall*)(BYTE*, POINT*)>(background, scaleProfile.controlPositionSlot)(background, &origin);
    auto* surface = GameSurface();
    if (!surface) return result;
    // Leave the full native dialog free for the speed, autosave and volume controls.
    const auto screen = SurfaceBounds(surface);
    const long x = (origin.x + 352 + 8) & ~1L;
    const long y = origin.y;
    const long width = (std::min)(352L, screen.right - x - 8) & ~3L;
    if (width < 208 || y < 0 || y + 450 > screen.bottom) return result;
    graphicsPanel = {x, y, x + width, y + 450};
    if (art.options) {
        // Trim the middle of the ribbon on narrow screens, preserving both borders.
        const long half = width / 2;
        DrawPart(art.options, {0, 0, half, 450}, x, y);
        DrawPart(art.options, {352 - half, 0, 352, 450}, x + half, y);
    } else {
        Frame(art.heading, {0, 0, 40, 21}, graphicsPanel, 6);
    }
    const long inset = (std::max)(24L, (width - 232) / 2) & ~1L;
    const auto row = [&](long dy) -> RECT { return {x + inset, y + dy, x + width - inset, y + dy + 20}; };
    const bool compact = width < 264;
    auto* labelFont = font;
    if (auto* title = CachedInterfaceFont(interfaceFonts[2])) font = title;
    const auto& group = Water::pages[effectPage];
    CenterText(showingEffects ? group.title : "GRAPHICS", row(32), true);
    font = labelFont;
    const bool pending = RestartPending();
    if (confirmRestart || pending) {
        CenterText("RESTART GAME", row(101), true);
        if (pending) {
            CenterText("Closing game...", row(191));
        } else {
            CenterText("Unsaved progress", row(154));
            CenterText("will be lost.", row(177), true);
            CenterText(nativeSession.SinglePlayer(steamImage) ? "No automatic save." : "You will disconnect.", row(210));
            auto& cancel = optionButtons[RestartCancel];
            auto& accept = optionButtons[RestartConfirm];
            cancel = row(266);
            accept = row(300);
            DrawAction(cancel, "CANCEL", Inside(cancel, pointer), scalePress == RestartCancel);
            DrawAction(accept, "RESTART NOW", Inside(accept, pointer), scalePress == RestartConfirm);
        }
        DrawOptionHelp(x + inset);
        return result;
    }
    if (Water::activeRenderer) {
        auto& page = optionButtons[EffectsPage];
        page = row(showingEffects ? 359 : 324);
        DrawAction(page, showingEffects ? "BACK" : "MAP EFFECTS",
                   Inside(page, pointer), scalePress == EffectsPage);
        if (showingEffects) {
            const bool styles = group.first == Water::gpuFirst;
            for (int i = 0; i < group.count; ++i) {
                const int id = group.first + i;
                const auto& effect = Water::effects[id];
                DrawEffectOption(row((styles ? 173 : 78) + 30 * i), FirstEffect + id, effect.label, effect.enabled);
            }
            if (styles) {
                CenterText("APPLY PRESET", row(77), true);
                auto& preset = optionButtons[PickPreset];
                preset = row(105);
                DrawAction(preset, Water::presets[Water::style].name, Inside(preset, pointer), scalePress == PickPreset);
                CenterText("DX11 / VULKAN", row(144), true);
            }
            const auto bar = row(328);
            auto& prev = optionButtons[PreviousPage];
            auto& next = optionButtons[NextPage];
            prev = {bar.left, bar.top, bar.left + 46, bar.bottom};
            next = {bar.right - 46, bar.top, bar.right, bar.bottom};
            DrawAction(prev, "<", Inside(prev, pointer), scalePress == PreviousPage);
            DrawAction(next, ">", Inside(next, pointer), scalePress == NextPage);
            char number[16]{};
            snprintf(number, sizeof(number), "%d / %d", effectPage + 1, Water::pageCount);
            CenterText(number, {prev.right, bar.top + 3, next.left, bar.bottom}, true);
            const char* hint = styles && Video::active == Video::Renderer::DirectDraw ?
                "GPU filters inactive" : "Changes saved instantly";
            CenterText(scaleSaved ? hint : "Could not save settings", row(394), !scaleSaved);
            DrawOptionHelp(x + inset);
            return result;
        }
    }
    CenterText("INTERFACE", row(95), true);
    DrawScaleRow(row(124), UiMinus, compact ? "UI" : "UI SCALE", InterfaceScale::requested);
    if (InterfaceScale::toolbarReady)
        DrawScaleRow(row(156), BarMinus, compact ? "TOP BAR" : "TOP BAR SCALE", InterfaceScale::toolbarRequested);
    CenterText("DISPLAY", row(230), true);
    const int sidebar = SidebarScale(surface);
    const int bar = InterfaceScale::toolbar.percent;
    if (sidebar < InterfaceScale::requested || (InterfaceScale::toolbarReady && bar < InterfaceScale::toolbarRequested)) {
        char limits[48]{};
        snprintf(limits, sizeof(limits), "Fits: UI %d%%, Bar %d%%", sidebar, bar);
        CenterText(limits, row(185));
    }
    const auto renderer = row(260);
    auto& button = optionButtons[RendererChoice];
    button = {renderer.right - (compact ? 64 : 102), renderer.top, renderer.right, renderer.bottom};
    Text("RENDERER", renderer.left, renderer.top + 3, button.left - renderer.left);
    DrawAction(button, compact && Video::requested == Video::Renderer::DirectDraw ? "DDraw" : Video::Name(Video::requested),
               Inside(button, pointer), scalePress == RendererChoice);
    DrawEffectOption(row(292), FpsCounter, "SHOW FPS", Video::showFps);
    auto& restart = optionButtons[RestartGame];
    restart = row(356);
    DrawAction(restart, "RESTART GAME", Inside(restart, pointer), scalePress == RestartGame);
    const char* status = "Changes saved instantly";
    if (Video::requested != Video::active) {
        if (Video::requested == Video::startup)
            status = Video::active == Video::Renderer::DX11 ? "Using DX11" : "Using DirectDraw";
        else if (Video::requested == Video::Renderer::DirectDraw)
            status = "Restart the game";
        else
            status = compact ? "Restart in window" : "Restart in windowed mode";
    }
    if (!scaleSaved) status = "Could not save settings";
    CenterText(restartError ? restartError : status, row(394), restartError || !scaleSaved);
    DrawOptionHelp(x + inset);
    return result;
}

BYTE* __fastcall CloseScaleOptions(BYTE* option, void*, unsigned flags) {
    if (scaleOptions == option) {
        showingEffects = false;
        confirmRestart = false;
        restartError = nullptr;
        scaleOptions = nullptr;
        scalePress = -1;
    }
    using Destroy = BYTE* (__thiscall*)(BYTE*, unsigned);
    return reinterpret_cast<Destroy>(steamImage + scaleProfile.optionsDestroyRva)(option, flags);
}

#include "sidebar.inl"

void __fastcall DrawSidebarPass(BYTE* object, void*, int pass) {
    using Draw = void (__thiscall*)(BYTE*, int);
    reinterpret_cast<Draw>(steamImage + scaleProfile.sidebarNativeDrawRva)(object, pass);
    auto* surface = GameSurface();
    const bool visible = SidebarVisible(surface);
    RestoreBitmapLabels(budgetText);
    RestoreBitmapLabels(provinceText);
    RestoreBitmapLabels(tradeText);
    RestoreBitmapLabels(settlerText);
    RestoreBitmapLabels(mainText);
    RestoreBitmapLabels(landText);
    RestoreBitmapLabels(navalText);
    RestoreBitmapLabels(countryText);
    RestoreBitmapLabels(religionText);
    RestoreBitmapLabels(policiesText);
    foreignDiplomacy = {};
    bool diplomacyEnlarged = false;
    if (visible && pendingDiplomacy.visible.right && NotifiersVisible()) {
        diplomacyEnlarged = diplomacyComposite.Finish(surface, nativeMap.surface, pendingDiplomacy, 0, nullptr, true);
        foreignDiplomacy = pendingDiplomacy;
    }
    DrawScaledSidebar(visible);
    nativeLabels = nullptr;
    const bool enlarged = InterfaceScale::sidebar.right != 0;
    const int format = *reinterpret_cast<const int*>(steamImage + nativeMap.pixelFormatRva);
    const int greenBits = enlarged && (format == 0 || format == 1) ? 6 - format : 0;
    SmoothRecordedText(surface, provinceText, greenBits);
    SmoothRecordedText(surface, tradeText, greenBits);
    SmoothRecordedText(surface, settlerText, greenBits);
    SmoothRecordedText(surface, landText, greenBits);
    SmoothRecordedText(surface, navalText, greenBits);
    SmoothRecordedText(surface, countryText, greenBits);
    SmoothRecordedText(surface, sidebarTitles, greenBits);
    SmoothRecordedText(surface, diplomacyHeadingText, diplomacyEnlarged ? greenBits : 0);
    sidebarLabels.Paint(surface, enlarged);
    if (!NotifiersVisible()) {
        InterfaceScale::notifiers.bounds = {};
    }
}

void DrawFrameRate(BYTE* surface, LONG toolbarBottom, RECT flags) {
    if (!Video::showFps) return;
    // System DirectDraw presents outside our proxy. Count the campaign HUD pass there.
    if (!Video::presenting) Video::frameRate.Tick();
    const LONG right = SurfaceBounds(surface).right - 72;
    LONG top = (std::max)(toolbarBottom, LONG(InterfaceScale::toolbarHeight)) + 6;
    if (flags.right > right - 80 && flags.left < right && flags.bottom > top && flags.top < top + 20)
        top = flags.bottom + 4;
    if (right < 80 || top + 20 > SurfaceBounds(surface).bottom) return;
    PrepareInterfaceArt();
    if (!font) return;
    char label[20] = "-- FPS";
    if (Video::frameRate.fps) snprintf(label, sizeof(label), "%u FPS", Video::frameRate.fps);
    DrawAction({right - 80, top, right, top + 20}, label, false, false);
}

void __fastcall DrawNotifications(BYTE* controller, void*) {
    auto* country = nativeSession.PlayerCountry(steamImage);
    auto* surface = GameSurface();
    const bool visible = country && surface && NotifiersVisible();
    if (!visible) {
        InterfaceScale::toolbar = {};
        InterfaceScale::sidebarDrag = false;
    }
    const auto status = visible && surface && InterfaceScale::toolbarReady ?
        LayoutStatusBar(surface) :
        InterfaceScale::ToolbarLayout{};
    scaleNotifierTop = (std::max)(notifierSlot.top, status.bounds.bottom);
    scaleNotifierOrigin = (std::max)(long(profile.toolbar.sidebarWidth), InterfaceScale::sidebar.right) +
        notifierSlot.left - profile.toolbar.sidebarWidth;
    lastNotifierSlot = -1;
    auto& strip = InterfaceScale::notifiers;
    strip.bounds = {};
    const POINT origin{static_cast<long>(scaleNotifierOrigin), static_cast<long>(scaleNotifierTop)};
    const auto& geometry = nativeMap.surface;
    const bool captured = visible && surface && InterfaceScale::ready &&
        InterfaceScale::requested > InterfaceScale::minimum && strip.Capture(surface, geometry, origin);
    reinterpret_cast<void (__thiscall*)(BYTE*)>(steamImage + profile.toolbar.drawRva)(controller);
    if (!visible || surface != GameSurface() || country != nativeSession.PlayerCountry(steamImage)) {
        ClearActiveController();
        return;
    }
    if (controller != activeController || country != activeCountry || surface != controllerSurface) {
        ClearActiveController();
        activeController = controller;
        activeCountry = country;
        controllerSurface = surface;
    }
    constexpr int flagWidth = InterfaceScale::NotifierStrip::slotWidth;
    constexpr int flagHeight = InterfaceScale::NotifierStrip::height;
    const int notifierCount = lastNotifierSlot + 1;
    int flagScale = InterfaceScale::minimum;
    if (captured && notifierCount > 0 && notifierCount <= InterfaceScale::NotifierStrip::maxSlots) {
        flagScale = InterfaceScale::Fit(InterfaceScale::requested, notifierCount * flagWidth, flagHeight,
            Field<int>(surface, geometry.widthOffset) - origin.x, Field<int>(surface, geometry.heightOffset) - origin.y);
    }
    if (flagScale > InterfaceScale::minimum)
        strip.Enlarge(surface, geometry, InterfaceScale::Bounds(origin.x, origin.y, notifierCount * flagWidth,
                       flagHeight, flagScale), notifierCount);
    RECT flags = strip.bounds;
    if (notifierCount > 0 && IsRectEmpty(&flags))
        flags = {origin.x, origin.y, origin.x + notifierCount * flagWidth, origin.y + flagHeight};
    Video::singlePlayerFrame = !ScaleOptionsOpen() && nativeSession.SinglePlayer(steamImage);
    DrawFrameRate(surface, status.bounds.bottom, flags);
}

struct PopupTooltipSource {
    const BYTE* window = nullptr;
    POINT cursor{};
};

PopupTooltipSource popupTooltipSource;

POINT PhysicalCursor() {
    return *reinterpret_cast<const POINT*>(steamImage + scaleProfile.physicalCursorRva);
}

bool __cdecl SuppressMapTooltip() {
    const auto mouse = PhysicalCursor();
    if (PopupDragActive()) return true;
    if (const auto* window = PopupAt(mouse)) {
        return popupTooltipSource.window != window || popupTooltipSource.cursor.x != mouse.x ||
            popupTooltipSource.cursor.y != mouse.y;
    }
    for (auto* entry = FirstPopupEntry(); entry; entry = Field<BYTE*>(entry, profile.dialogs.nextOffset)) {
        auto* window = Field<BYTE*>(entry, profile.dialogs.windowOffset);
        if (window && Field<DWORD>(window, 0) == steamImageBase + scaleProfile.popup.briefingVtableRva) return true;
    }

    return false;
}

DWORD drawTooltipResume = 0;
DWORD skipTooltip = 0;
void __declspec(naked) OverlayTooltipHook() {
    __asm {
        pushad
        call SuppressMapTooltip
        test al, al
        popad
        jnz suppressed
        cmp byte ptr [ebx + mapTooltipFlagOffset], 0
        jmp dword ptr [drawTooltipResume]
    suppressed:
        jmp dword ptr [skipTooltip]
    }
}

#include "map_ui.inl"

} // namespace

void SelectInterfaceScaleBuild(const Compatibility::GraphicsBuild& graphics) {
    nativeSession = graphics.session;
    nativeMap = *graphics.build.map;
    nativeUi = graphics.ui;
    profile = graphics.layout;
    scaleProfile = *graphics.build.interfaceScale;
    cursorRva = graphics.cursorRva;

    nativeFontResume = steamImageBase + scaleProfile.fontDraw.EndRva();
    nativeButtonResume = steamImageBase + scaleProfile.extraText.buttonCompose.EndRva();
    nativeReleaseResume = steamImageBase + scaleProfile.extraText.releaseBitmap.EndRva();
    nativeImageResume = steamImageBase + scaleProfile.extraText.drawImage.EndRva();
    nativeCountryTextResume = steamImageBase + scaleProfile.extraText.countryRefresh.EndRva();
    reportComposeResume = steamImageBase + scaleProfile.popup.composeReport.EndRva();
    contextContentsResume = steamImageBase + scaleProfile.popup.drawContextContents.EndRva();
    diplomaticMessageDrawResume = steamImageBase + scaleProfile.popup.drawDiplomaticMessage.EndRva();
    diplomacyBackgroundResume = steamImageBase + scaleProfile.diplomacy.background.EndRva();
    missionaryPromptResume = steamImageBase + scaleProfile.extraText.missionaryPromptDraw.EndRva();
    settlerPromptResume = steamImageBase + scaleProfile.sidebarText.settlerPromptDraw.EndRva();
    drawTooltipResume = steamImageBase + profile.hooks.resumeMapTooltipRva;
    skipTooltip = steamImageBase + profile.hooks.skipMapTooltipRva;
    notifierFrameResume = steamImageBase + scaleProfile.notifierFramePosition.EndRva();
    notifierIconResume = steamImageBase + scaleProfile.notifierIconPosition.EndRva();
    mouseMovePointResume = steamImageBase + scaleProfile.mouseMovePoint.EndRva();
    cursorPointResume = steamImageBase + scaleProfile.cursorPoint.EndRva();
    windowMouseFlag = steamImageBase + scaleProfile.windowMouseFlagRva;
    topTextStartResume = steamImageBase + scaleProfile.topTextStart.EndRva();
    popupClipResume = steamImageBase + scaleProfile.popup.commitClipSpans.EndRva();
    freePopupSpans = steamImageBase + scaleProfile.popup.freeClipSpansRva;
    popupInputResume = steamImageBase + scaleProfile.popup.input.EndRva();
    listWheelHandled = steamImageBase + scaleProfile.list.wheelHandledRva;
    listWheelMissed = steamImageBase + scaleProfile.list.wheelMissedRva;
    statusBarResume = steamImageBase + scaleProfile.statusBarDraw.EndRva();
    statusBarFontManager = steamImageBase + scaleProfile.fontManagerRva;
    tooltipTextResume = steamImageBase + scaleProfile.tooltipEndRva;
    scaleNotifierOrigin = notifierSlot.left;
    scaleNotifierTop = notifierSlot.top;
}

void ResetUiLayoutPanel() {
    InterfaceScale::ClearSidebar(profile.toolbar.sidebarWidth);
    InterfaceScale::toolbar = {};
    InterfaceScale::notifiers.bounds = {};
    InterfaceScale::sidebarDrag = false;
    draggedPopup = nullptr;
    ReleasePopupHeader();
    foreignDiplomacy = pendingDiplomacy = {};
    contextLabelWindow = nullptr;
    contextLabels.Reset();
    nativeLabels = nullptr;
    ClearActiveController();
}

#include "options_input.inl"

bool InterfaceScaleUsesNativeCoordinates(POINT point) {
    return ScaleOptionsOpen() || PopupDragActive() || NativeDialogActive(&point);
}

POINT InterfaceScaleGamePoint(POINT physical) {
    const auto& toolbar = InterfaceScale::toolbar;
    const auto& sidebar = InterfaceScale::sidebar;
    const bool inSidebar = InterfaceScale::Contains(sidebar, physical) ||
        (InterfaceScale::sidebarDrag && sidebar.right);
    const bool overToolbar = InterfaceScale::Contains(toolbar.bounds, physical);
    const bool overFlags = InterfaceScale::Contains(InterfaceScale::notifiers.bounds, physical);
    const bool overDiplomacy = InterfaceScale::Contains(foreignDiplomacy.visible, physical);
    if ((!inSidebar && !overToolbar && !overFlags && !overDiplomacy) || InterfaceScaleUsesNativeCoordinates(physical)) return physical;
    if (!inSidebar) {
        if (overDiplomacy) return PopupGamePoint(physical, foreignDiplomacy);
        return overToolbar ? toolbar.ToGamePoint(physical) : InterfaceScale::notifiers.ToGamePoint(physical);
    }
    return InterfaceScale::SidebarPoint(physical, sidebar, InterfaceScale::sidebarWidth);
}

#include "scale_bindings.inl"
