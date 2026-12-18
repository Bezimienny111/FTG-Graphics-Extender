bool SidebarVisible(const BYTE* surface) {
    if (!surface || !nativeSession.PlayerCountry(steamImage)) return false;
    const BYTE mode = steamImage[profile.toolbar.notifiersDisabledRva];
    return mode == 0 || (mode == 1 &&
        (InterfaceScale::Read<int>(surface, nativeMap.surface.widthOffset) > 800 ||
         InterfaceScale::Read<int>(surface, nativeMap.surface.heightOffset) > 600));
}

void __fastcall DrawForeignDiplomacyBackground(BYTE* controller, BYTE* background) {
    const auto& diplomacy = scaleProfile.diplomacy;
    pendingDiplomacy = {};
    sidebarLabels.Reset();
    sidebarTitles.Reset();
    auto* surface = GameSurface();
    if (InterfaceScale::ready && SidebarVisible(surface)) {
        const DWORD selected = Field<DWORD>(controller, diplomacy.selectedOffset);
        auto* selectedPanel = Field<BYTE*>(controller, diplomacy.panelsOffset + selected * sizeof(void*));
        const int percent = SidebarScale(surface);
        if (percent > InterfaceScale::minimum) {
            const int nativeTop = InterfaceScale::sidebarNavigationHeight;
            const int height = InterfaceScale::sidebarBottom;
            const int width = profile.toolbar.sidebarWidth;
            const int scaledTop = InterfaceScale::toolbarReady ? nativeTop * percent / 100 : nativeTop;
            const int bottom = InterfaceScale::toolbarReady ? height * percent / 100 :
                nativeTop + (height - nativeTop) * percent / 100;
            const auto& panels = scaleProfile.sidebarText;
            const auto style = selected == panels.financePanel ? NativeTextStyle::FinancialSummary :
                NativeTextStyle::Sidebar;
            sidebarLabels.Add(surface, {0, nativeTop, width, height},
                              {0, scaledTop, width * percent / 100, bottom}, {}, style);
            if (selectedPanel) {
                RecordBitmapLabels(budgetText, selectedPanel, percent, NativeTextStyle::Caption);
                RecordBitmapLabels(mainText, selectedPanel, percent, NativeTextStyle::Sidebar);
                RecordBitmapLabels(landText, selectedPanel, percent, NativeTextStyle::Sidebar);
                RecordBitmapLabels(navalText, selectedPanel, percent, NativeTextStyle::Sidebar);
                RecordBitmapLabels(countryText, selectedPanel, percent, NativeTextStyle::Sidebar);
                RecordBitmapLabels(religionText, selectedPanel, percent, NativeTextStyle::Sidebar);
                RecordBitmapLabels(policiesText, selectedPanel, percent, NativeTextStyle::Sidebar);
                if (selected == panels.provincePanel) {
                    RecordBitmapLabels(provinceText, selectedPanel, percent, NativeTextStyle::Sidebar);
                } else if (selected == panels.tradePanel) {
                    RecordBitmapLabels(tradeText, selectedPanel, percent, NativeTextStyle::Sidebar);
                }
            }
        }
        auto* bitmap = Field<BYTE*>(background, profile.imageBitmapOffset);
        if (percent > InterfaceScale::minimum && selectedPanel && bitmap &&
            Field<DWORD>(selectedPanel, 0) == steamImageBase + diplomacy.vtableRva) {
            const int shift = Field<int>(background, diplomacy.imageShiftOffset);
            const int x = Field<int>(background, diplomacy.imageXOffset);
            const int y = Field<int>(background, diplomacy.imageYOffset);
            const int width = Field<int>(background, diplomacy.imageWidthOffset) >> shift;
            const int height = Field<int>(bitmap, diplomacy.bitmapHeightOffset) >> shift;
            if (x >= profile.toolbar.sidebarWidth && y >= 0 && width > 0 && height > 0) {
                const auto& geometry = nativeMap.surface;
                const int left = profile.toolbar.sidebarWidth * percent / 100;
                const int top = y * percent / 100;
                const int fit = InterfaceScale::Fit(percent, width, height,
                    Field<int>(surface, geometry.widthOffset) - left, Field<int>(surface, geometry.heightOffset) - top);
                const RECT native{x, y, x + width, y + height};
                const RECT visible = InterfaceScale::Bounds(left, top, width, height, fit);
                if (diplomacyComposite.Capture(surface, geometry, native)) {
                    pendingDiplomacy = {native, visible};
                    sidebarLabels.Add(surface, native, visible, {}, NativeTextStyle::ForeignDiplomacy);
                    auto* owner = Field<BYTE*>(selectedPanel, scaleProfile.extraText.diplomacyOwnerOffset);
                    auto* heading = owner ? Field<BYTE*>(owner, scaleProfile.extraText.diplomacyHeadingOffset) : nullptr;
                    if (heading && diplomacyHeadingText.size &&
                        Field<BYTE*>(heading, profile.imageBitmapOffset) == diplomacyHeadingText.bitmap) {
                        auto* backing = diplomacyHeadingText.bitmap;
                        const long headingX = Field<int>(heading, diplomacy.imageXOffset);
                        const long headingY = Field<int>(heading, diplomacy.imageYOffset);
                        const int headingWidth = Field<int>(backing, geometry.widthOffset);
                        const int headingHeight = Field<int>(backing, geometry.heightOffset);
                        const auto scaled = InterfaceScale::Bounds(
                            visible.left + (headingX - native.left) * fit / 100,
                            visible.top + (headingY - native.top) * fit / 100, headingWidth, headingHeight, fit);
                        const TextPlacement placement{backing, {0, 0, headingWidth, headingHeight}, scaled,
                            {headingX, headingY}, NativeTextStyle::ForeignDiplomacy};
                        // The timer can recompose this heading during the sidebar draw. Filter the
                        // final scaled ink after that draw instead of erasing and replaying it.
                        for (size_t i = 0; i < diplomacyHeadingText.size; ++i) {
                            auto& label = diplomacyHeadingText.labels[i];
                            label.visibleFallback = placement.ScaleRect(label.bounds);
                        }
                    }
                }
            }
        }
    }
    nativeLabels = &sidebarLabels;
    Method<void (__thiscall*)(BYTE*, int)>(background, controls.drawMethod)(background, 0);
}

