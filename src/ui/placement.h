#pragma once
#include <windows.h>
#include <algorithm>

namespace deck {
MONITORINFOEXW workArea(HMONITOR monitor);
RECT targetWorkArea(PCWSTR display);
constexpr int width = 576, height = 542;
constexpr int miniWidth = 414, miniHeight = 264;

// Store fractions of the available travel, not pixels. An edge stays an edge
// when the monitor scale, taskbar or the size of the panel changes.
struct Placement {
    static constexpr int range = 10000;
    int x{range / 2}, y{range / 2};
    DWORD mini{}, pinned{};
    wchar_t display[CCHDEVICENAME]{};

    bool valid() const {
        return x >= 0 && x <= range && y >= 0 && y <= range &&
               mini <= 1 && pinned <= 1 && !display[CCHDEVICENAME - 1];
    }
    int w() const { return mini ? miniWidth : width; }
    int h() const { return mini ? miniHeight : height; }

    UINT fitDpi(RECT work, UINT requested) const {
        return UINT(std::max(1L, std::min({LONG(requested), (work.right - work.left) * 96 / w(),
                                           (work.bottom - work.top) * 96 / h()})));
    }
    RECT bounds(RECT work, UINT dpi) const {
        const int cx = MulDiv(w(), dpi, 96), cy = MulDiv(h(), dpi, 96);
        const int left = work.left + MulDiv(x, std::max(0L, work.right - work.left - cx), range);
        const int top = work.top + MulDiv(y, std::max(0L, work.bottom - work.top - cy), range);
        return {left, top, left + cx, top + cy};
    }
    void remember(RECT work, RECT window) {
        const int dx = work.right - work.left - (window.right - window.left);
        const int dy = work.bottom - work.top - (window.bottom - window.top);
        if (dx > 0)
            x = MulDiv(std::clamp<int>(window.left - work.left, 0, dx), range, dx);
        if (dy > 0)
            y = MulDiv(std::clamp<int>(window.top - work.top, 0, dy), range, dy);
    }
};

inline void snapToWorkArea(RECT& r, RECT work, UINT dpi) {
    const auto gap = MulDiv(10, dpi, 96);
    auto delta = [gap](int start, int end) {
        if (start >= -gap && start <= gap)
            return start;
        return end >= -gap && end <= gap ? end : 0;
    };
    OffsetRect(&r, delta(work.left - r.left, work.right - r.right),
               delta(work.top - r.top, work.bottom - r.bottom));
}
} // namespace deck
