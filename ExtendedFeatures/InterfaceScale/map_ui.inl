// Position the native notifier art and hitboxes beside the resized sidebar.
DWORD notifierFrameResume = 0;
DWORD notifierIconResume = 0;

void __declspec(naked) NotifierFramePosition() {
    __asm {
        push dword ptr [scaleNotifierTop]
        mov eax, [ebx]
        lea eax, [eax + eax*4]
        pushfd
        shl eax, 3
        add eax, dword ptr [scaleNotifierOrigin]
        popfd
        jmp dword ptr [notifierFrameResume]
    }
}

void __declspec(naked) NotifierIconPosition() {
    __asm {
        push dword ptr [scaleNotifierTop]
        mov dword ptr [lastNotifierSlot], eax
        lea eax, [eax + eax*4]
        pushfd
        shl eax, 3
        add eax, dword ptr [scaleNotifierOrigin]
        popfd
        jmp dword ptr [notifierIconResume]
    }
}

void __cdecl ScaleNativeMouseEvent(POINT* payload, int x, int y) {
    *payload = InterfaceScaleGamePoint({x, y});
}

void __cdecl ScaleNativeCursor() {
    auto& cursor = *reinterpret_cast<POINT*>(steamImageBase + cursorRva);
    cursor = InterfaceScaleGamePoint(cursor);
}

DWORD mouseMovePointResume = 0;
DWORD cursorPointResume = 0;
DWORD windowMouseFlag = 0;

void __declspec(naked) NativeMouseMovePoint() {
    __asm {
        pushfd
        pushad
        push edi
        push esi
        lea eax, [eax + mouseEventPointOffset]
        push eax
        call ScaleNativeMouseEvent
        add esp, 12
        popad
        popfd
        jmp dword ptr [mouseMovePointResume]
    }
}

void __declspec(naked) NativeCursorPoint() {
    __asm {
        pushad
        call ScaleNativeCursor
        popad
        push eax
        mov eax, dword ptr [windowMouseFlag]
        cmp byte ptr [eax], 0
        pop eax
        jmp dword ptr [cursorPointResume]
    }
}

void __cdecl BeginNativeTopText() {
    topLabels.Reset();
    topBarText.Reset();
    auto* surface = GameSurface();
    if (!InterfaceScale::toolbarReady || !SidebarVisible(surface)) return;
    const auto layout = LayoutStatusBar(surface);
    for (const auto& group : layout.groups) {
        topLabels.Add(surface, {group.left, 0, group.right, InterfaceScale::toolbarHeight},
                     {group.scaledLeft, 0, group.scaledRight, layout.bounds.bottom}, {}, NativeTextStyle::Toolbar);
    }

    const auto& sidebar = InterfaceScale::sidebar;
    if (sidebar.right && !sidebar.top) {
        const long width = profile.toolbar.sidebarWidth;
        constexpr long height = InterfaceScale::sidebarNavigationHeight;
        topLabels.Add(surface, {0, 0, width, height},
                      {0, 0, sidebar.right, height * sidebar.bottom / InterfaceScale::sidebarBottom});
    }
    nativeLabels = &topLabels;
}

DWORD topTextStartResume = 0;

void __declspec(naked) NativeTopTextStart() {
    __asm {
        pushfd
        pushad
        call BeginNativeTopText
        popad
        popfd
        mov eax, [ebx + topTextControllerOffset]
        jmp dword ptr [topTextStartResume]
    }
}

