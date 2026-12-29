#include "history.h"

namespace deck {
namespace {
constexpr auto historyKey = L"RecoveryHistoryV1";
bool missing(LSTATUS status) {
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

// The resume checker and the panel can finish independently. A clear must not
// be undone by another process writing back an older copy of the list.
struct HistoryLock {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\BravoDeck.RecoveryHistory");
    DWORD wait = mutex ? WaitForSingleObject(mutex, 50) : WAIT_FAILED;
    bool acquired() const { return wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED; }
    ~HistoryLock() {
        if (acquired())
            ReleaseMutex(mutex);
        if (mutex)
            CloseHandle(mutex);
    }
};
} // namespace

bool readHistory(RecoveryHistory& history) {
    history = {};
    RecoveryHistory data;
    DWORD bytes = sizeof(data);
    auto status = RegGetValueW(HKEY_CURRENT_USER, settings, historyKey, RRF_RT_REG_BINARY,
                               nullptr, &data, &bytes);
    if (missing(status))
        return true;
    if (status != ERROR_SUCCESS || bytes != sizeof(data))
        return false;
    for (const auto& entry : data.events)
        if (entry.mode != RecoveryMode::restart && entry.mode != RecoveryMode::cycle &&
            entry.mode != RecoveryMode::automatic)
            return false;
    history = data;
    return true;
}

bool recordRecovery(RecoveryMode mode, DWORD code) {
    HistoryLock guard;
    RecoveryHistory history;
    if (!guard.acquired() || !readHistory(history))
        return false;
    RecoveryEvent event{{}, mode, code};
    GetSystemTimeAsFileTime(&event.time);
    history.prepend(event);
    return RegSetKeyValueW(HKEY_CURRENT_USER, settings, historyKey, REG_BINARY, &history,
                           sizeof(history)) == ERROR_SUCCESS;
}

bool clearHistory() {
    HistoryLock guard;
    if (!guard.acquired())
        return false;
    auto status = RegDeleteKeyValueW(HKEY_CURRENT_USER, settings, historyKey);
    return missing(status) || status == ERROR_SUCCESS;
}
} // namespace deck
