#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace deck {
// The endpoint reports the previous device period's peak, not a stream of PCM.
// Keep attack instantaneous and derive both falls from their last crest.
class PeakMeter {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr int segments = 45;
    static_assert(segments > 0 && segments < 64);
    static constexpr unsigned activeMs = 15, tailMs = 30, idleMs = 125;

private:
    static constexpr double rangeDb = 60.;
    struct Crest {
        double height{}; // dB above the display floor
        Clock::time_point fallFrom{};

        double follow(double input, Clock::time_point now, double dbPerSecond, int holdMs) {
            const double elapsed = std::chrono::duration<double>(now - fallFrom).count();
            const double falling = height - dbPerSecond * std::max(0., elapsed);
            if (input < falling)
                return falling;
            height = input;
            fallFrom = now + std::chrono::milliseconds(holdMs);
            return input;
        }
    };
    struct Channel {
        Crest bar, peak;
        std::uint64_t leds{};
    } channels[2]{};
    unsigned period = idleMs;

    static double height(float sample) {
        if (!std::isfinite(sample) || sample <= .001f)
            return 0.;
        return sample >= 1.f ? rangeDb : rangeDb + 20.f * std::log10(sample);
    }
    static int count(double db) {
        return int(std::ceil(db * segments / rangeDb));
    }

public:
    unsigned interval() const { return period; }
    std::uint64_t lights(int channel) const { return channels[channel].leds; }

    // Redraw only when an actual LED changes, including the separate peak marker.
    bool update(float left, float right, Clock::time_point now) {
        const float samples[]{left, right};
        bool changed = false;
        period = idleMs;
        for (int i = 0; i < 2; ++i) {
            auto& ch = channels[i];
            const double db = height(samples[i]);
            const int bars = count(ch.bar.follow(db, now, 75., 0));
            const int dot = count(ch.peak.follow(db, now, 40., 750));
            const auto leds = ((1ULL << bars) - 1) | (dot ? 1ULL << (dot - 1) : 0);
            changed |= ch.leds != leds;
            ch.leds = leds;
            if (bars)
                period = activeMs;
            else if (dot && period == idleMs)
                period = tailMs;
        }
        return changed;
    }
};
} // namespace deck
