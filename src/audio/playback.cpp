#include "playback.h"
#include "drivers/bravo.h"
#include <audioclient.h>

namespace deck {
namespace {
PlaybackProgress failure(HRESULT hr) {
    return {hr == AUDCLNT_E_DEVICE_IN_USE ? PlaybackState::busy : PlaybackState::unknown};
}
} // namespace

PlaybackProgress checkPlayback(IMMDevice* endpoint) {
    ComPtr<IAudioClient> client;
    auto hr = endpoint->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client);
    if (FAILED(hr))
        return failure(hr);
    WAVEFORMATEX* format{};
    if (FAILED(hr = client->GetMixFormat(&format)))
        return failure(hr);
    // One 100 ms buffer in the current shared mix format. No capture, no volume changes.
    hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_NOPERSIST, 1000000, 0,
                            format, nullptr);
    CoTaskMemFree(format);
    if (FAILED(hr))
        return failure(hr);

    ComPtr<IAudioRenderClient> writer;
    ComPtr<IAudioClock> clock;
    ComPtr<IAudioClock2> hardware;
    UINT32 capacity{};
    if (FAILED(hr = client->GetBufferSize(&capacity)) || !capacity ||
        FAILED(hr = client->GetService(IID_PPV_ARGS(&writer))) ||
        FAILED(hr = client->GetService(IID_PPV_ARGS(&clock))))
        return failure(hr);
    clock.As(&hardware);
    BYTE* data{};
    if (FAILED(hr = writer->GetBuffer(capacity, &data)) ||
        FAILED(hr = writer->ReleaseBuffer(capacity, AUDCLNT_BUFFERFLAGS_SILENT)))
        return failure(hr);
    if (readAsio().state != 0)
        return {PlaybackState::busy};
    if (FAILED(hr = client->Start()))
        return failure(hr);

    PlaybackWindow observation(capacity);
    const auto start = GetTickCount64();
    PlaybackProgress result{PlaybackState::unknown, capacity};
    do {
        UINT32 queued{};
        UINT64 stream{}, device{};
        // A successful HRESULT other than S_OK can still mean an invalid clock reading.
        if (client->GetCurrentPadding(&queued) != S_OK || clock->GetPosition(&stream, nullptr) != S_OK ||
            (hardware && hardware->GetDevicePosition(&device, nullptr) != S_OK)) {
            result.state = PlaybackState::unknown;
            break;
        }
        result.elapsedMs = GetTickCount64() - start;
        result.state = observation.sample(result.elapsedMs, queued, stream,
                                          hardware ? std::optional{device} : std::nullopt);
        if (result.state != PlaybackState::unchecked)
            break;
        Sleep(40);
    } while (true);

    DWORD state{};
    if (FAILED(client->Stop()) || FAILED(endpoint->GetState(&state)) || state != DEVICE_STATE_ACTIVE ||
        readAsio().state != 0)
        return {PlaybackState::unknown};
    return result;
}
} // namespace deck
