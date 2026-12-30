#include "update.h"
#include <winhttp.h>
#include <objbase.h>

namespace deck::updates {
namespace {
constexpr wchar_t pending[] = L"PendingSetupId";
constexpr wchar_t mutexName[] = L"Local\\BravoDeck.Update";
struct Internet {
    HINTERNET value;
    ~Internet() { if (value) WinHttpCloseHandle(value); }
};
struct Handle {
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
struct Response {
    DWORD status{};
    wstring location;
    std::vector<BYTE> data;
};

// No credentials, cookies or automatic redirects. The caller decides whether
// the Location is a release tag, a GitHub asset, or an error.
Response getResponse(PCWSTR host, PCWSTR path, DWORD limit = 0) {
    Internet session{WinHttpOpen(L"BravoDeck/" APP_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 3500, 4000, 4000, limit ? 15000 : 5000))
        return {};
    Internet connection{WinHttpConnect(session.value, host, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value)
        return {};
    Internet http{WinHttpOpenRequest(connection.value, limit ? L"GET" : L"HEAD", path, nullptr,
                  WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)};
    auto h = http.value;
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!h || !WinHttpSetOption(h, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
        !WinHttpSendRequest(h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(h, nullptr))
        return {};
    Response reply;
    DWORD bytes = sizeof(reply.status);
    if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                             &reply.status, &bytes, nullptr))
        return {};
    if (reply.status == 302 || reply.status == 307) {
        wchar_t location[4096]{};
        bytes = sizeof(location);
        if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_LOCATION, nullptr, location, &bytes, nullptr))
            return {};
        reply.location.assign(location, bytes / sizeof(wchar_t));
    } else if (reply.status == 200 && limit) {
        const auto start = GetTickCount64();
        reply.data.reserve(limit);
        for (;;) {
            BYTE block[32768];
            DWORD n{};
            if (!WinHttpReadData(h, block, sizeof(block), &n) || n > limit - reply.data.size() ||
                GetTickCount64() - start > 90000)
                return {};
            if (!n)
                break;
            reply.data.insert(reply.data.end(), block, block + n);
        }
    }
    return reply;
}

bool expectedVersion(PCWSTR file, DWORD code) {
    DWORD unused{};
    const auto size = GetFileVersionInfoSizeW(file, &unused);
    if (!size || size > 65536)
        return false;
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info{};
    UINT length{};
    return GetFileVersionInfoW(file, 0, size, data.data()) &&
           VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) &&
           length >= sizeof(*info) && info->dwSignature == VS_FFI_SIGNATURE &&
           info->dwFileVersionMS == DWORD(MAKELONG((code >> 10) & 1023, (code >> 20) & 1023)) &&
           info->dwFileVersionLS == DWORD(MAKELONG(0, code & 1023));
}

wstring folder(const wstring& id) {
    if (id.size() != 38 || id.front() != L'{' || id.back() != L'}' ||
        id.find_first_not_of(L"0123456789abcdefABCDEF-{}") != id.npos)
        return {};
    wchar_t temp[MAX_PATH]{};
    const auto n = GetTempPathW(MAX_PATH, temp);
    if (n < 3 || n >= MAX_PATH || temp[1] != L':' || temp[2] != L'\\')
        return {};
    return wstring(temp) + L"BravoDeck.Update." + id;
}

