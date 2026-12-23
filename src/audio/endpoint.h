#pragma once
#include "app/platform.h"
#include <mmreg.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>
#include <array>

namespace deck {
using Microsoft::WRL::ComPtr;
constexpr std::array rates{32000, 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000};
enum class OutputState { active, inactive, missing, unknown };
OutputState outputState(const wstring& device);
struct Format {
    int rate{}, bits{}, channels{};
    bool operator==(const Format&) const = default;
};

class Endpoint {
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    ComPtr<IAudioMeterInformation> meter;
    UINT meterChannels{};
    bool hardwareMeter{};
    std::vector<WAVEFORMATEXTENSIBLE> formats;
    wstring endpointId;

  public:
    Format format{};
    float gain{};
    bool muted{};
    bool linked{true};
    UINT channels{};
    float levels[2]{};
    bool active() const { return device != nullptr; }
    bool adjustable() const { return volume != nullptr; }
    bool metered(bool direct) const { return meter && (!direct || hardwareMeter); }
    void connect(const wstring& id, bool input = false);
    bool supports(int rate, int bits) const;
    HRESULT apply(int rate, int bits);
    bool refresh();
    bool setVolume(float scalar, int channel = -1);
    bool mute();
    bool peaks(float* values);
};
} // namespace deck
