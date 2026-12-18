bool NotifiersVisible() {
    const auto* ui = *reinterpret_cast<const BYTE* const*>(steamImage + profile.toolbar.viewRva);
    return ui && !ui[profile.toolbar.notifiersHiddenOffset] && !steamImage[profile.toolbar.notifiersDisabledRva];
}

BYTE* GameSurface();

bool IsContextMenu(const BYTE* window) {
    return scaleProfile.popup.contextMenuVtableRva &&
        InterfaceScale::Read<DWORD>(window, 0) == steamImageBase + scaleProfile.popup.contextMenuVtableRva;
}

bool IsNativePopup(const BYTE* window) {
    if (!window) return false;
    const auto& dialogs = profile.dialogs;
    const auto* vtable = InterfaceScale::Read<const DWORD*>(window, 0);
    return vtable && (vtable[dialogs.reportVtableSlot] == steamImageBase + dialogs.reportDrawRva ||
        (vtable[3] == steamImageBase + scaleProfile.popup.drawDiplomaticMessage.rva &&
         !InterfaceScale::Read<BYTE>(window, scaleProfile.popup.collapsedDiplomaticMessageOffset)) ||
        IsContextMenu(window) ||
        vtable == reinterpret_cast<const DWORD*>(steamImage + dialogs.eventVtableRva) ||
        vtable == reinterpret_cast<const DWORD*>(steamImage + dialogs.secondEventVtableRva) ||
        vtable == reinterpret_cast<const DWORD*>(steamImage + scaleProfile.popup.beginnerHintVtableRva) ||
        vtable == reinterpret_cast<const DWORD*>(steamImage + scaleProfile.popup.briefingVtableRva));
}

BYTE* FirstPopupEntry() {
    auto* ui = *reinterpret_cast<BYTE* const*>(steamImage + profile.dialogs.interfaceRva);
    return ui ? Field<BYTE*>(ui, profile.dialogs.listOffset) : nullptr;
}

InterfaceScale::PopupLayout PopupBounds(const BYTE* window, const BYTE* surface) {
    using InterfaceScale::Read;
    const auto& dialogs = profile.dialogs;
    const long x = Read<int>(window, dialogs.xOffset);
    const long y = Read<int>(window, dialogs.yOffset);
    const RECT native{x, y, x + Read<int>(window, dialogs.widthOffset), y + Read<int>(window, dialogs.heightOffset)};
    if (!InterfaceScale::ready || !surface) return {native, native};
    const auto& geometry = nativeMap.surface;
    const long screenWidth = Read<int>(surface, geometry.widthOffset);
    const long screenHeight = Read<int>(surface, geometry.heightOffset);
    if (native.right <= 0 || native.bottom <= 0 || x >= screenWidth || y >= screenHeight) return {native, native};
    const auto& sidebar = InterfaceScale::sidebar;
    const long sidebarRight = (std::max)(long(profile.toolbar.sidebarWidth), sidebar.right);
    const long sidebarHeader = sidebar.right && !sidebar.top ?
        InterfaceScale::sidebarNavigationHeight * sidebar.bottom / InterfaceScale::sidebarBottom :
        InterfaceScale::sidebarNavigationHeight;
    const long statusHeight = (std::max)(long(InterfaceScale::toolbarHeight), InterfaceScale::toolbar.bounds.bottom);
    const long mapTop = (std::max)(statusHeight, InterfaceScale::notifiers.bounds.bottom);
    const long width = native.right - native.left;
    const long height = native.bottom - native.top;
    const int fullScale = width > 0 && height > 0 ?
        InterfaceScale::Fit(InterfaceScale::requested, width, height, screenWidth, screenHeight - statusHeight - 4) :
        InterfaceScale::minimum;
    if (IsContextMenu(window) && fullScale > InterfaceScale::minimum) {
        const long scaledWidth = width * fullScale / 100;
        const long scaledHeight = height * fullScale / 100;
        const long left = std::clamp(x, 0L, screenWidth - scaledWidth);
        const long top = std::clamp(y, 0L, screenHeight - scaledHeight);
        return {native, {left, top, left + scaledWidth, top + scaledHeight}};
    }
    const bool fitsMap = width * fullScale / 100 <= screenWidth - sidebarRight - 8;
    const long reservedTop = fitsMap ? mapTop : (std::max)(mapTop, sidebarHeader);
    const long top = height * fullScale / 100 <= screenHeight - reservedTop - 8 ? reservedTop :
        (fitsMap ? statusHeight : (std::max)(statusHeight, sidebarHeader));
    const RECT viewport{fitsMap ? sidebarRight + 4 : 4, top + 4, screenWidth - 4, screenHeight - 4};
    const RECT nativeViewport{fitsMap ? profile.toolbar.sidebarWidth : 0,
        (std::min)(screenHeight - height, notifierSlot.bottom), screenWidth, screenHeight};
    return InterfaceScale::PlacePopup(native, nativeViewport, viewport, InterfaceScale::requested);
}

BYTE* PopupAt(POINT point) {
    auto* surface = GameSurface();
    for (auto* entry = FirstPopupEntry(); entry; entry = Field<BYTE*>(entry, profile.dialogs.nextOffset)) {
        auto* window = Field<BYTE*>(entry, profile.dialogs.windowOffset);
        if (IsNativePopup(window) && Inside(PopupBounds(window, surface).visible, point)) return window;
    }
    return nullptr;
}

DWORD contextContentsResume = 0;

