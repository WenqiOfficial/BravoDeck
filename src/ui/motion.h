#pragma once
#include <windows.h>

namespace deck {
// Use the same monotonic clock as WM_TIMER callers. A missing start time
// means the control is already at its final state.
struct PanelMotion {
    static constexpr DWORD hoverMs = 96, pageMs = 144, dialMs = 136;
    ULONGLONG hover{}, page{}, dial{};
    float from{}, to{};

    static double progress(ULONGLONG start, ULONGLONG now, DWORD duration) {
        if (!start || now - start >= duration)
            return 1.;
        const double left = 1. - double(now - start) / duration;
        return 1. - left * left * left;
    }

    double highlight(ULONGLONG now) const {
        return .30 + .70 * progress(hover, now, hoverMs);
    }
    int offset(ULONGLONG now) const {
        return int(6. * (1. - progress(page, now, pageMs)) + .5);
    }
    void track(ULONGLONG now, float visible, float target) {
        if (visible == target)
            dial = 0;
        else if (!dial || to != target) {
            from = visible;
            to = target;
            dial = now;
        }
    }
    float position(ULONGLONG now) const {
        return float(from + (to - from) * progress(dial, now, dialMs));
    }
    bool active() const { return hover || page || dial; }
    void expire(ULONGLONG now) {
        if (now - hover >= hoverMs) hover = 0;
        if (now - page >= pageMs) page = 0;
        if (now - dial >= dialMs) dial = 0;
    }
};
} // namespace deck