DWORD diplomacyBackgroundResume = 0;
enum : DWORD { diplomacyBackgroundOffset = steamAbi.diplomacy.backgroundOffset };

void __declspec(naked) ForeignDiplomacyBackground() {
    __asm {
        mov ecx, ebx
        mov edx, [ebx + diplomacyBackgroundOffset]
        call DrawForeignDiplomacyBackground
        jmp dword ptr [diplomacyBackgroundResume]
    }
}

void __fastcall DrawSettlerPrompt(BYTE* image, void*) {
    auto* surface = GameSurface();
    if (nativeLabels == &sidebarLabels && surface) {
        const int scale = SidebarScale(surface);
        if (scale > InterfaceScale::minimum) RecordBitmapLabels(settlerText, image, scale, NativeTextStyle::Sidebar);
    }
    Method<void (__thiscall*)(BYTE*, int)>(image, controls.drawMethod)(image, 0);
}

int __fastcall CacheMissionaryPrompt(BYTE* paragraph, void*, int y) {
    missionaryPromptText.Reset();
    auto* image = paragraph + scaleProfile.extraText.paragraphImageOffset;
    const SidebarBitmapCapture capture(missionaryPromptText, image, nullptr);
    using Layout = int (__thiscall*)(BYTE*, int);
    return reinterpret_cast<Layout>(steamImage + scaleProfile.extraText.paragraphLayoutRva)(paragraph, y);
}

int __fastcall DrawMissionaryPrompt(BYTE* image, void*) {
    auto* surface = GameSurface();
    if (nativeLabels == &sidebarLabels && surface) {
        const int scale = SidebarScale(surface);
        if (scale > InterfaceScale::minimum) RecordBitmapLabels(missionaryPromptText, image, scale, NativeTextStyle::Sidebar);
    }
    const auto result = Method<int (__thiscall*)(BYTE*, int)>(image, controls.drawMethod)(image, 0);
    RestoreBitmapLabels(missionaryPromptText);
    return result;
}

DWORD missionaryPromptResume = 0;
enum : DWORD { paragraphImageOffset = steamAbi.extraText.paragraphImageOffset };

void __declspec(naked) MissionaryPromptDraw() {
    __asm {
        lea ecx, [edi + paragraphImageOffset]
        call DrawMissionaryPrompt
        jmp dword ptr [missionaryPromptResume]
    }
}

DWORD settlerPromptResume = 0;
enum : DWORD { settlerHelpImage = steamAbi.sidebarText.helpImageOffset };

void __declspec(naked) SettlerPromptDraw() {
    __asm {
        mov ecx, [ebx + settlerHelpImage]
        call DrawSettlerPrompt
        jmp dword ptr [settlerPromptResume]
    }
}
