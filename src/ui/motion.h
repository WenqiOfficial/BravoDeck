#pragma once
#include <windows.h>

namespace deck {
// Use the same monotonic clock as WM_TIMER callers. A missing start time
// means the control is already at its final state.
struct PanelMotion {
    static constexpr DWORD hoverMs = 96, pageMs = 144, backMs = 128, innerMs = 112, dialMs = 136;
    ULONGLONG hover{}, page{}, dial{}, toggle{};
    double toggleFrom{};
    bool returning{}, inner{};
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
    DWORD duration() const { return inner ? innerMs : returning ? backMs : pageMs; }
    void begin(ULONGLONG now, bool back, bool local) {
        page = now;
        returning = back;
        inner = local;
    }
    double phase(ULONGLONG now) const { return progress(page, now, duration()); }
    static constexpr double handoff = .35;
    double incoming(ULONGLONG now) const {
        const auto t = phase(now);
        return t <= handoff ? 0. : (t - handoff) / (1. - handoff);
    }
    int offset(ULONGLONG now) const {
        if (inner)
            return 0;
        const int pixels = int(6. * (1. - incoming(now)) + .5);
        return returning ? -pixels : pixels;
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
    double switchPosition(ULONGLONG now, bool enabled) const {
        return toggleFrom + (double(enabled) - toggleFrom) * progress(toggle, now, innerMs);
    }
    bool active() const { return hover || page || dial || toggle; }
    void expire(ULONGLONG now) {
        if (now - hover >= hoverMs) hover = 0;
        if (now - page >= duration()) page = 0;
        if (now - dial >= dialMs) dial = 0;
        if (now - toggle >= innerMs) toggle = 0;
    }
};
} // namespace deck
