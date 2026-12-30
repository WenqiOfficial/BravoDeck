#pragma once
#include "platform.h"
#include <string_view>

namespace deck::updates {
constexpr UINT request = WM_APP + 21, result = WM_APP + 22, reschedule = WM_APP + 23,
               fetch = WM_APP + 24, progress = WM_APP + 25;
constexpr DWORD day = 24 * 60 * 60;
constexpr PCWSTR preference = L"AutoUpdateSetup";
constexpr PCWSTR lastCheck = L"UpdateAttemptUtc";
constexpr PCWSTR history = L"https://github.com/WenqiOfficial/BravoDeck/releases";
constexpr PCWSTR latest = L"https://github.com/WenqiOfficial/BravoDeck/releases/latest";
constexpr std::wstring_view release = L"https://github.com/WenqiOfficial/BravoDeck/releases/tag/v";

// Only three decimal components cross the process boundary. Reserve a tag so
// startup errors and common exception codes cannot turn into update notices.
constexpr DWORD version(std::wstring_view value) {
    DWORD code = 0x40000000;
    for (int shift : {20, 10, 0}) {
        size_t n = 0;
        DWORD part = 0;
        while (n < value.size() && value[n] >= L'0' && value[n] <= L'9') {
            if (n == 3 || (n && value.front() == L'0'))
                return 0;
            part = part * 10 + (value[n++] - L'0');
        }
        if (!n || (shift ? n == value.size() || value[n] != L'.' : n != value.size()))
            return 0;
        value.remove_prefix(n + (shift != 0));
        code |= part << shift;
    }
    return code;
}
constexpr DWORD current = version(APP_VERSION);
static_assert(current);
constexpr bool valid(DWORD code) {
    return (code >> 30) == 1 && ((code >> 20) & 1023) <= 999 &&
           ((code >> 10) & 1023) <= 999 && (code & 1023) <= 999;
}
constexpr DWORD parseLocation(std::wstring_view url) {
    return url.starts_with(release) ? version(url.substr(release.size())) : 0;
}
inline wstring label(DWORD code) {
    if (!valid(code))
        return L"—";
    return std::to_wstring((code >> 20) & 1023) + L"." +
           std::to_wstring((code >> 10) & 1023) + L"." + std::to_wstring(code & 1023);
}
constexpr DWORD remaining(DWORD now, DWORD last) {
    return !last || last > now || now - last >= day ? 0 : day - (now - last);
}
constexpr PCWSTR installer = L"BravoDeck-Windows-x64-Setup.exe";
constexpr DWORD maxSize = 16 * 1024 * 1024;
constexpr std::wstring_view assetHost = L"https://release-assets.githubusercontent.com/";
constexpr bool allowedAsset(std::wstring_view url) {
    return url.starts_with(assetHost) && url.size() > assetHost.size() &&
           url.find_first_of(L"\\\r\n#") == url.npos;
}
struct Asset {
    DWORD size{};
    wstring digest;
};
Asset metadata(const std::vector<BYTE>& body, DWORD code);
bool matches(std::vector<BYTE>& data, const Asset& asset);
enum class State { idle, checking, failed, done, downloading, opened, downloadFailed };
struct View {
    State state{};
    DWORD remote{};
    bool enabled{};
    bool newer() const { return valid(remote) && remote > current; }
    bool working() const { return state == State::checking || state == State::downloading; }
    bool busy() const { return working() || state == State::opened; }
    wstring releaseUrl() const {
        if (newer())
            return wstring(release) + label(remote);
        return state == State::failed ? latest : history;
    }
};
DWORD query();
DWORD download(DWORD code, bool automatic);
bool cleanPending();
} // namespace deck::updates
