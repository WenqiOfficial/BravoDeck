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
    std::fill_n(stereo, 2 * count, 0.f);
    const unsigned total = toneFrames(rate, side);
    if (start >= total)
        return;
    const unsigned end = start + std::min(count, total - start);
    auto at = [rate](unsigned step) { return step * chime::stepMs * rate / 1000; };
    for (const auto& note : chime::score) {
        const unsigned first = at(note.start);
        const unsigned last = at(note.start + note.length);
        if (first >= end || last <= start)
            continue;
        // Both solo buttons replay the same opening phrase for level comparison.
        const unsigned channel = noteChannel(note, side);
        const double omega = 2. * std::numbers::pi * 440. * std::exp2((note.key - 69) / 12.) / rate;
        // Leave room for overlapping notes. The mixed peak is tested against 1/64.
        const double gain = note.velocity / (127. * 80.);
        const double attack = 1. / std::max(1u, rate / 125);
        const double release = 1. / std::max(1u, std::min(rate / 6, (last - first) / 2));
        // Absolute phase keeps the result independent of WASAPI block boundaries.
        // A soft electric piano, with a brighter attack and a decaying second partial.
        for (unsigned frame = std::max(start, first); frame < std::min(end, last); ++frame) {
            const auto n = frame - first;
            const double decay = 1. / (1. + 5. * n / rate);
            const double envelope = std::min({1., n * attack, (last - 1 - frame) * release});
            const double wave = std::sin(omega * n);
            const double bell = (1. - 2. * wave * wave) * .24 * decay;
            stereo[2 * (frame - start) + channel] += float(gain * envelope * decay * (wave + bell));
        }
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

HRESULT render(IAudioClient* client, Audition& test) {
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
    const auto total = toneFrames(rate, test.side);
    const auto deadline = GetTickCount64() + auditionMs(test.side) + 1800;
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
        if (queued > capacity || queued > sent) {
            hr = E_UNEXPECTED;
            break;
        }
        test.elapsedMs.store(unsigned(1000ull * (sent - queued) / rate), std::memory_order_relaxed);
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

HRESULT playTest(const wstring& deviceId, const wstring& endpointId, Audition& test) {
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
