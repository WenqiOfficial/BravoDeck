#include "bravo.h"
#include <algorithm>

namespace deck {
namespace {
constexpr wchar_t asioKey[] = L"Software\\ASIO\\BRAVO-HD";
constexpr wchar_t section[] = L"BRAVO-HD_20130107";

// BRAVO-HD 3.10 exposes the same fixed-width status block to 32- and 64-bit hosts.
// BufferSize uses tenths of a millisecond. The running buffer is in frames.
struct DriverBlock {
    DWORD version, state, initialized;
    DWORD reserved[6];
    DWORD buffer, bits, frames, rate, actualBits, rates, bitMask;
    char device[256];
    DWORD dsd, dsd128, dsd256, dsd512;
    DWORD tail[2];
};
static_assert(sizeof(DriverBlock) == 0x158 && offsetof(DriverBlock, buffer) == 0x24);

struct Mapping {
    HANDLE handle{};
    DriverBlock* data{};
    explicit Mapping(DWORD access) {
        handle = OpenFileMappingW(access, FALSE, section);
        if (handle)
            data = static_cast<DriverBlock*>(MapViewOfFile(handle, access, 0, 0, sizeof(DriverBlock)));
    }
    ~Mapping() {
        if (data)
            UnmapViewOfFile(data);
        if (handle)
            CloseHandle(handle);
    }
    bool valid() const {
        return data && data->version == 0x20130107 && data->initialized == 1 && data->state <= 4;
    }
};

wstring driverPath() {
    auto path = readString(HKEY_LOCAL_MACHINE, asioKey, L"Driver");
    if (path.empty())
        path = readString(HKEY_LOCAL_MACHINE, asioKey, L"Driver", RRF_SUBKEY_WOW6432KEY);
    return path;
}
} // namespace

bool Asio::allows(int depth) const {
    auto it = std::find(depths.begin(), depths.end(), depth);
    return installed && state >= 0 && state < 3 && it != depths.end() &&
           (!mask || (mask & (2u << (it - depths.begin()))));
}

wstring AsioStream::encoding() const {
    return dsd ? L"DSD" + std::to_wstring(dsd) : wstring(L"PCM");
}

wstring AsioStream::bufferTime() const {
    if (rate <= 0 || frames <= 0)
        return L"—";
    wchar_t text[32];
    swprintf_s(text, L"%.1f ms", frames * 1000.0 / rate);
    return text;
}

wstring Asio::summary() const {
    if (!installed)
        return L"未安装";
    if (state < 0)
        return L"状态不可用";
    constexpr const wchar_t* states[]{L"待机", L"已加载", L"已初始化", L"就绪", L"播放中"};
    if (!running() || stream.rate <= 0)
        return states[state];
    const auto depth = stream.actualBits > 0 ? std::to_wstring(stream.actualBits) + L" bit" : L"—";
    return L"ASIO   " + stream.encoding() + L"   " + std::to_wstring(stream.rate) + L" Hz   " + depth +
           L"   " + stream.bufferTime();
}

Asio readAsio() {
    Asio info;
    const auto path = driverPath();
    info.installed = !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!info.installed)
        return info;
    info.bits = int(number(asioKey, L"BitsPerSample", 16));
    info.delay = int(number(asioKey, L"BufferSize", 100) / 10);
    info.mask = number(asioKey, L"SupporBitsPerSample");
    Mapping view(FILE_MAP_READ);
    if (!view.handle && GetLastError() == ERROR_FILE_NOT_FOUND)
        return info;
    if (!view.valid()) {
        info.state = -1;
        return info;
    }
    const DriverBlock b = *view.data;
    if (b.state > 4) {
        info.state = -1;
        return info;
    }
    info.state = int(b.state);
    info.bits = int(b.bits);
    info.delay = int(b.buffer / 10);
    info.mask = b.bitMask;
    if (b.state >= 2) {
        wchar_t name[257]{};
        MultiByteToWideChar(CP_ACP, 0, b.device, int(strnlen_s(b.device, 256)), name, 256);
        info.device = name;
    }
    if (b.state == 4) {
        info.stream.frames = int(b.frames);
        info.stream.rate = int(b.rate);
        info.stream.actualBits = int(b.actualBits);
        if (b.dsd)
            info.stream.dsd = b.dsd512 ? 512 : b.dsd256 ? 256 : b.dsd128 ? 128 : 64;
    }
    return info;
}

bool setAsio(int depth, int delay) {
    Asio before = readAsio();
    if (!before.allows(depth) || std::find(buffers.begin(), buffers.end(), delay) == buffers.end())
        return false;
    Mapping view(FILE_MAP_READ | FILE_MAP_WRITE);
    if (view.handle ? (!view.valid() || view.data->state >= 3) : GetLastError() != ERROR_FILE_NOT_FOUND)
        return false;

    HKEY key{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, asioKey, 0, nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return false;
    auto write = [key](const wchar_t* name, DWORD value) {
        return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value),
                              sizeof(value)) == ERROR_SUCCESS;
    };
    DWORD previous{}, size = sizeof(previous);
    bool hadDepth = RegGetValueW(key, nullptr, L"BitsPerSample", RRF_RT_REG_DWORD, nullptr, &previous,
                                 &size) == ERROR_SUCCESS;
    bool ok = write(L"BitsPerSample", depth);
    if (ok && !write(L"BufferSize", delay * 10)) {
        if (hadDepth)
            write(L"BitsPerSample", previous);
        else
            RegDeleteValueW(key, L"BitsPerSample");
        ok = false;
    }
    RegCloseKey(key);
    if (ok && view.valid() && view.data->state < 3) {
        view.data->bits = depth;
        view.data->buffer = delay * 10;
    }
    const auto after = readAsio();
    return ok && after.bits == depth && after.delay == delay;
}

wstring asioVersion() {
    auto path = driverPath();
    DWORD ignored{};
    DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info{};
    UINT len{};
    if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || len < sizeof(*info))
        return L"—";
    wchar_t version[48];
    swprintf_s(version, L"%u.%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
               HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    return version;
}
} // namespace deck
