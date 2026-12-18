GraphicsPatchList StatusBarPatches() {
    static const GraphicsPatch statusBarPatches[] = {
        BindGraphicsPatch(scaleProfile.topTextStart, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativeTopTextStart)),
        BindGraphicsPatch(scaleProfile.statusBarDraw, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(StatusBarDraw)),
        BindGraphicsPatch(scaleProfile.pauseNoticeDraw[0], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(DrawPauseNotice)),
        BindGraphicsPatch(scaleProfile.pauseNoticeDraw[1], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(DrawPauseNotice)),
        BindGraphicsPatch(scaleProfile.pauseNoticeDraw[2], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(DrawPauseNotice)),
    };
    return {statusBarPatches, _countof(statusBarPatches)};
}

GraphicsPatchList TooltipScalePatches() {
    static const GraphicsPatch tooltipScalePatches[] = {
        BindGraphicsPatch(scaleProfile.tooltipBackground, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(BeginNativeTooltip)),
        BindGraphicsPatch(scaleProfile.tooltipText, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativeTooltipText)),
    };
    return {tooltipScalePatches, _countof(tooltipScalePatches)};
}

GraphicsPatchList InterfaceOverlayPatches() {
    static const GraphicsPatch interfaceOverlayPatches[] = {
        BindGraphicsPatch(profile.hooks.mapTooltip, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(OverlayTooltipHook)),
        BindGraphicsPatch(profile.hooks.draw, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(DrawNotifications)),
    };
    return {interfaceOverlayPatches, _countof(interfaceOverlayPatches)};
}

