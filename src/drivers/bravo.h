#pragma once
#include "app/platform.h"
#include <array>

namespace deck {
constexpr std::array buffers{5, 7, 10, 15, 20, 30, 50, 100};
constexpr std::array depths{16, 24, 32};
struct AsioPreset {
    PCWSTR name;
    int bits, delay;
};
inline constexpr AsioPreset presets[]{{L"低延迟", 24, 5}, {L"日常", 32, 10}, {L"稳定", 32, 30}};
struct AsioStream {
    int rate{};
    int actualBits{};
    int frames{};
    int dsd{};
    bool operator==(const AsioStream&) const = default;
    wstring encoding() const;
    wstring bufferTime() const;
};

struct Asio {
    bool installed{};
    int state{};
    int bits{};
    int delay{};
    DWORD mask{};
    AsioStream stream;
    wstring device;
    bool operator==(const Asio&) const = default;
    bool running() const { return state == 4; }
    bool allows(int depth) const;
    wstring summary() const;
};
Asio readAsio(const Asio* cached = nullptr);
enum class AsioResult { saved, busy, failed, conflict };
// Zero leaves that preference untouched, including non-standard vendor defaults.
AsioResult setAsio(int depth, int delay, bool requireIdle = false);
wstring asioVersion();
} // namespace deck
