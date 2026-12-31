#include "app/platform.h"
#include <initguid.h>
#include "endpoint.h"
#include "playback.h"
#include "devices/identity.h"
#include "drivers/bravo.h"
#include <audioclient.h>
#include <audiopolicy.h>
#include <algorithm>
#include <ks.h>
#include <ksmedia.h>

namespace deck {
namespace {
constexpr PROPERTYKEY backingDevice{
    {0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 2};

enum class Match { other, target, unknown };
Match matchEndpoint(IMMDevice* item, const wstring& id) {
    ComPtr<IPropertyStore> store;
    if (FAILED(item->OpenPropertyStore(STGM_READ, &store)))
        return Match::unknown;
    PROPVARIANT value{};
    Match result = Match::unknown;
    if (SUCCEEDED(store->GetValue(backingDevice, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
        result = matchesBackingDevice(value.pwszVal, id) ? Match::target : Match::other;
    PropVariantClear(&value);
    return result;
}

OutputState findEndpoint(const wstring& id, EDataFlow flow, ComPtr<IMMDevice>& endpoint) {
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDeviceCollection> list;
    UINT count{};
    if (id.empty() ||
        FAILED(
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) ||
        FAILED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE | DEVICE_STATE_DISABLED |
                                                       DEVICE_STATE_UNPLUGGED, &list)) ||
        FAILED(list->GetCount(&count)))
        return OutputState::unknown;
    auto result = OutputState::missing;
    // A USB interface may expose several render endpoints. Enumeration order
    // does not identify the intended one. Never route by the first match.
    ComPtr<IMMDevice> active;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> item;
        auto match = FAILED(list->Item(i, &item)) ? Match::unknown : matchEndpoint(item.Get(), id);
        if (match == Match::unknown) {
            result = OutputState::unknown;
            continue;
        }
        if (match != Match::target)
            continue;
        DWORD state{};
        if (FAILED(item->GetState(&state)))
            return OutputState::unknown;
        if (state == DEVICE_STATE_ACTIVE) {
            if (active)
                return OutputState::unknown;
            active = std::move(item);
            continue;
        }
        result = OutputState::inactive;
    }
    if (!active)
        return result;
    endpoint = std::move(active);
    return OutputState::active;
}

Format current(IMMDevice* device) {
    ComPtr<IPropertyStore> store;
    Format result;
    if (!device || FAILED(device->OpenPropertyStore(STGM_READ, &store)))
        return result;
    PROPVARIANT value{};
    if (SUCCEEDED(store->GetValue(PKEY_AudioEngine_DeviceFormat, &value)) && value.vt == VT_BLOB &&
        value.blob.cbSize >= sizeof(PCMWAVEFORMAT)) {
        WAVEFORMATEXTENSIBLE fmt{};
        memcpy(&fmt, value.blob.pBlobData, std::min<size_t>(sizeof(fmt), value.blob.cbSize));
        int depth = fmt.Format.wBitsPerSample;
        if (fmt.Format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && fmt.Samples.wValidBitsPerSample)
            depth = fmt.Samples.wValidBitsPerSample;
        result = {int(fmt.Format.nSamplesPerSec), depth, fmt.Format.nChannels};
    }
    PropVariantClear(&value);
    return result;
}

// Private Windows audio policy ABI. Keep calls confined to the first four slots.
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) Policy : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, BOOL, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
};
struct __declspec(uuid("870af99c-171d-4f9e-af0d-e63df40c2bc9")) PolicyClient;

WAVEFORMATEXTENSIBLE pcm(int rate, int depth, int container, int channels) {
    WAVEFORMATEXTENSIBLE fmt{};
    auto& f = fmt.Format;
    f.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    f.nChannels = WORD(channels);
    f.nSamplesPerSec = rate;
    f.wBitsPerSample = WORD(container);
    f.nBlockAlign = WORD(channels * container / 8);
    f.nAvgBytesPerSec = f.nBlockAlign * rate;
    f.cbSize = sizeof(fmt) - sizeof(f);
    fmt.Samples.wValidBitsPerSample = WORD(depth);
    fmt.dwChannelMask = channels == 2 ? KSAUDIO_SPEAKER_STEREO : KSAUDIO_SPEAKER_MONO;
    fmt.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
    return fmt;
}
} // namespace