GraphicsPatchList InterfaceScalePatches() {
    static const GraphicsPatch interfaceScalePatches[] = {
        BindGraphicsPatch(scaleProfile.extraText.buttonCompose, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(CacheButtonCaption)),
        BindGraphicsPatch(scaleProfile.extraText.releaseBitmap, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(ReleaseCachedBitmap)),
        BindGraphicsPatch(scaleProfile.extraText.drawImage, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(DrawScaledImageText)),
        BindGraphicsPatch(scaleProfile.extraText.mainPrompt, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheMainText)),
        BindGraphicsPatch(scaleProfile.extraText.briefingRefresh, steamImageBase, PatchEncoding::Call,
                     reinterpret_cast<ULONG_PTR>(CacheDialogText<briefingText, &ExtraTextProfile::briefingRefreshRva>)),
        BindGraphicsPatch(scaleProfile.extraText.surrenderRefresh, steamImageBase, PatchEncoding::Call,
                     reinterpret_cast<ULONG_PTR>(CacheDialogText<surrenderText, &ExtraTextProfile::surrenderRefreshRva>)),
        BindGraphicsPatch(scaleProfile.extraText.diplomacyHeader, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheDiplomacyHeader)),
        BindGraphicsPatch(scaleProfile.extraText.missionaryPromptLayout, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheMissionaryPrompt)),
        BindGraphicsPatch(scaleProfile.extraText.missionaryPromptDraw, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(MissionaryPromptDraw)),
        BindGraphicsPatch(scaleProfile.extraText.religionRefresh, steamImageBase, PatchEncoding::Pointer,
                     reinterpret_cast<ULONG_PTR>(CacheSidebarText<religionText, &ExtraTextProfile::religionRefreshRva>)),
        BindGraphicsPatch(scaleProfile.extraText.policyLabels[0], steamImageBase, PatchEncoding::Call,
                     reinterpret_cast<ULONG_PTR>(CachePolicyLabel<0>)),
        BindGraphicsPatch(scaleProfile.extraText.policyLabels[1], steamImageBase, PatchEncoding::Call,
                     reinterpret_cast<ULONG_PTR>(CachePolicyLabel<1>)),
        BindGraphicsPatch(scaleProfile.extraText.landRefresh, steamImageBase, PatchEncoding::Pointer,
                     reinterpret_cast<ULONG_PTR>(CacheSidebarText<landText, &ExtraTextProfile::landRefreshRva>)),
        BindGraphicsPatch(scaleProfile.extraText.navalRefresh, steamImageBase, PatchEncoding::Pointer,
                     reinterpret_cast<ULONG_PTR>(CacheSidebarText<navalText, &ExtraTextProfile::navalRefreshRva>)),
        BindGraphicsPatch(scaleProfile.extraText.countryRefresh, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(CacheCountryText)),
        BindGraphicsPatch(scaleProfile.fontDraw, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativeTextDraw)),
        BindGraphicsPatch(scaleProfile.sidebarText.provinceRefresh, steamImageBase, PatchEncoding::Pointer, reinterpret_cast<ULONG_PTR>(CacheProvinceText)),
        BindGraphicsPatch(scaleProfile.sidebarText.tradeRefresh[0], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheTradeText)),
        BindGraphicsPatch(scaleProfile.sidebarText.tradeRefresh[1], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheTradeText)),
        BindGraphicsPatch(scaleProfile.sidebarText.tradeRefresh[2], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheTradeText)),
        BindGraphicsPatch(scaleProfile.sidebarText.settlerInit, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheSettlerText)),
        BindGraphicsPatch(scaleProfile.sidebarText.settlerPromptDraw, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(SettlerPromptDraw)),
        BindGraphicsPatch(scaleProfile.budgetLabels[0], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheBudgetLabel<0>)),
        BindGraphicsPatch(scaleProfile.budgetLabels[1], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheBudgetLabel<1>)),
        BindGraphicsPatch(scaleProfile.budgetLabels[2], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheBudgetLabel<2>)),
        BindGraphicsPatch(scaleProfile.budgetLabels[3], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheBudgetLabel<3>)),
        BindGraphicsPatch(scaleProfile.budgetLabels[4], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheBudgetLabel<4>)),
        BindGraphicsPatch(scaleProfile.budgetLabels[5], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(CacheBudgetLabel<5>)),
        BindGraphicsPatch(scaleProfile.notifierFramePosition, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NotifierFramePosition)),
        BindGraphicsPatch(scaleProfile.notifierIconPosition, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NotifierIconPosition)),
        BindGraphicsPatch(scaleProfile.mouseMovePoint, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativeMouseMovePoint)),
        BindGraphicsPatch(scaleProfile.cursorPoint, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativeCursorPoint)),
        BindGraphicsPatch(scaleProfile.list.wheel, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativeListWheel)),
        BindGraphicsPatch(scaleProfile.sidebarDraw, steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(DrawSidebarPass)),
        BindGraphicsPatch(scaleProfile.diplomacy.background, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(ForeignDiplomacyBackground)),
        BindGraphicsPatch(scaleProfile.popup.draw, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(DrawRegisteredWindows)),
        BindGraphicsPatch(scaleProfile.popup.input, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(NativePopupInput)),
        BindGraphicsPatch(scaleProfile.popup.commitClipSpans, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(CommitPopupClipSpans)),
        BindGraphicsPatch(scaleProfile.popup.composeReport, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(CacheReportCaptions)),
        BindGraphicsPatch(scaleProfile.popup.drawContextContents, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(DrawContextContents)),
        BindGraphicsPatch(scaleProfile.popup.drawDiplomaticMessage, steamImageBase, PatchEncoding::Jump, reinterpret_cast<ULONG_PTR>(DrawDiplomaticMessage)),
        BindGraphicsPatch(scaleProfile.popup.tooltip[0], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(PopupTooltip<false>)),
        BindGraphicsPatch(scaleProfile.popup.tooltip[1], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(PopupTooltip<false>)),
        BindGraphicsPatch(scaleProfile.popup.tooltipSummary[0], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(PopupTooltip<true>)),
        BindGraphicsPatch(scaleProfile.popup.tooltipSummary[1], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(PopupTooltip<true>)),
        BindGraphicsPatch(scaleProfile.popup.tooltipWindowHit[0], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(PopupTooltipWindowHit)),
        BindGraphicsPatch(scaleProfile.popup.tooltipWindowHit[1], steamImageBase, PatchEncoding::Call, reinterpret_cast<ULONG_PTR>(PopupTooltipWindowHit)),
        BindGraphicsPatch(scaleProfile.optionsDraw, steamImageBase, PatchEncoding::Pointer, reinterpret_cast<ULONG_PTR>(DrawScaleOptions)),
        BindGraphicsPatch(scaleProfile.optionsDestroy, steamImageBase, PatchEncoding::Pointer, reinterpret_cast<ULONG_PTR>(CloseScaleOptions)),
    };
    return {interfaceScalePatches, _countof(interfaceScalePatches)};
}
