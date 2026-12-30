#pragma once
#include "scenes/scene.h"

namespace deck {
constexpr UINT showScene = WM_APP + 17; // Consecutive messages, one per slot.
constexpr UINT reloadShortcut = WM_APP + 20;
inline bool sceneRequest(UINT msg) {
    return msg >= showScene && msg < showScene + slotCount;
}

class Shortcuts {
    std::array<int, slotCount> digits{};
    static constexpr int base = 0x4200;
public:
    bool sync(HWND window, int slot) {
        if (slot < 0 || slot >= slotCount)
            return false;
        const int digit = loadSlot(slot).key;
        auto& previous = digits[slot];
        if (digit == previous)
            return true;
        for (int registered : digits)
            if (digit && registered == digit)
                return false;
        // Reserve first so an occupied replacement never removes a working binding.
        if (digit && !RegisterHotKey(window, base + digit, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, '0' + digit))
            return false;
        if (previous)
            UnregisterHotKey(window, base + previous);
        previous = digit;
        return true;
    }
    int find(WPARAM id) const {
        for (int i = 0; i < slotCount; ++i)
            if (digits[i] && id == WPARAM(base + digits[i]))
                return i;
        return -1;
    }
    void close(HWND window) {
        for (int digit : digits)
            if (digit)
                UnregisterHotKey(window, base + digit);
        digits = {};
    }
};
} // namespace deck