void __cdecl ScaleStatusBar() {
    InterfaceScale::toolbar = {};
    auto* surface = GameSurface();
    if (!InterfaceScale::toolbarReady || !SidebarVisible(surface)) return;
    nativeLabels = nullptr;
    const auto& geometry = nativeMap.surface;
    const auto layout = LayoutStatusBar(surface);
    if (InterfaceScale::ComposeToolbar(surface, geometry, layout)) InterfaceScale::toolbar = layout;
    const auto& sidebar = InterfaceScale::sidebar;
    if (sidebar.right && !sidebar.top) {
        const int width = profile.toolbar.sidebarWidth;
        constexpr int height = InterfaceScale::sidebarNavigationHeight;
        const RECT navigation{0, 0, sidebar.right, height * sidebar.bottom / InterfaceScale::sidebarBottom};
        InterfaceScale::Enlarge(surface, geometry, navigation, width, height);
    }
    const int format = *reinterpret_cast<const int*>(steamImage + nativeMap.pixelFormatRva);
    const int greenBits = InterfaceScale::toolbar.bounds.bottom > 0 && (format == 0 || format == 1) ? 6 - format : 0;
    SmoothRecordedText(surface, topBarText, greenBits);
    topLabels.Paint(surface, InterfaceScale::toolbar.bounds.bottom > 0 || sidebar.right > 0);
}

RECT DrawNativePopup(BYTE* window, int pass, const std::vector<RECT>& covered) {
    using Draw = void (__thiscall*)(BYTE*, int);
    const auto draw = Method<Draw>(window, 3 * sizeof(DWORD));
    auto* surface = GameSurface();
    const bool contextCaption = contextLabelWindow == window;
    if (contextCaption) contextLabelWindow = nullptr;
    if (!surface || !InterfaceScale::ready || InterfaceScale::requested == InterfaceScale::minimum ||
        !IsNativePopup(window)) {
        draw(window, pass);
        return {};
    }
    const auto& dialogs = profile.dialogs;
    const auto& geometry = nativeMap.surface;
    int& x = Field<int>(window, dialogs.xOffset);
    int& y = Field<int>(window, dialogs.yOffset);
    const int width = Field<int>(window, dialogs.widthOffset);
    const int height = Field<int>(window, dialogs.heightOffset);
    const int screenWidth = Field<int>(surface, geometry.widthOffset);
    const int screenHeight = Field<int>(surface, geometry.heightOffset);
    if (x + width <= 0 || y + height <= 0 || x >= screenWidth || y >= screenHeight) {
        draw(window, pass);
        return {};
    }
    if (width > 0 && width <= screenWidth && height > 0 && height <= screenHeight) {
        x = std::clamp(x, 0, screenWidth - width);
        const int roomAbove = screenHeight - height;
        const int nativeTop = (std::min)(roomAbove, static_cast<int>(notifierSlot.bottom));
        y = std::clamp(y, nativeTop, roomAbove);
    }
    const auto layout = PopupBounds(window, surface);
    auto& compositor = InterfaceScale::popupComposite;
    if (EqualRect(&layout.native, &layout.visible) || !compositor.Capture(surface, geometry, layout.native, 8)) {
        draw(window, pass);
        if (contextCaption) contextLabels.Paint(surface, false);
        return layout.native;
    }
    popupLabels.Reset();
    const DWORD vtable = Field<DWORD>(window, 0) - steamImageBase;
    SidebarBitmapText* captions = nullptr;
    if (vtable == scaleProfile.popup.briefingVtableRva) captions = &briefingText;
    if (vtable == scaleProfile.extraText.surrenderVtableRva) captions = &surrenderText;
    const auto textStyle = IsContextMenu(window) ? NativeTextStyle::ContextMenu : NativeTextStyle::Popup;
    popupLabels.Add(surface, layout.native, layout.visible, {}, textStyle);
    auto* backing = Field<BYTE*>(window, scaleProfile.popup.backingSurfaceOffset);
    const TextPlacement placement{backing, {0, 0, width, height}, layout.visible, {x, y}, textStyle};
    popupLabels.Add(backing, placement.source, placement.destination, placement.nativeOrigin, textStyle);
    if (!captions && backing) {
        const auto report = reportCaptions.find(backing);
        if (report != reportCaptions.end() && report->second.window == window &&
            report->second.vtable == steamImageBase + vtable) {
            captions = &report->second.captions;
        }
    }
    auto* previous = nativeLabels;
    const bool overlaps = std::any_of(covered.begin(), covered.end(), [&](const RECT& box) {
        RECT intersection{};
        return IntersectRect(&intersection, &box, &layout.visible) != FALSE;
    });
    const bool replayCaptions = compositor.ProtectFrontWindows(layout.visible, covered);
    nativeLabels = replayCaptions ? &popupLabels : nullptr;
    const bool replaceCaptions = replayCaptions && captions && backing && captions->bitmap == backing;
    if (replaceCaptions) RecordCachedBitmapLabels(*captions, popupLabels, &placement, true);
    // The native renderer reserves border strips at its original position.
    // Once the window is moved, those strips can cut through other panels.
    auto& borderClip = Field<BYTE>(window, scaleProfile.popup.borderClipOffset);
    const BYTE savedClip = borderClip;
    const bool savedPreserve = preservePopupClip;
    borderClip = 0;
    preservePopupClip = true;
    draw(window, pass);
    preservePopupClip = savedPreserve;
    borderClip = savedClip;
    if (replaceCaptions) RestoreBitmapLabels(*captions);
    nativeLabels = previous;

    WORD tintMask = 0;
    auto* palette = *reinterpret_cast<BYTE* const*>(steamImage + nativeUi.captionColorTableRva);
    if (palette) {
        using Convert = WORD (__stdcall*)(int, int, int);
        const auto convert = reinterpret_cast<Convert>(steamImage + nativeUi.rgbColorRva);
        const auto* mask = reinterpret_cast<const int*>(palette + scaleProfile.popup.tintMaskOffset);
        tintMask = convert(mask[0], mask[1], mask[2]);
    }
    const bool enlarged = compositor.Finish(surface, geometry, layout, tintMask, overlaps ? &covered : nullptr);
    if (replaceCaptions) {
        const int format = *reinterpret_cast<const int*>(steamImage + nativeMap.pixelFormatRva);
        SmoothRecordedText(surface, *captions, enlarged && (format == 0 || format == 1) ? 6 - format : 0, &placement);
    }
    popupLabels.Paint(surface, enlarged);
    if (contextCaption && replayCaptions) contextLabels.Paint(surface, enlarged);
    if (enlarged) compositor.RestoreFrontWindows(surface, geometry);
    return enlarged ? layout.visible : layout.native;
}