bool clean() {
    auto id = readString(HKEY_CURRENT_USER, settings, pending);
    if (id.empty())
        return true;
    const auto dir = folder(id);
    if (dir.empty())
        return false;
    const auto attr = GetFileAttributesW(dir.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES) {
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
            return false;
        const auto file = dir + L"\\" + installer;
        if (!DeleteFileW(file.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
            return false;
        // Never recurse. Leave any unrelated file in place.
        if (!RemoveDirectoryW(dir.c_str()) && GetLastError() != ERROR_DIR_NOT_EMPTY)
            return false;
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND)
        return false;
    return RegDeleteKeyValueW(HKEY_CURRENT_USER, settings, pending) == ERROR_SUCCESS;
}

bool writeNew(PCWSTR path, const void* bytes, DWORD count) {
    Handle file{CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
    DWORD n{};
    return file.value != INVALID_HANDLE_VALUE && WriteFile(file.value, bytes, count, &n, nullptr) && n == count;
}

DWORD startInstaller(const wstring& file) {
    SHELLEXECUTEINFOW launch{sizeof(launch)};
    launch.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    launch.lpFile = file.c_str();
    launch.lpVerb = L"open";
    launch.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&launch))
        return 0;
    Handle process{launch.hProcess};
    return process.value ? GetProcessId(process.value) : 0;
}

DWORD stage(const std::vector<BYTE>& data, DWORD code, bool automatic) {
    GUID guid{};
    wchar_t id[39]{};
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, 39))
        return 0;
    const auto dir = folder(id);
    if (dir.empty() || !CreateDirectoryW(dir.c_str(), nullptr))
        return 0;
    if (!save(pending, id)) {
        RemoveDirectoryW(dir.c_str());
        return 0;
    }
    const auto file = dir + L"\\" + installer;
    constexpr char zone[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
    if (!writeNew(file.c_str(), data.data(), DWORD(data.size())) ||
        !writeNew((file + L":Zone.Identifier").c_str(), zone, sizeof(zone) - 1))
        return 0;
    // Hold a read-only lock and compare to the verified bytes again before
    // handing the unmodified, Internet-marked file to Windows Shell.
    Handle locked{CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    LARGE_INTEGER size{};
    if (locked.value == INVALID_HANDLE_VALUE || !GetFileSizeEx(locked.value, &size) ||
        size.QuadPart != LONGLONG(data.size()))
        return 0;
    for (size_t pos = 0; pos < data.size();) {
        BYTE block[32768];
        DWORD n{};
        if (!ReadFile(locked.value, block, sizeof(block), &n, nullptr) || !n ||
            n > data.size() - pos || memcmp(block, data.data() + pos, n))
            return 0;
        pos += n;
    }
    if (!expectedVersion(file.c_str(), code) || !FindWindowW(trayClass, nullptr) ||
        (automatic && !number(settings, preference)))
        return 0;
    return startInstaller(file);
}
} // namespace

DWORD query() {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    return parseLocation(getResponse(L"github.com", L"/WenqiOfficial/BravoDeck/releases/latest").location);
}

bool cleanPending() {
    if (readString(HKEY_CURRENT_USER, settings, pending).empty())
        return true;
    Handle lock{CreateMutexW(nullptr, TRUE, mutexName)};
    return lock.value && GetLastError() != ERROR_ALREADY_EXISTS && clean();
}

DWORD download(DWORD code, bool automatic) {
    if (!valid(code) || code <= current || (automatic && !number(settings, preference)))
        return 0;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    Handle lock{CreateMutexW(nullptr, TRUE, mutexName)};
    if (!lock.value || GetLastError() == ERROR_ALREADY_EXISTS || !clean())
        return 0;
    DWORD pid{};
    const auto info = getResponse(L"api.github.com", L"/repos/WenqiOfficial/BravoDeck/releases/latest", 512 * 1024);
    const auto asset = metadata(info.data, code);
    if (!asset.size)
        return 0;
    const auto path = L"/WenqiOfficial/BravoDeck/releases/download/v" + label(code) + L"/" + installer;
    auto file = getResponse(L"github.com", path.c_str(), asset.size);
    if (allowedAsset(file.location))
        file = getResponse(L"release-assets.githubusercontent.com", file.location.c_str() + assetHost.size() - 1, asset.size);
    if (file.status == 200 && matches(file.data, asset))
        pid = stage(file.data, code, automatic);
    if (!pid)
        clean();
    return pid;
}
} // namespace deck::updates
