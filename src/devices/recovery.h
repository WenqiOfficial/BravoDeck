#pragma once
#include "app/platform.h"
namespace deck {
struct Device {
    wstring id, name, version;
    ULONG problem{};
    bool started{};
    bool bravoDriver{};
    bool isSk02() const;
};
std::vector<Device> devices();
int recover(const wstring& id, bool cycle);
int autoRestart(const wstring& id);
int checkAfterResume();
} // namespace deck