OutputState outputState(const wstring& id) {
    ComPtr<IMMDevice> endpoint;
    return findEndpoint(id, eRender, endpoint);
}

Format sharedOutputFormat(const wstring& device) {
    ComPtr<IMMDevice> endpoint;
    if (device.empty() || findEndpoint(device, eRender, endpoint) != OutputState::active)
        return {};
    return current(endpoint.Get());
}

namespace {
Activity inspectSessions(IMMDevice* endpoint) {
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    int size{};
    if (FAILED(endpoint->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager)) ||
        FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&size)))
        return Activity::unknown;
    for (int j = 0; j < size; ++j) {
        ComPtr<IAudioSessionControl> session;
        AudioSessionState state{};
        if (FAILED(sessions->GetSession(j, &session)) || FAILED(session->GetState(&state)))
            return Activity::unknown;
        if (state == AudioSessionStateActive)
            return Activity::playing;
    }
    return Activity::idle;
}

// Inspect every active interface of the target, including capture. An unreadable
// endpoint identity can hide a second stream, so never infer idle in that case.
Sessions inspectDevice(const wstring& id) {
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDeviceCollection> list;
    UINT count{};
    if (id.empty() ||
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) ||
        FAILED(enumerator->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE, &list)) ||
        FAILED(list->GetCount(&count)))
        return {};
    Sessions result{Activity::absent, Activity::absent};
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> item;
        if (FAILED(list->Item(i, &item)))
            return {};
        auto match = matchEndpoint(item.Get(), id);
        if (match == Match::unknown)
            return {};
        if (match != Match::target)
            continue;
        ComPtr<IMMEndpoint> endpoint;
        EDataFlow flow{};
        if (FAILED(item.As(&endpoint)) || FAILED(endpoint->GetDataFlow(&flow)) ||
            (flow != eRender && flow != eCapture))
            return {};
        auto& activity = flow == eRender ? result.playback : result.recording;
        auto next = inspectSessions(item.Get());
        if (activity == Activity::absent || activity == Activity::idle || next == Activity::playing)
            activity = next;
    }
    return result;
}

Route route(IMMDeviceEnumerator* enumerator, ERole role, const wstring& selected) {
    ComPtr<IMMDevice> endpoint;
    auto hr = enumerator->GetDefaultAudioEndpoint(eRender, role, &endpoint);
    if (hr == E_NOTFOUND)
        return Route::none;
    wchar_t* key{};
    if (FAILED(hr) || FAILED(endpoint->GetId(&key)))
        return Route::unknown;
    const bool match = selected == key;
    CoTaskMemFree(key);
    return match ? Route::selected : Route::other;
}

VolumeState outputVolume(IMMDevice* endpoint) {
    ComPtr<IAudioEndpointVolume> volume;
    BOOL muted{};
    float level{};
    if (FAILED(endpoint->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume)) ||
        FAILED(volume->GetMute(&muted)))
        return VolumeState::unknown;
    if (muted)
        return VolumeState::muted;
    if (FAILED(volume->GetMasterVolumeLevelScalar(&level)))
        return VolumeState::unknown;
    return level > 0 ? VolumeState::audibleLevel : VolumeState::zero;
}
} // namespace

bool sessionsIdle(const wstring& id) {
    return inspectDevice(id).idle();
}