DWORD popupClipResume = 0;
DWORD freePopupSpans = 0;

void __declspec(naked) CommitPopupClipSpans() {
    __asm {
        cmp byte ptr [preservePopupClip], 0
        jne discardReplacement
        push dword ptr [esi + 4]
        call dword ptr [freePopupSpans]
        add esp, 4
        mov dword ptr [esi], ebx
        mov dword ptr [esi + 4], edi
        jmp nextRow
    discardReplacement:
        // The scaled compositor clips at the visible bounds. Keep the existing
        // scanline spans when the native window was drawn only for capture.
        push edi
        call dword ptr [freePopupSpans]
        add esp, 4
    nextRow:
        mov ecx, dword ptr [ebp - 0x1C]
        mov edx, 8
        mov ebx, dword ptr [ebp - 0x2C]
        inc ebx
        jmp dword ptr [popupClipResume]
    }
}

int __fastcall DrawRegisteredWindows(BYTE* manager, void*, int pass) {
    // The native renderer draws the front window first and clips the ones below it.
    static std::vector<RECT> covered;
    static std::vector<BYTE*> drawnPopups;
    covered.clear();
    drawnPopups.clear();
    drawingRegisteredWindows = true;
    auto* entry = Field<BYTE*>(manager, scaleProfile.popupListOffset);
    while (entry) {
        auto* window = Field<BYTE*>(entry, 0);
        entry = Field<BYTE*>(entry, sizeof(void*));
        if (InterfaceScale::ready && InterfaceScale::requested > InterfaceScale::minimum && IsNativePopup(window)) {
            if (std::find(drawnPopups.begin(), drawnPopups.end(), window) != drawnPopups.end()) continue;
            drawnPopups.push_back(window);
        }
        const auto bounds = DrawNativePopup(window, pass, covered);
        if (!IsRectEmpty(&bounds)) covered.push_back(bounds);
    }
    drawingRegisteredWindows = false;
    return 0;
}

