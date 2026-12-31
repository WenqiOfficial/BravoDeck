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
Format sharedOutputFormat(const wstring& device);

enum class Activity { absent, idle, playing, unknown };
struct Sessions {
    Activity playback{Activity::unknown}, recording{Activity::unknown};
    bool idle() const {
        auto free = [](Activity a) { return a == Activity::idle || a == Activity::absent; };
        return free(playback) && free(recording);
    }
};
enum class Route { selected, other, none, unknown };
enum class VolumeState { audibleLevel, muted, zero, unknown };
enum class Peak { signal, quiet, unknown };
enum class PlaybackState { unchecked, advancing, stalled, busy, unknown };
struct PlaybackProgress {
    PlaybackState state{PlaybackState::unchecked};
    UINT32 bufferFrames{};
    ULONGLONG elapsedMs{};
};
struct OutputCheck {
    OutputState state{OutputState::unknown};
    wstring endpointId; // For exact routing of a user-requested test. Never exported.
    Format format;
    Sessions sessions;
    Route multimedia{Route::unknown}, communications{Route::unknown};
    VolumeState volume{VolumeState::unknown};
    Peak peak{Peak::unknown};
    PlaybackProgress progress;
};
enum class OutputProbe { snapshot, silentPlayback };
OutputCheck checkOutput(const wstring& id, OutputProbe probe = OutputProbe::snapshot);

// Only plain device data crosses the boundary between the probe and UI COM apartments.
struct EndpointInfo {
    wstring id;
    std::vector<WAVEFORMATEXTENSIBLE> formats;
    wstring owner;
    bool input{};
};
EndpointInfo probeEndpoint(const wstring& id, bool input, bool includeFormats = true);

class Endpoint {
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    ComPtr<IAudioMeterInformation> meter;
    ComPtr<IAudioEndpointVolumeCallback> listener;
    UINT meterChannels{};
    bool hardwareMeter{};
    std::vector<WAVEFORMATEXTENSIBLE> formats;
    wstring endpointId, owner;
    bool input{};

  public:
    Format format{};
    float gain{};
    bool muted{};
    UINT channels{};
    float levels[2]{};
    bool active() const { return device != nullptr; }
    bool matches(const EndpointInfo& info) const { return active() && endpointId == info.id; }
    bool adjustable() const { return volume != nullptr; }
    bool hasChoices() const { return !formats.empty(); }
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
