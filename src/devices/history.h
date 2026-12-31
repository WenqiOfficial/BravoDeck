#pragma once
#include "recovery.h"
#include <array>
#include <algorithm>

namespace deck {
// Only fixed-width fields go into the per-user record. No names, paths or IDs.
struct RecoveryEvent {
    FILETIME time{};
    RecoveryMode mode{};
    DWORD code{};
};
static_assert(sizeof(RecoveryEvent) == 16);
struct RecoveryHistory {
    std::array<RecoveryEvent, 5> events{};
    void prepend(RecoveryEvent event) {
        std::move_backward(events.begin(), events.end() - 1, events.end());
        events.front() = event;
    }
};
bool readHistory(RecoveryHistory& history);
bool recordRecovery(RecoveryMode mode, DWORD code);
bool clearHistory();
constexpr int skippedRecovery = 0x20000001;
constexpr int historyWriteFailed = 0x20000002;
constexpr int recoveryAndHistoryFailed = 0x20000003;
constexpr int unverifiedAndHistoryFailed = 0x20000006;
} // namespace deck
