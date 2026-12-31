#pragma once
#include "recovery.h"
#include <cwchar>

namespace deck {
// A panel pins the user's choice even if the device vanishes before its probe
// finishes. A failed registry write must not redirect the next scan.
struct DeviceTarget {
    wstring id;
    bool requireChoice{};
    bool saveWhenOnline{};

    void choose(const wstring& value) {
        id = value;
        requireChoice = false;
        saveWhenOnline = true;
    }
    Device resolve(const std::vector<Device>& list) const {
        if (requireChoice)
            return {};
        return selectDevice(list, id);
    }
    bool accept(const std::vector<Device>& list, const Device& selected) {
        if (id.empty()) {
            if (list.size() > 1)
                requireChoice = true;
            if (!requireChoice && !selected.id.empty())
                choose(selected.id);
        }
        if (!saveWhenOnline || !sameDevice(id, selected.id))
            return false;
        saveWhenOnline = false;
        return true;
    }
};

// Compact visual labels only. Routing always compares the full PnP instance.
inline wstring deviceBadge(const wstring& id, const std::vector<Device>& list, const wstring& offline = {}) {
    if (id.empty())
        return {};
    auto code = [](const wstring& value) {
        unsigned hash = 2166136261u;
        for (auto c : value) {
            if (c >= L'a' && c <= L'z')
                c -= L'a' - L'A';
            hash = (hash ^ c) * 16777619u;
        }
        return hash & 0xffff;
    };
    const auto tag = code(id);
    unsigned rank = 1;
    auto countEarlier = [&](const wstring& other) {
        if (code(other) == tag && CompareStringOrdinal(other.c_str(), -1, id.c_str(), -1, TRUE) == CSTR_LESS_THAN)
            ++rank;
    };
    for (const auto& other : list)
        countEarlier(other.id);
    if (!offline.empty())
        countEarlier(offline);
    wchar_t text[8]{};
    swprintf_s(text, L"#%04X", tag);
    return rank == 1 ? wstring(text) : wstring(text) + L"-" + std::to_wstring(rank);
}

inline bool ownsAsio(const std::vector<Device>& devices, const Device& selected) {
    if (!selected.ready() || !selected.bravoDriver)
        return false;
    bool found = false;
    for (const auto& d : devices) {
        if (!d.bravoDriver)
            continue;
        if (found || !d.ready() || !sameDevice(d.id, selected.id))
            return false;
        found = true;
    }
    return found;
}
} // namespace deck