int __declspec(naked) __fastcall OriginalContextContents(BYTE*, void*, int) {
    __asm {
        push ebp
        mov ebp, esp
        and esp, 0FFFFFFF8h
        jmp dword ptr [contextContentsResume]
    }
}

int __fastcall DrawContextContents(BYTE* menu, void*, int pass) {
    contextLabels.Reset();
    contextLabelWindow = nullptr;
    auto* window = Field<BYTE*>(menu, scaleProfile.popup.contextWindowOffset);
    auto* surface = GameSurface();
    if (!window || !surface || !InterfaceScale::ready || InterfaceScale::requested == InterfaceScale::minimum) {
        return OriginalContextContents(menu, nullptr, pass);
    }
    const auto layout = PopupBounds(window, surface);
    if (EqualRect(&layout.native, &layout.visible)) return OriginalContextContents(menu, nullptr, pass);
    // The popup compositor restores the intersections with all windows in front
    // after replaying both menu and popup labels.
    const auto& native = layout.native;
    const RECT local{0, 0, native.right - native.left, native.bottom - native.top};
    auto* backing = Field<BYTE*>(window, scaleProfile.popup.backingSurfaceOffset);
    contextLabels.Add(backing, local, layout.visible, {native.left, native.top}, NativeTextStyle::ContextMenu);
    contextLabelWindow = window;
    auto* previous = nativeLabels;
    nativeLabels = &contextLabels;
    const int result = OriginalContextContents(menu, nullptr, pass);
    nativeLabels = previous;
    return result;
}

bool PopupRegistered(const BYTE* popup) {
    if (!popup) return false;
    for (auto* entry = FirstPopupEntry(); entry; entry = Field<BYTE*>(entry, profile.dialogs.nextOffset)) {
        if (Field<BYTE*>(entry, profile.dialogs.windowOffset) == popup) return true;
    }
    return false;
}

DWORD diplomaticMessageDrawResume = 0;

int __declspec(naked) __fastcall OriginalDiplomaticMessage(BYTE*, void*, int) {
    __asm {
        push ebp
        mov ebp, esp
        and esp, 0FFFFFFF8h
        jmp dword ptr [diplomaticMessageDrawResume]
    }
}

int __fastcall DrawDiplomaticMessage(BYTE* window, void*, int pass) {
    if (!drawingRegisteredWindows && InterfaceScale::ready && InterfaceScale::requested > InterfaceScale::minimum &&
        !Field<BYTE>(window, scaleProfile.popup.collapsedDiplomaticMessageOffset) && PopupRegistered(window)) {
        // The diplomacy list can draw this same expanded window before the registered-window pass.
        return 0;
    }
    return OriginalDiplomaticMessage(window, nullptr, pass);
}

bool PopupDragActive() {
    if (popupHeaderDrag.popup) return true;
    if (PopupRegistered(draggedPopup) && Field<BYTE>(draggedPopup, scaleProfile.popup.draggingOffset)) return true;
    draggedPopup = nullptr;
    return false;
}

void ReleasePopupHeader() {
    const HWND capture = popupHeaderDrag.capture;
    popupHeaderDrag = {};
    if (capture && GetCapture() == capture) ReleaseCapture();
}

bool DragPopupHeader(HWND window, UINT message, LPARAM coordinates) {
    const bool down = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE || message == WM_CAPTURECHANGED || message == WM_NCDESTROY) {
        ReleasePopupHeader();
        return false;
    }
    if (!down && message != WM_MOUSEMOVE && message != WM_LBUTTONUP) return false;
    const POINT mouse{GET_X_LPARAM(coordinates), GET_Y_LPARAM(coordinates)};
    if (popupHeaderDrag.popup) {
        auto* popup = popupHeaderDrag.popup;
        if (message == WM_LBUTTONUP || !popupHeaderDrag.surface || popupHeaderDrag.surface != GameSurface() ||
            !PopupRegistered(popup)) {
            ReleasePopupHeader();
        } else if (message == WM_MOUSEMOVE) {
            const auto layout = PopupBounds(popup, popupHeaderDrag.surface);
            const auto origin = InterfaceScale::PopupDragOrigin(mouse, popupHeaderDrag.grab, layout);
            const auto& geometry = nativeMap.surface;
            const long width = layout.native.right - layout.native.left;
            const long height = layout.native.bottom - layout.native.top;
            const long roomX = Field<int>(popupHeaderDrag.surface, geometry.widthOffset) - width;
            const long roomY = Field<int>(popupHeaderDrag.surface, geometry.heightOffset) - height;
            Field<int>(popup, profile.dialogs.xOffset) = std::clamp(origin.x, 0L, (std::max)(0L, roomX));
            Field<int>(popup, profile.dialogs.yOffset) = std::clamp(origin.y, 0L, (std::max)(0L, roomY));
            InvalidateRect(window, nullptr, FALSE);
        }
        return true;
    }
    if (!down || GetCapture() || !GameSurface()) return false;
    auto* popup = PopupAt(mouse);
    if (!popup || IsContextMenu(popup)) return false;
    auto* surface = GameSurface();
    const auto layout = PopupBounds(popup, surface);
    const long grabY = mouse.y - layout.visible.top;
    constexpr int headerHeight = 24;
    if (grabY * (layout.native.bottom - layout.native.top) >= headerHeight * (layout.visible.bottom - layout.visible.top)) return false;
    popupHeaderDrag = {popup, surface, window, {mouse.x - layout.visible.left, grabY}};
    SetCapture(window);
    if (GetCapture() != window) {
        popupHeaderDrag = {};
        return false;
    }
    return true;
}
