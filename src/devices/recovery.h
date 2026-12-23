#pragma once
#include "app/platform.h"
namespace deck {
inline bool sameDevice(const wstring& a, const wstring& b) {
    return CompareStringOrdinal(a.data(), int(a.size()), b.data(), int(b.size()), TRUE) == CSTR_EQUAL;
}

struct Device {
    wstring id, name, version;
    ULONG problem{};
    bool started{};
    bool bravoDriver{};
    bool statusKnown{};
    bool isSk02() const;
};
std::vector<Device> devices();
Device selectDevice(const std::vector<Device>& available, const wstring& wanted);
int recover(const wstring& id, bool cycle);
int autoRestart(const wstring& id);
int checkAfterResume();
} // namespace deck