POINT PopupGamePoint(POINT physical, const InterfaceScale::PopupLayout& layout) {
    const auto& native = layout.native;
    const POINT local = InterfaceScale::ToLocal(physical, layout.visible, native.right - native.left,
                                              native.bottom - native.top);
    return {native.left + local.x, native.top + local.y};
}

bool __fastcall PopupTooltipWindowHit(int x, void*, int y) {
    popupTooltipSource = {};
    if (PopupAt(PhysicalCursor())) return true;
    using Hit = bool (__fastcall*)(int, void*, int);
    return reinterpret_cast<Hit>(steamImage + scaleProfile.popup.tooltipWindowHitRva)(x, nullptr, y);
}

template<bool summary>
const char* __stdcall PopupTooltip(const POINT* physical) {
    const auto cursor = PhysicalCursor();
    if (auto* window = PopupAt(cursor)) {
        const auto logical = PopupGamePoint(cursor, PopupBounds(window, GameSurface()));
        using LookupWindow = const char* (__thiscall*)(BYTE*, const POINT*);
        // The native list search uses unscaled rectangles, which can select a different window.
        const auto text = Method<LookupWindow>(window, summary ? 0x14 : 0x18)(window, &logical);
        if (text && *text) popupTooltipSource = {window, cursor};
        return text;
    }
    using Lookup = const char* (__stdcall*)(const POINT*);
    const DWORD rva = summary ? scaleProfile.popup.tooltipSummaryRva : scaleProfile.popup.tooltipLookupRva;
    return reinterpret_cast<Lookup>(steamImage + rva)(physical);
}

int __fastcall DispatchPopupInput(BYTE* window, BYTE* event) {
    using Input = int (__thiscall*)(BYTE*, BYTE*);
    const auto input = Method<Input>(window, sizeof(DWORD));
    if (!InterfaceScale::ready || InterfaceScale::requested == InterfaceScale::minimum ||
        !IsNativePopup(window) ||
        Field<DWORD>(event, 0) != steamImageBase + scaleProfile.popup.pointerEventVtableRva) {
        return input(window, event);
    }
    auto* data = Field<BYTE*>(event, scaleProfile.eventDataOffset);
    const WORD kind = Field<WORD>(data, 0);
    if (kind < 0x0C || kind > 0x12) return input(window, event);

    auto& position = Field<POINT>(data, scaleProfile.list.eventPositionOffset);
    const POINT previous = position;
    const auto layout = PopupBounds(window, GameSurface());
    if (EqualRect(&layout.native, &layout.visible)) return input(window, event);

    constexpr WORD startDrag = 0x11;
    constexpr WORD motion = 0x12;
    const bool captured = PopupDragActive();
    const bool moving = captured && draggedPopup == window;
    const bool contextMenu = IsContextMenu(window);
    position = (captured ? moving : PopupAt(previous) == window) ?
        PopupGamePoint(previous, layout) : POINT{-1, -1};
    auto& cursor = *reinterpret_cast<POINT*>(steamImageBase + cursorRva);
    const POINT savedCursor = cursor;
    // Buttons read the event point. The base floating window reads the global
    // cursor and subtracts the native grab point to move the window.
    cursor = moving && kind == motion ? InterfaceScale::PopupDragPoint(previous, popupGrabOffset, layout) : position;
    const int result = input(window, event);
    cursor = savedCursor;
    position = previous;
    if (kind == startDrag && result == 2 && !contextMenu && Field<BYTE>(window, scaleProfile.popup.draggingOffset)) {
        draggedPopup = window;
        popupGrabOffset = {previous.x - layout.visible.left, previous.y - layout.visible.top};
    }
    return result;
}

