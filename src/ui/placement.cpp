#include "panel.h"

namespace deck {
namespace {
constexpr wchar_t layoutKey[] = L"PanelLayoutV1";
struct MonitorSearch {
    PCWSTR name;
    HMONITOR result{};
};

BOOL CALLBACK findDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    auto& search = *reinterpret_cast<MonitorSearch*>(data);
    if (_wcsicmp(search.name, workArea(monitor).szDevice))
        return TRUE;
    search.result = monitor;
    return FALSE;
}
} // namespace

MONITORINFOEXW workArea(HMONITOR monitor) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &info.rcWork, 0);
    return info;
}

RECT targetWorkArea(PCWSTR display) {
    MonitorSearch search{display};
    if (*display)
        EnumDisplayMonitors(nullptr, nullptr, findDisplay, reinterpret_cast<LPARAM>(&search));
    return workArea(search.result ? search.result : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)).rcWork;
}

void Panel::loadPosition(UINT request) {
    DWORD bytes = sizeof(placement);
    if (RegGetValueW(HKEY_CURRENT_USER, settings, layoutKey, RRF_RT_REG_BINARY, nullptr,
                     &placement, &bytes) != ERROR_SUCCESS || bytes != sizeof(placement) || !placement.valid())
        placement = {};
    if (request == showMini || request == showFull || request == showSetup)
        placement.mini = request == showMini;
}

void Panel::restorePosition() {
    const auto work = targetWorkArea(placement.display);
    dpi = placement.fitDpi(work, GetDpiForWindow(window));
    const auto r = placement.bounds(work, dpi);
    const bool top = placement.mini && placement.pinned;
    SetWindowPos(window, top ? HWND_TOPMOST : HWND_NOTOPMOST, r.left, r.top,
                 r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
    paintCache.clear();
    InvalidateRect(window, nullptr, FALSE);
}

void Panel::savePosition() {
    if (RegSetKeyValueW(HKEY_CURRENT_USER, settings, layoutKey, REG_BINARY,
                        &placement, sizeof(placement)) != ERROR_SUCCESS)
        notify(L"无法保存窗口布局", true);
}

void Panel::finishMove() {
    movingWindow = false;
    RECT r{};
    GetWindowRect(window, &r);
    const auto monitor = workArea(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST));
    wcscpy_s(placement.display, monitor.szDevice);
    placement.remember(monitor.rcWork, r);
    restorePosition();
    savePosition();
}
} // namespace deck
