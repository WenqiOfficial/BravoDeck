#pragma once
#include "app/platform.h"
#include <atomic>

namespace deck {
enum class Side { left, right };

// The worker owns all WASAPI interfaces. Only cancellation and completion cross threads.
struct Audition {
    Side side;
    std::atomic<bool> stop{}, done{};
    HRESULT result{E_PENDING};
    explicit Audition(Side channel) : side(channel) {}
};
constexpr UINT auditionFinished = WM_APP + 15;
constexpr unsigned toneFrames(unsigned rate) { return rate * 7 / 10; }
void toneSamples(float* stereo, unsigned start, unsigned count, unsigned rate, Side side);
HRESULT playTest(const wstring& deviceId, const wstring& endpointId, const Audition& test);
} // namespace deck
