#pragma once
#include "audio/endpoint.h"
#include "drivers/bravo.h"
#include <optional>
#include <string_view>

namespace deck {
constexpr int slotCount = 3, nameLimit = 24;
struct Scene {
    wstring name;
    int rate{}, depth{}, asioDepth{}, delay{};
    bool operator==(const Scene&) const = default;
    bool valid() const;
    wstring encode() const;
    static std::optional<Scene> decode(std::wstring_view text);
};
enum class Step { skip, ready, unchanged, unsupported, busy, unavailable, saved, unconfirmed, failed };
using Choices = std::array<bool, 3>;
using Results = std::array<Step, 3>;
struct Snapshot {
    Format output;
    Asio asio;
    bool exact{}, idle{}, attached{}, asioTarget{true};
};
Scene captureScene(Format output, const Asio& driver);
Results planScene(const Scene& scene, const Choices& choices, const Snapshot& state);
// A format change and a driver preference write have separate outcomes. Only
// submit fields that passed preflight, and let the driver update its pair once.
template<typename SetFormat, typename SetPreferences>
Results commitScene(const Scene& scene, Results result, SetFormat setFormat, SetPreferences setPreferences) {
    if (result[0] == Step::ready) {
        const HRESULT hr = setFormat(scene.rate, scene.depth);
        result[0] = hr == S_OK ? Step::saved : FAILED(hr) ? Step::failed : Step::unconfirmed;
    }
    const int bits = result[1] == Step::ready ? scene.asioDepth : 0;
    const int delay = result[2] == Step::ready ? scene.delay : 0;
    if (bits || delay) {
        const auto applied = setPreferences(bits, delay);
        const auto status = applied == AsioResult::saved ? Step::saved :
                            applied == AsioResult::busy ? Step::busy :
                            applied == AsioResult::conflict ? Step::unconfirmed : Step::failed;
        if (bits) result[1] = status;
        if (delay) result[2] = status;
    }
    return result;
}

Results applyScene(const Scene& scene, const Choices& choices, const wstring& device, Endpoint& output);
PCWSTR stepText(Step step);

struct Slot {
    Scene scene;
    int key{};
};
Slot loadSlot(int slot);
bool storeSlot(int slot, const Slot& value);
std::optional<Scene> readSceneFile(PCWSTR path);
bool writeSceneFile(PCWSTR path, const Scene& scene);
} // namespace deck