OutputCheck checkOutput(const wstring& id, OutputProbe probe) {
    OutputCheck result;
    if (id.empty())
        return result;
    ComPtr<IMMDevice> endpoint;
    result.state = findEndpoint(id, eRender, endpoint);
    result.sessions = inspectDevice(id);
    if (result.state != OutputState::active)
        return result;
    wchar_t* key{};
    if (FAILED(endpoint->GetId(&key))) {
        result.state = OutputState::unknown;
        return result;
    }
    result.endpointId = key;
    CoTaskMemFree(key);
    result.format = current(endpoint.Get());
    result.volume = outputVolume(endpoint.Get());
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
        result.multimedia = route(enumerator.Get(), eMultimedia, result.endpointId);
        result.communications = route(enumerator.Get(), eCommunications, result.endpointId);
    }
    ComPtr<IAudioMeterInformation> meter;
    float value{};
    if (SUCCEEDED(endpoint->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, &meter)) &&
        SUCCEEDED(meter->GetPeakValue(&value)))
        result.peak = value > 0 ? Peak::signal : Peak::quiet;
    // Take the session and meter snapshot before creating our own short-lived stream.
    if (probe == OutputProbe::silentPlayback && canCheckPlayback(result, readAsio().state))
        result.progress = checkPlayback(endpoint.Get());
    return result;
}

EndpointInfo probeEndpoint(const wstring& id, bool input, bool includeFormats) {
    EndpointInfo info;
    ComPtr<IMMDevice> device;
    if (findEndpoint(id, input ? eCapture : eRender, device) != OutputState::active)
        return info;
    wchar_t* key{};
    if (FAILED(device->GetId(&key)))
        return info;
    info.id = key;
    info.owner = id;
    info.input = input;
    CoTaskMemFree(key);
    if (!includeFormats)
        return info;
    const auto format = current(device.Get());
    ComPtr<IAudioClient> client;
    if (format.channels < 1 || format.channels > 2 ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)))
        return info;
    for (int rate : rates) {
        for (int depth : depths) {
            for (int container : {depth, 32}) {
                auto fmt = pcm(rate, depth, container, format.channels);
                // Probe driver candidates. The current shared mixer cannot enumerate new defaults.
                auto hr = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &fmt.Format, nullptr);
                if (hr != S_OK && depth == container) {
                    fmt.Format.wFormatTag = WAVE_FORMAT_PCM;
                    fmt.Format.cbSize = 0;
                    hr = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &fmt.Format, nullptr);
                }
                if (hr == S_OK) {
                    info.formats.push_back(fmt);
                    break;
                }
                if (depth != 24)
                    break;
            }
        }
    }
    return info;
}

Endpoint::~Endpoint() {
    if (listener)
        volume->UnregisterControlChangeNotify(listener.Get());
}

void Endpoint::bind(EndpointInfo info, IAudioEndpointVolumeCallback* callback) {
    if (listener)
        volume->UnregisterControlChangeNotify(listener.Get());
    listener.Reset();
    volume.Reset();
    device.Reset();
    meter.Reset();
    channels = meterChannels = 0;
    hardwareMeter = muted = false;
    gain = levels[0] = levels[1] = 0;
    format = {};
    endpointId = std::move(info.id);
    owner = std::move(info.owner);
    input = info.input;
    formats.clear();
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (endpointId.empty() ||
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) ||
        FAILED(enumerator->GetDevice(endpointId.c_str(), &device)))
        return;
    DWORD state{};
    ComPtr<IMMEndpoint> endpoint;
    EDataFlow flow{};
    if (FAILED(device->GetState(&state)) || state != DEVICE_STATE_ACTIVE ||
        matchEndpoint(device.Get(), owner) != Match::target || FAILED(device.As(&endpoint)) ||
        FAILED(endpoint->GetDataFlow(&flow)) || flow != (input ? eCapture : eRender)) {
        device.Reset();
        return;
    }
    formats = std::move(info.formats);
    device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume);
    device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, &meter);
    if (volume)
        volume->GetChannelCount(&channels);
    if (meter &&
        (FAILED(meter->GetMeteringChannelCount(&meterChannels)) || !meterChannels || meterChannels > 32))
        meter.Reset();
    // The software peak meter returns silence when playback bypasses the Windows mixer.
    DWORD support{};
    hardwareMeter = meter && SUCCEEDED(meter->QueryHardwareSupport(&support)) &&
                    (support & ENDPOINT_HARDWARE_SUPPORT_METER);
    if (volume && callback && SUCCEEDED(volume->RegisterControlChangeNotify(callback)))
        listener = callback;
    refresh();
}