DWORD popupInputResume = 0;

void __declspec(naked) NativePopupInput() {
    __asm {
        mov ecx, edi
        mov edx, [ebp + 8]
        mov esi, [esi + 4]
        call DispatchPopupInput
        jmp dword ptr [popupInputResume]
    }
}

bool __fastcall ScrollNativeList(BYTE* list, const BYTE* event) {
    const auto& scroll = scaleProfile.list;
    const POINT point = InterfaceScale::Read<POINT>(event, scroll.eventPositionOffset);
    const long x = Field<int>(list, scroll.leftOffset);
    const long y = Field<int>(list, scroll.topOffset);
    const RECT rows{x, y, x + Field<int>(list, scroll.widthOffset), y + Field<int>(list, scroll.heightOffset)};
    using Scroll = bool (__thiscall*)(BYTE*);
    if (!Inside(rows, point)) {
        auto* track = Field<BYTE*>(list, scroll.trackOffset);
        if (!track) return false;
        const long left = Field<int>(track, scroll.trackLeftOffset);
        const long top = Field<int>(track, scroll.trackTopOffset);
        // Match the native track-click area in the list box.
        const RECT bounds{left - 1, top, left + 12, top + Field<int>(track, scroll.trackHeightOffset)};
        if (!Inside(bounds, point) ||
            !reinterpret_cast<Scroll>(steamImage + scroll.canScrollRva)(list)) return false;
    }
    const int detents = InterfaceScale::Read<int>(event, scroll.eventDetentsOffset);
    const auto step = reinterpret_cast<Scroll>(steamImage + (detents < 0 ? scroll.scrollUpRva : scroll.scrollDownRva));
    for (int remaining = detents < 0 ? -detents : detents; remaining > 0; --remaining) {
        if (!step(list)) break;
    }
    return true;
}

DWORD listWheelHandled = 0;
DWORD listWheelMissed = 0;

void __declspec(naked) NativeListWheel() {
    __asm {
        mov ecx, esi
        mov edx, [ebx + popupEventDataOffset]
        call ScrollNativeList
        test al, al
        jnz handled
        jmp dword ptr [listWheelMissed]
    handled:
        jmp dword ptr [listWheelHandled]
    }
}

DWORD statusBarResume = 0;
DWORD statusBarFontManager = 0;

void __declspec(naked) StatusBarDraw() {
    __asm {
        pushfd
        pushad
        call ScaleStatusBar
        popad
        popfd
        mov esi, dword ptr [statusBarFontManager]
        mov esi, dword ptr [esi]
        jmp dword ptr [statusBarResume]
    }
}

void __fastcall DrawPauseNotice(BYTE* typeface, void*, const char* text, int x, int y, BYTE* surface,
                                unsigned color, int flags) {
    constexpr int height = InterfaceScale::toolbarHeight;
    const int extra = (std::max)(0L, InterfaceScale::toolbar.bounds.bottom - height);
    if (InterfaceScale::toolbar.percent > InterfaceScale::minimum) {
        const int fontHeight = Field<int>(typeface, scaleProfile.fontHeightOffset);
        const int limit = fontHeight * InterfaceScale::toolbar.percent / 100;
        for (auto& candidate : interfaceFonts) {
            if (candidate.height > limit || candidate.height <= fontHeight || !CachedInterfaceFont(candidate)) continue;
            typeface = candidate.face;
            break;
        }
    }
    using FontDraw = void (__thiscall*)(BYTE*, const char*, int, int, BYTE*, unsigned, int);
    reinterpret_cast<FontDraw>(steamImage + scaleProfile.centeredTextRva)(typeface, text, x, y + extra, surface, color, flags);
}

