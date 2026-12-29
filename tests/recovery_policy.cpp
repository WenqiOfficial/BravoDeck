#include "devices/recovery_policy.h"
#include <cstdio>

int main() {
    using namespace deck;
    using enum OutputState;
    Device ok{L"USB\\A"};
    ok.started = ok.statusKnown = true;
    auto stopped = ok, error = ok, disabled = ok, hardwareDisabled = ok;
    stopped.started = false;
    error.problem = CM_PROB_FAILED_START;
    disabled.problem = CM_PROB_DISABLED;
    hardwareDisabled.problem = CM_PROB_HARDWARE_DISABLED;
    struct Case {
        const char* name;
        Device device;
        OutputState output;
        int asio;
        bool idle, restart, ready;
    };
    const Case cases[]{
        {"healthy", ok, active, 0, true, false, true},
        {"offline", {}, missing, 0, true, false, false},
        {"unknown node", Device{ok.id}, active, 0, true, false, false},
        {"disabled", disabled, missing, 0, true, false, false},
        {"hardware disabled", hardwareDisabled, missing, 0, true, false, false},
        {"output disabled", error, inactive, 0, true, false, false},
        {"unreadable endpoint", stopped, unknown, 0, true, false, false},
        {"active output but PnP stopped", stopped, active, 0, true, true, false},
        {"active output but PnP error", error, active, 0, true, true, false},
        {"missing output", ok, missing, 0, true, true, false},
        {"recording or unknown sessions", ok, missing, 0, false, false, false},
        {"playing", error, active, 0, false, false, false},
        {"unknown ASIO", ok, missing, -1, true, false, false},
        {"ASIO loaded", ok, missing, 1, true, false, false},
        {"ASIO playing", error, active, 4, true, false, false},
    };
    for (const auto& c : cases) {
        int calls = 0;
        auto idle = [&](const wstring& id) { ++calls; return id == ok.id && c.idle; };
        if (outputReady(c.device, c.output) != c.ready ||
            shouldAutoRestart(c.device, c.output, c.asio, idle) != c.restart ||
            calls != int(c.restart || !c.idle)) {
            std::fprintf(stderr, "Unexpected recovery decision: %s\n", c.name);
            return 1;
        }
    }
}
