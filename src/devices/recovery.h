#pragma once
#include "app/platform.h"
#include "identity.h"

namespace deck {
struct Device {
    wstring id, name, version;
    ULONG problem{};
    bool started{};
    bool bravoDriver{};
    bool statusKnown{};
    bool ready() const { return !id.empty() && statusKnown && started && !problem; }
    bool isSk02() const;
};
std::vector<Device> devices();

// Only a first-time selection can use the sole attached device as a default.
inline Device selectDevice(const std::vector<Device>& available, const wstring& wanted) {
    if (wanted.empty())
        return available.size() == 1 ? available.front() : Device{};
    for (const auto& device : available)
        if (sameDevice(device.id, wanted))
            return device;
    return {};
}

enum class RecoveryMode : DWORD { restart, cycle, automatic };
constexpr int playbackStalled = 0x20000004;
constexpr int playbackUnverified = 0x20000005;
int recover(const wstring& id, RecoveryMode mode);
int checkAfterResume();
} // namespace deck
