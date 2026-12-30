#include "update.h"
#include <bcrypt.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace deck::updates {
Asset metadata(const std::vector<BYTE>& body, DWORD code) try {
    using winrt::Windows::Data::Json::JsonObject;
    if (body.empty() || !valid(code))
        return {};
    auto json = JsonObject::Parse(winrt::to_hstring(std::string_view(
        reinterpret_cast<const char*>(body.data()), body.size())));
    const auto tag = L"v" + label(code);
    if (json.GetNamedBoolean(L"draft") || json.GetNamedBoolean(L"prerelease") ||
        json.GetNamedString(L"tag_name") != tag)
        return {};
    Asset asset;
    for (const auto& entry : json.GetNamedArray(L"assets")) {
        const auto item = entry.GetObject();
        if (item.GetNamedString(L"name") != installer)
            continue;
        const double bytes = item.GetNamedNumber(L"size");
        const wstring hash(item.GetNamedString(L"digest"));
        if (asset.size || item.GetNamedString(L"state") != L"uploaded" ||
            !(bytes >= 1 && bytes <= maxSize) || DWORD(bytes) != bytes ||
            !hash.starts_with(L"sha256:") || hash.size() != 71 ||
            hash.find_first_not_of(L"0123456789abcdef", 7) != hash.npos)
            return {};
        asset = {DWORD(bytes), hash.substr(7)};
    }
    return asset;
} catch (const winrt::hresult_error&) {
    return {};
}

bool matches(std::vector<BYTE>& data, const Asset& asset) {
    BYTE digest[32]{};
    if (!asset.size || data.size() != asset.size || asset.digest.size() != 64 ||
        BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, data.data(), asset.size, digest, sizeof(digest)) < 0)
        return false;
    constexpr wchar_t hex[] = L"0123456789abcdef";
    for (size_t i = 0; i < sizeof(digest); ++i)
        if (asset.digest[i * 2] != hex[digest[i] >> 4] || asset.digest[i * 2 + 1] != hex[digest[i] & 15])
            return false;
    return true;
}

} // namespace deck::updates
