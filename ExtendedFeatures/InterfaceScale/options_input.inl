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

    pointer = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    int hit = -1;
    for (int i = 0; i < OptionButtonCount; ++i) {
        if (Inside(optionButtons[i], pointer)) hit = i;
    }
    if (message == WM_MOUSEMOVE) {
        if (hit >= 0 || scalePress >= 0) InvalidateRect(window, nullptr, FALSE);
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
        if (hit == Waves || hit == Clouds) {
            if (Water::activeRenderer) {
                scaleSaved = hit == Waves ? Water::ToggleEffect(Water::wavesEnabled, L"AnimatedWater", InterfaceScale::iniPath) :
                    Water::ToggleEffect(Water::cloudsEnabled, L"MapClouds", InterfaceScale::iniPath);
            }
        } else {
            const int by = hit == UiPlus || hit == BarPlus ? InterfaceScale::step : -InterfaceScale::step;
            scaleSaved = hit == UiMinus || hit == UiPlus ? InterfaceScale::ChangePercent(InterfaceScale::requested, L"UIScale", by) :
                InterfaceScale::ChangePercent(InterfaceScale::toolbarRequested, L"TopBarScale", by);
        }
    }
    InvalidateRect(window, nullptr, FALSE);
    return true;
}
