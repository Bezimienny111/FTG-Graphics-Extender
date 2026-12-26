bool ProcessInterfaceScaleInput(HWND window, UINT message, LPARAM lParam) {
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE || message == WM_NCDESTROY) draggedPopup = nullptr;
    if (!InterfaceScale::ready) {
        if (popupHeaderDrag.popup) ReleasePopupHeader();
        return false;
    }
    if (popupHeaderDrag.popup || !ScaleOptionsOpen()) return DragPopupHeader(window, message, lParam);
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE) {
        scalePress = -1;
        return false;
    }
    if (message != WM_MOUSEMOVE && message != WM_LBUTTONDOWN && message != WM_LBUTTONUP &&
        message != WM_LBUTTONDBLCLK) return false;

    const bool wasInside = Inside(graphicsPanel, pointer);
    pointer = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    int hit = -1;
    for (int i = 0; i < OptionButtonCount; ++i) {
        if (Inside(optionButtons[i], pointer)) hit = i;
    }
    if (message == WM_MOUSEMOVE) {
        if (wasInside || Inside(graphicsPanel, pointer) || scalePress >= 0) InvalidateRect(window, nullptr, FALSE);
        return false;
    }
    if (message != WM_LBUTTONUP) {
        // Pair each release with the panel that received the press, including blank space.
        scalePress = hit < 0 && Inside(graphicsPanel, pointer) ? OptionButtonCount : hit;
        if (hit >= 0) InvalidateRect(window, nullptr, FALSE);
        return scalePress >= 0;
    }
    const int pressed = scalePress;
    scalePress = -1;
    if (pressed < 0) return false;
    if (pressed == hit) {
        restartError = nullptr;
        if (hit == RestartGame || hit == RestartCancel || hit == RestartConfirm) {
            if (hit == RestartConfirm && confirmRestart) RequestRestart(window);
            confirmRestart = hit == RestartGame;
            std::fill(std::begin(optionButtons), std::end(optionButtons), RECT{});
        } else if (hit == RendererChoice) {
            scaleSaved = Video::Toggle(InterfaceScale::iniPath);
        } else if (hit == FpsCounter) {
            scaleSaved = Water::ToggleEffect(Video::showFps, L"ShowFPS", InterfaceScale::iniPath);
            if (scaleSaved) Video::frameRate = {};
        } else if (hit == EffectsPage || hit == PreviousPage || hit == NextPage) {
            if (hit == EffectsPage) showingEffects = !showingEffects;
            else effectPage = (effectPage + Water::pageCount + (hit == NextPage ? 1 : -1)) % Water::pageCount;
            std::fill(std::begin(optionButtons), std::end(optionButtons), RECT{});
        } else if (hit == PickPreset) {
            scaleSaved = Water::CyclePreset(InterfaceScale::iniPath);
        } else if (hit >= FirstEffect && hit < OptionButtonCount) {
            auto& effect = Water::effects[hit - FirstEffect];
            scaleSaved = Water::ToggleEffect(effect.enabled, effect.key, InterfaceScale::iniPath,
                Water::style == Water::Player ? L"Graphics" : Water::presetSection);
        } else {
            const int by = hit == UiPlus || hit == BarPlus ? InterfaceScale::step : -InterfaceScale::step;
            scaleSaved = hit == UiMinus || hit == UiPlus ? InterfaceScale::ChangePercent(InterfaceScale::requested, L"UIScale", by) :
                InterfaceScale::ChangePercent(InterfaceScale::toolbarRequested, L"TopBarScale", by);
        }
    }
    InvalidateRect(window, nullptr, FALSE);
    return true;
}
