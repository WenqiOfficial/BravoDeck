#include "scene.h"
#include "devices/routing.h"
#include <algorithm>

namespace deck {
namespace {
template<typename T>
bool contains(const T& values, int value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

bool safeName(const wstring& name) {
    if (name.empty() || name.size() > nameLimit || iswspace(name.front()) || iswspace(name.back()))
        return false;
    for (wchar_t ch : name)
        if (ch < 32 || (ch >= 0x7f && ch <= 0x9f) || (ch >= 0x2028 && ch <= 0x202e) ||
            (ch >= 0x2066 && ch <= 0x2069))
            return false;
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.data(), int(name.size()),
                               nullptr, 0, nullptr, nullptr) > 0;
}
constexpr std::wstring_view signature = L"BravoDeck Scene 1\n";
constexpr PCWSTR keys[slotCount]{L"SceneV1_1", L"SceneV1_2", L"SceneV1_3"};
} // namespace

bool Scene::valid() const {
    return safeName(name) && contains(rates, rate) && contains(depths, depth) &&
           ((!asioDepth && !delay) || (contains(depths, asioDepth) && contains(buffers, delay)));
}

wstring Scene::encode() const {
    if (!valid())
        return {};
    return wstring(signature) + name + L"\n" + std::to_wstring(rate) + L" " + std::to_wstring(depth) +
           L" " + std::to_wstring(asioDepth) + L" " + std::to_wstring(delay) + L"\n";
}

std::optional<Scene> Scene::decode(std::wstring_view text) {
    if (text.size() > 128 || !text.starts_with(signature))
        return {};
    auto data = text.substr(signature.size());
    const auto line = data.find(L'\n');
    if (line == data.npos || line > nameLimit)
        return {};
    Scene s{wstring(data.substr(0, line))};
    data.remove_prefix(line + 1);
    for (int* n : {&s.rate, &s.depth, &s.asioDepth, &s.delay}) {
        while (!data.empty() && data.front() >= L'0' && data.front() <= L'9') {
            if (*n > 99999)
                return {};
            *n = *n * 10 + int(data.front() - L'0');
            data.remove_prefix(1);
        }
        if (data.empty())
            return {};
        data.remove_prefix(1);
    }
    // Accept only the exact canonical form, including all delimiters and the end of file.
    if (s.encode() != text)
        return {};
    return s;
}

Slot loadSlot(int slot) {
    if (slot < 0 || slot >= slotCount)
        return {};
    auto data = readString(HKEY_CURRENT_USER, settings, keys[slot]);
    if (!data.empty() && data[0] >= L'0' && data[0] <= L'9')
        if (auto s = Scene::decode(std::wstring_view(data).substr(1)))
            return {*s, data[0] - L'0'};
    return {};
}

bool storeSlot(int slot, const Slot& value) {
    if (slot < 0 || slot >= slotCount || value.key < 0 || value.key > 9)
        return false;
    if (value.scene == Scene{} && !value.key) {
        const auto result = RegDeleteKeyValueW(HKEY_CURRENT_USER, settings, keys[slot]);
        return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
    }
    const auto data = value.scene.encode();
    return !data.empty() && save(keys[slot], std::to_wstring(value.key) + data);
}

std::optional<Scene> readSceneFile(PCWSTR path) {
    const auto file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    char bytes[513]{};
    DWORD size{};
    LARGE_INTEGER length{};
    const bool ok = GetFileType(file) == FILE_TYPE_DISK && GetFileSizeEx(file, &length) &&
                    length.QuadPart > 0 && length.QuadPart < LONGLONG(sizeof(bytes)) &&
                    ReadFile(file, bytes, sizeof(bytes), &size, nullptr) && size == length.QuadPart;
    CloseHandle(file);
    wchar_t value[128]{};
    const int n = ok ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, int(size), value,
                                          int(std::size(value))) : 0;
    return Scene::decode({value, size_t(n)});
}

