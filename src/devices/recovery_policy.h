#pragma once
#include "recovery.h"
#include "audio/endpoint.h"
#include <cfg.h>

namespace deck {
inline bool outputReady(const Device& device, OutputState output) {
    return device.ready() && output == OutputState::active;
}

inline int checkedRecoveryResult(const OutputCheck& output) {
    if (output.state != OutputState::active)
        return ERROR_NOT_READY;
    if (output.progress.state == PlaybackState::advancing)
        return ERROR_SUCCESS;
    return output.progress.state == PlaybackState::stalled ? playbackStalled : playbackUnverified;
}

inline bool sameStalledOutput(const OutputCheck& first, const OutputCheck& second) {
    return !first.endpointId.empty() && first.endpointId == second.endpointId &&
           checkedRecoveryResult(first) == playbackStalled && checkedRecoveryResult(second) == playbackStalled;
}

// Session enumeration can involve several COM calls. Only do it for a genuine fault.
template <typename CheckIdle>
bool shouldAutoRestart(const Device& device, OutputState output, int asioState, CheckIdle idle) {
    if (device.id.empty() || !device.statusKnown || device.problem == CM_PROB_DISABLED ||
        device.problem == CM_PROB_HARDWARE_DISABLED || asioState != 0 ||
        output == OutputState::inactive || output == OutputState::unknown || outputReady(device, output))
        return false;
    return idle(device.id);
}
} // namespace deck
