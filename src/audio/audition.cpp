#include "audition.h"
#include "devices/diagnostics.h"
#include <audioclient.h>
#include <algorithm>
#include <cmath>
#include <ks.h>
#include <ksmedia.h>
#include <memory>
#include <numbers>

namespace deck {
void toneSamples(float* stereo, unsigned start, unsigned count, unsigned rate, Side side) {
    const auto total = toneFrames(rate);
    const auto ramp = std::max(1u, rate * 30 / 1000);
    for (unsigned i = 0; i < count; ++i) {
        const unsigned frame = start + i;
        float value = 0.f;
        if (frame < total) {
            const auto envelope = double(std::min({frame, total - frame - 1, ramp})) / ramp;
            value = float(std::sin(2. * std::numbers::pi * 500. * frame / rate) * envelope / 64.);
        }
        stereo[2 * i] = side == Side::left ? value : 0.f;
        stereo[2 * i + 1] = side == Side::right ? value : 0.f;
    }
}

namespace {
bool supported(const WAVEFORMATEX& fmt) {
    if (fmt.nChannels != 2 || fmt.wBitsPerSample != 32 || fmt.nBlockAlign != 8 ||
        fmt.nSamplesPerSec < 8000 || fmt.nSamplesPerSec > 768000)
        return false;
    if (fmt.wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
        return true;
    if (fmt.wFormatTag != WAVE_FORMAT_EXTENSIBLE ||
        fmt.cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX))
        return false;
    const auto& ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(fmt);
    return ext.SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT &&
           (!ext.dwChannelMask || ext.dwChannelMask == KSAUDIO_SPEAKER_STEREO);
}

HRESULT render(IAudioClient* client, const Audition& test) {
    WAVEFORMATEX* raw{};
    auto hr = client->GetMixFormat(&raw);
    if (FAILED(hr))
        return hr;
    std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> fmt(raw, CoTaskMemFree);
    if (!supported(*fmt))
        return AUDCLNT_E_UNSUPPORTED_FORMAT;
    if (test.stop)
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    if (FAILED(hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_NOPERSIST,
                                       600000, 0, fmt.get(), nullptr)))
        return hr;
    UINT32 capacity{};
    ComPtr<IAudioRenderClient> sink;
    if (FAILED(hr = client->GetBufferSize(&capacity)) ||
        FAILED(hr = client->GetService(IID_PPV_ARGS(&sink))))
        return hr;
    const auto rate = fmt->nSamplesPerSec;
    const auto total = toneFrames(rate);
    const auto deadline = GetTickCount64() + 2500;
    UINT32 sent = 0;
    bool started = false;
    while (!test.stop) {
        if (GetTickCount64() >= deadline) {
            hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            break;
        }
        UINT32 queued{};
        if (FAILED(hr = client->GetCurrentPadding(&queued)))
            break;
        if (queued > capacity) {
            hr = E_UNEXPECTED;
            break;
        }
        if (sent == total && !queued)
            break;
        const auto count = std::min<UINT32>(capacity - queued, total - sent);
        if (count) {
            BYTE* frames{};
            if (FAILED(hr = sink->GetBuffer(count, &frames)))
                break;
            toneSamples(reinterpret_cast<float*>(frames), sent, count, rate, test.side);
            if (FAILED(hr = sink->ReleaseBuffer(count, 0)))
                break;
            sent += count;
        }
        if (!started && sent) {
            if (test.stop || FAILED(hr = client->Start()))
                break;
            started = true;
        }
        Sleep(8);
    }
    if (started) {
        const auto stopped = client->Stop();
        if (SUCCEEDED(hr) && FAILED(stopped))
            hr = stopped;
    }
    return FAILED(hr) ? hr : test.stop ? HRESULT_FROM_WIN32(ERROR_CANCELLED) : S_OK;
}
} // namespace

HRESULT playTest(const wstring& deviceId, const wstring& endpointId, const Audition& test) {
    if (deviceId.empty() || endpointId.empty() || test.stop)
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    // Never fall back to the default device, even when the selected DAC disappears.
    auto device = selectDevice(devices(), deviceId);
    if (!device.ready())
        return AUDCLNT_E_DEVICE_INVALIDATED;
    const auto out = checkOutput(device.id);
    if (out.endpointId != endpointId)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    if (testBlocker(out, readAsio().state))
        return AUDCLNT_E_DEVICE_IN_USE;
    if (test.stop)
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> endpoint;
    ComPtr<IAudioClient> client;
    auto hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
    if (FAILED(hr) || FAILED(hr = enumerator->GetDevice(endpointId.c_str(), &endpoint)) ||
        FAILED(hr = endpoint->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)))
        return hr;
    return render(client.Get(), test);
}
} // namespace deck