bool writeSceneFile(PCWSTR path, const Scene& scene) {
    const auto data = scene.encode();
    char bytes[512]{};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data.data(), int(data.size()),
                                          bytes, sizeof(bytes), nullptr, nullptr);
    const wstring target(path);
    if (size <= 0 || target.size() <= 6 || _wcsicmp(path + target.size() - 6, L".bdeck") != 0)
        return false;
    const auto temp = target + L".tmp." + std::to_wstring(GetCurrentProcessId());
    const auto file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written{};
    const bool ok = WriteFile(file, bytes, DWORD(size), &written, nullptr) && written == DWORD(size);
    const bool closed = CloseHandle(file) != FALSE;
    if (ok && closed && MoveFileExW(temp.c_str(), path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

Scene captureScene(Format output, const Asio& driver) {
    Scene s{L"", output.rate, output.bits};
    if (driver.installed && driver.state >= 0 && contains(depths, driver.bits) && contains(buffers, driver.delay)) {
        s.asioDepth = driver.bits;
        s.delay = driver.delay;
    }
    return s;
}

Results planScene(const Scene& scene, const Choices& choices, const Snapshot& state) {
    Results r{};
    const auto& driver = state.asio;
    const bool busy = driver.installed && driver.state != 0;
    const bool valid = scene.valid() && state.attached;
    const int targetDepth = choices[1] && driver.allows(scene.asioDepth) ? scene.asioDepth : driver.bits;
    for (int i = 0; i < 3; ++i) {
        if (!choices[i] || (i && !scene.asioDepth))
            continue;
        if (!valid || (i && (!driver.installed || !state.asioTarget)) ||
            (!i && (!state.output.rate || !state.output.bits)))
            r[i] = Step::unavailable;
        else if (driver.installed && driver.state < 0)
            r[i] = Step::unavailable;
        else if (i == 0 && state.output.rate == scene.rate && state.output.bits == scene.depth)
            r[i] = Step::unchanged;
        else if ((i == 1 && driver.bits == scene.asioDepth) || (i == 2 && driver.delay == scene.delay))
            r[i] = Step::unchanged;
        else if (busy || (!i && !state.idle))
            r[i] = Step::busy;
        else if ((!i && !state.exact) || (i == 1 && !driver.allows(scene.asioDepth)) ||
                 (i == 2 && !driver.allows(targetDepth)))
            r[i] = Step::unsupported;
        else
            r[i] = Step::ready;
    }
    return r;
}

Results applyScene(const Scene& scene, const Choices& choices, const wstring& device, Endpoint& output) {
    // Resolve the same output again. Never use the default or a nearest match.
    const auto check = checkOutput(device);
    auto hardware = devices();
    const auto selected = selectDevice(hardware, device);
    const bool attached = selected.ready() && check.state == OutputState::active && output.matches({check.endpointId});
    const auto exact = output.choice(scene.rate, scene.depth);
    auto result = planScene(scene, choices, {check.format, readAsio(),
                            exact.rate == scene.rate && exact.bits == scene.depth, check.sessions.idle(),
                            attached, ownsAsio(hardware, selected)});
    return commitScene(scene, result, [&](int rate, int bits) { return output.apply(rate, bits); },
                       [&](int bits, int delay) {
                           if (!ownsAsio(devices(), selected))
                               return AsioResult::conflict;
                           return setAsio(bits, delay, true);
                       });
}

PCWSTR stepText(Step step) {
    switch (step) {
    case Step::skip: return L"跳过";
    case Step::ready: return L"待应用";
    case Step::unchanged: return L"已一致";
    case Step::unsupported: return L"不支持";
    case Step::busy: return L"占用或未知";
    case Step::unavailable: return L"不可用";
    case Step::saved: return L"已应用";
    case Step::unconfirmed: return L"待核实";
    default: return L"失败";
    }
}
} // namespace deck
