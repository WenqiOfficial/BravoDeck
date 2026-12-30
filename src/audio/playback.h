#pragma once
#include "endpoint.h"
#include <optional>

namespace deck {
// A running render session is precisely when a stuck engine can look healthy.
// Capture, unknown ownership and an ASIO host are reasons not to open a stream.
inline bool canCheckPlayback(const OutputCheck& out, int asioState) {
    const auto& sessions = out.sessions;
    return out.state == OutputState::active && !out.endpointId.empty() && asioState == 0 &&
           (sessions.playback == Activity::idle || sessions.playback == Activity::playing) &&
           (sessions.recording == Activity::absent || sessions.recording == Activity::idle);
}

// Only a completely unconsumed buffer AND stationary clocks support a stall.
// Inconsistent readings, slow startup and a single late snapshot are inconclusive.
class PlaybackWindow {
    UINT32 frames;
    unsigned samples{};
    bool untouched{true}, deviceMoved{};
    std::optional<UINT64> firstDevice;

  public:
    static constexpr ULONGLONG durationMs = 1000;
    explicit PlaybackWindow(UINT32 capacity) : frames(capacity) {}
    PlaybackState sample(ULONGLONG elapsed, UINT32 queued, UINT64 stream, std::optional<UINT64> device) {
        if (!frames || queued > frames || elapsed > durationMs + 500)
            return PlaybackState::unknown;
        if (!samples)
            firstDevice = device;
        if (device.has_value() != firstDevice.has_value() || (device && *device < *firstDevice))
            return PlaybackState::unknown;
        ++samples;
        if (device && *device > *firstDevice)
            deviceMoved = true;
        if (queued != frames || stream != 0 || deviceMoved)
            untouched = false;
        if (queued < frames && stream && (!device || deviceMoved))
            return PlaybackState::advancing;
        if (elapsed < durationMs)
            return PlaybackState::unchecked;
        return untouched && device && samples >= 8 ? PlaybackState::stalled : PlaybackState::unknown;
    }
};

PlaybackProgress checkPlayback(IMMDevice* endpoint);
} // namespace deck
