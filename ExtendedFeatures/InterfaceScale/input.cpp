#include "graphics_hooks.h"
#include "../InterfaceScale/status_bar.h"
#include "../InterfaceScale/notifier_scale.h"
#include <windowsx.h>

namespace {

WNDPROC previousWindowProc = nullptr;

LPARAM SidebarCoordinates(HWND window, UINT message, LPARAM position) {
    if (!InterfaceScale::sidebar.right && !InterfaceScale::toolbar.bounds.bottom &&
        !InterfaceScale::notifiers.bounds.right) return position;
    const bool wheel = message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
    if (!wheel && (message < WM_MOUSEMOVE || message > WM_MBUTTONDBLCLK)) return position;

    POINT point{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
    if (wheel) ScreenToClient(window, &point);
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) {
        InterfaceScale::sidebarDrag = InterfaceScale::Contains(InterfaceScale::sidebar, point) &&
            !InterfaceScaleUsesNativeCoordinates(point);
    }
    point = InterfaceScaleGamePoint(point);
    if (message == WM_LBUTTONUP) InterfaceScale::sidebarDrag = false;
    if (wheel) ClientToScreen(window, &point);
    return MAKELPARAM(point.x, point.y);
}

LRESULT CALLBACK ExtenderWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const auto previous = previousWindowProc;
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE || message == WM_CAPTURECHANGED ||
        message == WM_NCDESTROY) InterfaceScale::sidebarDrag = false;
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous));
        previousWindowProc = nullptr;
    }

    bool handled = ProcessInterfaceScaleInput(window, message, lParam);
    if (handled) {
        if (message == WM_LBUTTONUP) InterfaceScale::sidebarDrag = false;
        return 0;
    }

    lParam = SidebarCoordinates(window, message, lParam);
    const LRESULT result = CallWindowProcA(previous, window, message, wParam, lParam);
    return result;
}

} // namespace

void AttachExtenderInput(HWND window) {
    if (!previousWindowProc) {
        previousWindowProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(
            window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&ExtenderWindowProc)));
    }
}
