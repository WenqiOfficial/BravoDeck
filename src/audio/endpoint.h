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
bool sessionsIdle(const wstring& device);
struct Format {
    int rate{}, bits{}, channels{};
    bool operator==(const Format&) const = default;
};

// Only plain device data crosses the boundary between the probe and UI COM apartments.
struct EndpointInfo {
    wstring id;
    std::vector<WAVEFORMATEXTENSIBLE> formats;
};
EndpointInfo probeEndpoint(const wstring& id, bool input);

class Endpoint {
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    ComPtr<IAudioMeterInformation> meter;
    ComPtr<IAudioEndpointVolumeCallback> listener;
    UINT meterChannels{};
    bool hardwareMeter{};
    std::vector<WAVEFORMATEXTENSIBLE> formats;
    wstring endpointId;

  public:
    Format format{};
    float gain{};
    bool muted{};
    UINT channels{};
    float levels[2]{};
    bool active() const { return device != nullptr; }
    bool matches(const EndpointInfo& info) const { return active() && endpointId == info.id; }
    bool adjustable() const { return volume != nullptr; }
    bool metered(bool direct) const { return meter && (!direct || hardwareMeter); }
    Endpoint() = default;
    Endpoint(const Endpoint&) = delete;
    Endpoint& operator=(const Endpoint&) = delete;
    ~Endpoint();
    void bind(EndpointInfo info, IAudioEndpointVolumeCallback* callback = nullptr);
    bool watching() const { return listener != nullptr; }
    bool refreshVolume();
    Format choice(int rate, int bits) const;
    HRESULT apply(int rate, int bits);
    bool refresh();
    bool setVolume(float scalar, int channel = -1);
    bool mute();
    HRESULT peaks(float* values);
};
} // namespace deck
