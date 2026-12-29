#pragma once
#include <windows.h>
#include <string_view>

namespace deck {
inline bool sameDevice(std::wstring_view a, std::wstring_view b) {
    return a.size() == b.size() &&
           (a.empty() || CompareStringOrdinal(a.data(), int(a.size()), b.data(), int(b.size()), TRUE) == CSTR_EQUAL);
}

// Compare the entire instance, including the USB prefix. Never match a suffix of another ID.
inline bool matchesBackingDevice(std::wstring_view value, std::wstring_view id) {
    if (value.starts_with(L"{1}."))
        value.remove_prefix(4);
    return !id.empty() && sameDevice(value, id);
}

// Only the hardware part of a USB instance ID denotes a composite interface.
inline bool usbInterface(std::wstring_view id) {
    if (!sameDevice(id.substr(0, 4), L"USB\\"))
        return false;
    auto end = id.find(L'\\', 4);
    return end != id.npos && end >= 10 && sameDevice(id.substr(end - 6, 4), L"&MI_");
}
} // namespace deck