Format Endpoint::choice(int rate, int bits) const {
    Format best{};
    int distance = INT_MAX;
    for (const auto& fmt : formats) {
        const Format candidate{int(fmt.Format.nSamplesPerSec), fmt.Samples.wValidBitsPerSample,
                               fmt.Format.nChannels};
        if ((rate && rate != candidate.rate) || (bits && bits != candidate.bits))
            continue;
        const int delta = rate ? std::abs(candidate.bits - format.bits) : std::abs(candidate.rate - format.rate);
        if (delta < distance || (delta == distance && candidate.bits > best.bits)) {
            best = candidate;
            distance = delta;
        }
    }
    return best;
}

HRESULT Endpoint::apply(int rate, int bits) {
    // The policy API resolves a string again. Check the live owner immediately
    // before submitting it, even if the hotplug notification has not arrived.
    ComPtr<IMMDevice> live;
    if (!active() || findEndpoint(owner, input ? eCapture : eRender, live) != OutputState::active)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    wchar_t* key{};
    if (FAILED(live->GetId(&key)))
        return AUDCLNT_E_DEVICE_INVALIDATED;
    const bool same = key && endpointId == key;
    CoTaskMemFree(key);
    if (!same)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    for (auto& fmt : formats) {
        if (int(fmt.Format.nSamplesPerSec) != rate || fmt.Samples.wValidBitsPerSample != bits)
            continue;
        ComPtr<Policy> policy;
        auto hr = CoCreateInstance(__uuidof(PolicyClient), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy));
        if (FAILED(hr))
            return hr;
        hr = policy->SetDeviceFormat(endpointId.c_str(), &fmt.Format, nullptr);
        if (FAILED(hr))
            return hr;
        refresh();
        return format.rate == rate && format.bits == bits ? S_OK : S_FALSE;
    }
    return AUDCLNT_E_UNSUPPORTED_FORMAT;
}

bool Endpoint::refresh() {
    const auto before = format;
    format = current(device.Get());
    return refreshVolume() || before != format;
}

bool Endpoint::refreshVolume() {
    float old = gain, left = levels[0], right = levels[1];
    bool wasMuted = muted;
    if (volume) {
        BOOL state{};
        volume->GetMasterVolumeLevelScalar(&gain);
        if (SUCCEEDED(volume->GetMute(&state)))
            muted = state != FALSE;
        for (UINT i = 0; i < std::min(channels, 2u); ++i)
            volume->GetChannelVolumeLevelScalar(i, &levels[i]);
    }
    return old != gain || muted != wasMuted || left != levels[0] || right != levels[1];
}

bool Endpoint::setVolume(float scalar, int channel) {
    if (!volume)
        return false;
    scalar = std::clamp(scalar, 0.0f, 1.0f);
    auto hr = channel < 0 ? volume->SetMasterVolumeLevelScalar(scalar, nullptr)
                          : volume->SetChannelVolumeLevelScalar(channel, scalar, nullptr);
    if (FAILED(hr))
        return false;
    refreshVolume();
    return true;
}

bool Endpoint::mute() {
    if (!volume || FAILED(volume->SetMute(!muted, nullptr)))
        return false;
    refreshVolume();
    return true;
}

HRESULT Endpoint::peaks(float* values) {
    float channelsNow[32]{};
    if (!meter)
        return E_NOINTERFACE;
    auto hr = meter->GetChannelsPeakValues(meterChannels, channelsNow);
    if (FAILED(hr))
        return hr;
    values[0] = channelsNow[0];
    values[1] = channelsNow[meterChannels > 1 ? 1 : 0];
    return S_OK;
}
} // namespace deck
