#pragma once
#include "app/platform.h"
#include <array>

namespace deck {
constexpr std::array buffers{5, 7, 10, 15, 20, 30, 50, 100};
constexpr std::array depths{16, 24, 32};
struct Asio {
    bool installed{};
    int state{};
    int bits{};
    int delay{};
    DWORD mask{};
    int rate{};
    int actualBits{};
    int frames{};
    int dsd{};
    wstring device;
    bool operator==(const Asio&) const = default;
    bool allows(int depth) const;
    wstring summary() const;
};
Asio readAsio();
bool setAsio(int depth, int delay);
wstring asioVersion();
} // namespace deck
