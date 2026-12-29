#pragma once
#include "recovery.h"
#include "audio/endpoint.h"
#include <cfg.h>

namespace deck {
inline bool outputReady(const Device& device, OutputState output) {
    return device.ready() && output == OutputState::active;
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
