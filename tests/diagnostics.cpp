#include "audio/audition.h"
#include "devices/diagnostics.h"
#include "devices/history.h"
#include <cfg.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace deck;

// Link the production device code, but never start a recovery process in tests.
HANDLE deck::launch(const wstring&, bool, HWND) { std::abort(); }

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); return 1; \
} } while (false)

int main() {
    Device device;
    device.id = L"USB\\VID_262A&PID_0001&MI_01\\PRIVATE-serial";
    device.name = L"Fosi Audio SK02";
    device.started = device.statusKnown = true;
    device.version = L"2.0.1.7";
    Asio asio;
    asio.installed = true;
    asio.device = L"PRIVATE-host";
    OutputCheck out;
    out.state = OutputState::active;
    out.endpointId = L"PRIVATE-output";
    out.format = {192000, 32, 2};
    out.sessions = {Activity::idle, Activity::absent};
    out.multimedia = Route::selected;
    out.communications = Route::other;
    out.volume = VolumeState::audibleLevel;
    out.peak = Peak::quiet;
    auto status = [&] { return diagnose(device, out, asio, L"1.2.3"); };
    const auto ready = status();
    CHECK(ready.ready && !testBlocker(out, 0));
    CHECK(ready.format == L"192000 Hz / 32 bit" && ready.route == L"本设备 / 其他设备");
    CHECK(ready.signal == L"未静音 / 未见峰值" && ready.report.size() == 9);
    CHECK(ready.text().find(L"Fosi Audio SK02") != wstring::npos);
    CHECK(ready.text().find(L"PRIVATE") == wstring::npos);
    CHECK(!diagnose({}, {}, {}, {}).ready);
    for (const int state : {-1, 1, 2, 3, 4})
        CHECK(testBlocker(out, state));
    for (auto activity : {Activity::playing, Activity::unknown, Activity::absent}) {
        out.sessions.playback = activity;
        CHECK(testBlocker(out, 0) && status().advice != ready.advice);
        out.sessions.playback = Activity::idle;
        out.sessions.recording = activity;
        CHECK((testBlocker(out, 0) == nullptr) == (activity == Activity::absent));
        CHECK(out.sessions.idle() == (activity == Activity::absent));
        out.sessions.recording = Activity::idle;
    }
    for (auto volume : {VolumeState::muted, VolumeState::zero, VolumeState::unknown}) {
        out.volume = volume;
        CHECK(testBlocker(out, 0) && status().advice != ready.advice);
        CHECK(status().volumeBlocked == (volume != VolumeState::unknown));
    }
    out.volume = VolumeState::muted;
    asio.state = 4;
    CHECK(!status().volumeBlocked && status().headline == ready.headline);
    asio.state = 0;
    out.volume = VolumeState::audibleLevel;
    out.format.channels = 6;
    CHECK(testBlocker(out, 0) && status().advice != ready.advice);
    out.format.channels = 2;
    out.multimedia = Route::other;
    CHECK(status().advice.find(L"默认输出") != wstring::npos && !testBlocker(out, 0));
    out.multimedia = Route::selected;
    for (auto state : {OutputState::unknown, OutputState::missing, OutputState::inactive}) {
        out.state = state;
        CHECK(!status().ready && testBlocker(out, 0));
    }
    device.problem = CM_PROB_DISABLED;
    out.state = OutputState::unknown;
    CHECK(status().advice.find(L"停用") != wstring::npos);
    out.state = OutputState::active;
    CHECK(!status().ready);
    device.problem = 0;
    out.endpointId.clear();
    CHECK(testBlocker(out, 0));
    asio.state = 4;
    asio.stream = {96000, 32, 960, 0};
    device.name = L"PRIVATE-user";
    device.version = L"C:\\PRIVATE-path\\driver.sys";
    const auto report = diagnose(device, out, asio, L"1.2\r\nPRIVATE-injected");
    CHECK(report.signal.find(L"不判读") != wstring::npos);
    CHECK(report.text().find(L"PRIVATE") == wstring::npos);
    CHECK(report.text().find(L"未知 / 未知") != wstring::npos);
    CHECK(report.text().find(L"96000 Hz") != wstring::npos);
    wstring preview;
    for (auto& row : report.report)
        preview += wstring(row.label) + L"    " + row.value + L"\r\n";
    CHECK(preview == report.text());

    RecoveryHistory history;
    for (DWORD i = 1; i <= 9; ++i)
        history.prepend({{i, 1}, RecoveryMode::automatic, i});
    CHECK(history.events.size() == 5);
    for (size_t i = 0; i < history.events.size(); ++i)
        CHECK(history.events[i].code == 9 - i && history.events[i].time.dwLowDateTime == 9 - i);

    for (int rate : rates) {
        const unsigned frames = toneFrames(rate);
        CHECK(frames == rate * 7u / 10);
        std::vector<float> left((frames + 3) * 2), right(left.size());
        toneSamples(left.data(), 0, frames + 3, rate, Side::left);
        for (unsigned i = 0; i < frames + 3; i += 257)
            toneSamples(right.data() + 2 * i, i, std::min(257u, frames + 3 - i), rate, Side::right);
        float peak = 0;
        const unsigned ramp = rate * 30 / 1000;
        for (unsigned i = 0; i < frames + 3; ++i) {
            CHECK(left[2 * i + 1] == 0 && right[2 * i] == 0);
            CHECK(left[2 * i] == right[2 * i + 1]);
            const float value = std::abs(left[2 * i]);
            const unsigned scale = i < frames ? std::min({i, frames - i - 1, ramp}) : 0;
            CHECK(value <= float(scale) / ramp / 64);
            peak = std::max(peak, value);
        }
        CHECK(peak > .015f && peak <= 1.f / 64);
    }
    Audition cancelled(Side::left);
    cancelled.stop = true;
    CHECK(playTest(L"mock", L"mock", cancelled) == HRESULT_FROM_WIN32(ERROR_CANCELLED));
    return 0;
}
