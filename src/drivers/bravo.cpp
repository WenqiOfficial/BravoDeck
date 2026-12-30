#include "bravo.h"
#include <algorithm>
#include <atomic>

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

struct Preference {
    PCWSTR name;
    DWORD desired;
    DWORD previous{};
    bool existed{}, written{};

    bool write(HKEY key) {
        if (!desired)
            return true;
        DWORD size = sizeof(previous);
        auto result = RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &previous, &size);
        existed = result == ERROR_SUCCESS;
        if (!existed && result != ERROR_FILE_NOT_FOUND)
            return false;
        if (existed && desired == previous)
            return true;
        written = RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&desired),
                                 sizeof(desired)) == ERROR_SUCCESS;
        return written;
    }

    bool matches(HKEY key) const {
        if (!desired)
            return true;
        DWORD current{}, size = sizeof(current);
        return RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &current, &size) == ERROR_SUCCESS &&
               current == desired;
    }

    bool undo(HKEY key) const {
        if (!written)
            return true;
        if (!matches(key))
            return false;
        if (!existed)
            return RegDeleteValueW(key, name) == ERROR_SUCCESS;
        return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&previous),
                              sizeof(previous)) == ERROR_SUCCESS;
    }
};

wstring driverPath() {
    for (DWORD view : {DWORD(RRF_SUBKEY_WOW6464KEY), DWORD(RRF_SUBKEY_WOW6432KEY)}) {
        const auto path = readString(HKEY_LOCAL_MACHINE, asioKey, L"Driver", view);
        if (path.empty())
            continue;
        const auto attrs = GetFileAttributesW(path.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY))
            return path;
    }
    return {};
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

Asio readAsio(const Asio* cached) {
    Asio info;
    if (cached)
        info.installed = cached->installed;
    else
        info.installed = !driverPath().empty();
    if (!info.installed)
        return info;
    Mapping view(FILE_MAP_READ);
    if (!view.valid()) {
        const bool idle = !view.handle && GetLastError() == ERROR_FILE_NOT_FOUND;
        if (idle && cached && cached->state == 0)
            return *cached;
        info.bits = int(number(asioKey, L"BitsPerSample", 16));
        info.delay = int(number(asioKey, L"BufferSize", 100) / 10);
        info.mask = number(asioKey, L"SupporBitsPerSample");
        if (!idle)
            info.state = -1;
        return info;
    }
    const DriverBlock b = *view.data;
    if (b.version != 0x20130107 || b.initialized != 1 || b.state > 4) {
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

AsioResult setAsio(int depth, int delay, bool requireIdle) {
    const auto before = readAsio();
    if (before.state >= 3 || (requireIdle && before.state != 0))
        return AsioResult::busy;
    if ((!depth && !delay) || !before.allows(depth ? depth : before.bits) ||
        (delay && std::find(buffers.begin(), buffers.end(), delay) == buffers.end()))
        return AsioResult::failed;

    Mapping view(FILE_MAP_READ | FILE_MAP_WRITE);
    if (view.handle ? !view.valid() : GetLastError() != ERROR_FILE_NOT_FOUND)
        return AsioResult::failed;
    auto* data = view.data;
    if (!data && before.state != 0)
        return AsioResult::conflict;
    auto idle = [&] { return view.valid() && data->state == DWORD(before.state) && data->state < 3; };
    if (data && (!idle() || data->bits != DWORD(before.bits) || data->buffer / 10 != DWORD(before.delay) ||
                 data->bitMask != before.mask))
        return AsioResult::conflict;
    const DWORD oldBits = data ? data->bits : 0;
    const DWORD oldBuffer = data ? data->buffer : 0;

    HKEY key{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, asioKey, 0, nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return AsioResult::failed;
    Preference bits{L"BitsPerSample", DWORD(depth)};
    Preference buffer{L"BufferSize", DWORD(delay * 10)};
    const bool stored = bits.write(key) && buffer.write(key);
    bool changedBits = false, changedBuffer = false;
    bool ok = stored;
    // The driver has no transaction API. Compare the mapped field again before each write.
    auto replace = [&](DWORD& field, DWORD expected, DWORD value) {
        return idle() && std::atomic_ref<DWORD>(field).compare_exchange_strong(expected, value);
    };
    if (data && ok && depth && bits.desired != oldBits) {
        changedBits = replace(data->bits, oldBits, bits.desired);
        ok = changedBits;
    }
    if (data && ok && delay && buffer.desired != oldBuffer) {
        changedBuffer = replace(data->buffer, oldBuffer, buffer.desired);
        ok = changedBuffer;
    }
    if (ok) {
        const auto after = readAsio();
        ok = bits.matches(key) && buffer.matches(key) && after.installed && after.state == before.state &&
             (!data || idle()) &&
             (!depth || after.bits == depth) && (!delay || after.delay == delay);
    }
    auto result = AsioResult::saved;
    if (!ok) {
        if (changedBuffer)
            replace(data->buffer, buffer.desired, oldBuffer);
        if (changedBits)
            replace(data->bits, bits.desired, oldBits);
        bool reverted = buffer.undo(key);
        reverted = bits.undo(key) && reverted;
        result = stored || !reverted ? AsioResult::conflict : AsioResult::failed;
    }
    RegCloseKey(key);
    return result;
}

wstring asioVersion() {
    auto path = driverPath();
    if (path.empty())
        return L"—";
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
