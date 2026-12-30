#pragma once
#include "app/platform.h"
#include "chime.h"
#include <atomic>

namespace deck {
enum class Side { left, right, stereo };
constexpr unsigned noteChannel(const chime::Note& note, Side side) {
    return side == Side::stereo ? unsigned(note.channel == 2) : unsigned(side == Side::right);
}

// The worker owns all WASAPI interfaces. The UI reads consumed time, not queued audio.
struct Audition {
    Side side;
    std::atomic<bool> stop{}, done{};
    std::atomic<unsigned> elapsedMs{};
    HRESULT result{E_PENDING};
    explicit Audition(Side channel) : side(channel) {}
};
constexpr UINT auditionFinished = WM_APP + 15;
constexpr unsigned auditionMs(Side side) {
    return chime::stepMs * (side == Side::stereo ? chime::steps : chime::soloSteps);
}
constexpr unsigned toneFrames(unsigned rate, Side side) {
    return unsigned(std::uint64_t(rate) * auditionMs(side) / 1000);
}
void toneSamples(float* stereo, unsigned start, unsigned count, unsigned rate, Side side);
HRESULT playTest(const wstring& deviceId, const wstring& endpointId, Audition& test);
} // namespace deck