POINT TooltipOffsetBesidePopups(POINT mouse, const RECT& source, POINT offset, const BYTE* target) {
    if (PopupAt(mouse)) return offset;
    const auto& geometry = nativeMap.surface;
    const int width = source.right - source.left;
    const int height = source.bottom - source.top;
    const int screenWidth = InterfaceScale::Read<int>(target, geometry.widthOffset);
    const int screenHeight = InterfaceScale::Read<int>(target, geometry.heightOffset);
    const auto place = [&](POINT origin) {
        return InterfaceScale::PlaceTooltip(origin, width, height, screenWidth, screenHeight, InterfaceScale::requested);
    };
    const auto collision = [&](const RECT& bounds) {
        for (auto* entry = FirstPopupEntry(); entry; entry = Field<BYTE*>(entry, profile.dialogs.nextOffset)) {
            const auto* popup = Field<BYTE*>(entry, profile.dialogs.windowOffset);
            if (!IsNativePopup(popup)) continue;
            const auto box = PopupBounds(popup, target).visible;
            RECT overlap{};
            if (IntersectRect(&overlap, &bounds, &box)) return box;
        }
        return RECT{};
    };
    const auto preferred = place({source.left + offset.x, source.top + offset.y});
    const auto popup = collision(preferred);
    if (IsRectEmpty(&popup)) return offset;
    const int scaledWidth = preferred.right - preferred.left;
    const int scaledHeight = preferred.bottom - preferred.top;
    constexpr int gap = InterfaceScale::tooltipMargin;
    const POINT options[]{{popup.left - scaledWidth - gap, preferred.top}, {popup.right + gap, preferred.top},
                           {preferred.left, popup.top - scaledHeight - gap}, {preferred.left, popup.bottom + gap}};
    long nearest = LONG_MAX;
    for (const auto& option : options) {
        const auto candidate = place(option);
        const auto blocked = collision(candidate);
        if (!IsRectEmpty(&blocked)) continue;
        const long distance = std::abs(candidate.left - preferred.left) + std::abs(candidate.top - preferred.top);
        if (distance < nearest) {
            nearest = distance;
            offset = {candidate.left - source.left, candidate.top - source.top};
        }
    }
    return offset;
}

void __fastcall BeginNativeTooltip(BYTE* background, void*, int x, int y, BYTE* target) {
    const auto& layout = nativeMap.surface;
    if (InterfaceScale::tooltipReady && background && target) {
        const auto actual = PhysicalCursor();
        const auto logical = *reinterpret_cast<const POINT*>(steamImage + cursorRva);
        const RECT box{x, y, x + Field<int>(background, layout.widthOffset),
                      y + Field<int>(background, layout.heightOffset)};
        const POINT offset{actual.x - logical.x, actual.y - logical.y};
        InterfaceScale::tooltipComposite.Begin(target, layout, box,
            target == GameSurface() ? TooltipOffsetBesidePopups(actual, box, offset, target) : offset,
            InterfaceScale::requested);
    }
    using Blit = void (__thiscall*)(BYTE*, int, int, BYTE*);
    reinterpret_cast<Blit>(steamImage + profile.tooltip.blitRva)(background, x, y, target);
    InterfaceScale::tooltipComposite.CaptureCaption(layout);
    tooltipLabels.Reset();
    RECT source{}, destination{};
    if (InterfaceScale::tooltipComposite.TextPlacement(source, destination)) {
        tooltipLabels.Add(target, source, destination, {}, NativeTextStyle::Tooltip);
    }
    nativeLabels = &tooltipLabels;
}

void __cdecl FinishNativeTooltip() {
    nativeLabels = nullptr;
    const bool enlarged = InterfaceScale::tooltipComposite.Finish(nativeMap.surface,
        *reinterpret_cast<const int*>(steamImage + nativeMap.pixelFormatRva));
    tooltipLabels.Paint(GameSurface(), enlarged);
}

DWORD tooltipTextResume = 0;

void __declspec(naked) NativeTooltipText() {
    __asm {
        mov eax, [ecx]
        call dword ptr [eax + 0Ch]
        pushfd
        pushad
        call FinishNativeTooltip
        popad
        popfd
        jmp dword ptr [tooltipTextResume]
    }
}
