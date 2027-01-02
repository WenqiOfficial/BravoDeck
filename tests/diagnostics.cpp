#include "audio/audition.h"
#include "audio/playback.h"
#include "devices/diagnostics.h"
#include "devices/history.h"
#include "devices/recovery_policy.h"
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
    CHECK(ready.signal == L"未静音 / 峰值为零" && ready.report.size() == 10);
    CHECK(ready.advice.empty());
    CHECK(ready.text().find(L"Fosi Audio SK02") != wstring::npos);
    CHECK(ready.text().find(L"PRIVATE") == wstring::npos);
    // Reproduce the SK02 after resume: sessions active, full 100 ms buffer,
    // both clocks stationary even though Start and all position calls succeeded.
    out.sessions.playback = Activity::playing;
    CHECK(canCheckPlayback(out, 0) && !status().stalled);
    CHECK(!testBlocker(out, 0) && !out.sessions.idle());
    PlaybackWindow freeze(19200), silent(19200), oneClock(19200), noHardware(19200), partial(19200);
    for (unsigned ms = 0; ms < 1000; ms += 40) {
        CHECK(freeze.sample(ms, 19200, 0, 0) == PlaybackState::unchecked);
        CHECK(oneClock.sample(ms, 19200, 0, ms) == PlaybackState::unchecked);
        CHECK(noHardware.sample(ms, 19200, 0, std::nullopt) == PlaybackState::unchecked);
        CHECK(partial.sample(ms, 19200 - ms, 0, 0) == PlaybackState::unchecked);
    }
    out.progress = {freeze.sample(1016, 19200, 0, 0), 19200, 1016};
    CHECK(out.progress.state == PlaybackState::stalled);
    CHECK(testBlocker(out, 0));
    CHECK(checkedRecoveryResult(out) == playbackStalled && sameStalledOutput(out, out));
    auto recheck = out;
    recheck.endpointId = L"other";
    CHECK(!sameStalledOutput(out, recheck));
    recheck = out;
    recheck.state = OutputState::missing;
    CHECK(!sameStalledOutput(out, recheck) && checkedRecoveryResult(recheck) == ERROR_NOT_READY);
    recheck = out;
    recheck.progress.state = PlaybackState::advancing;
    CHECK(!sameStalledOutput(out, recheck) && checkedRecoveryResult(recheck) == ERROR_SUCCESS);
    for (const auto state : {PlaybackState::unchecked, PlaybackState::busy, PlaybackState::unknown}) {
        recheck.progress.state = state;
        CHECK(checkedRecoveryResult(recheck) == playbackUnverified);
        CHECK(!sameStalledOutput(out, recheck));
    }
    CHECK(!shouldAutoRestart(device, out.state, 0, [](const wstring&) { return true; }));
    CHECK(status().stalled && !status().ready && status().advice.find(L"重置 USB") != wstring::npos);
    CHECK(status().text().find(L"19200 帧未消耗") != wstring::npos);
    // Reconnection and clock progress are independent. Only the explicit
    // review may replace the right column; a passive scan must not erase it.
    RecoveryReview review;
    auto before = status();
    before.time = L"23:59:58";
    review.begin(device, RecoveryMode::restart, before);
    CHECK(review.stage == ReviewStage::reconnecting && review.check(device.id, playbackStalled));
    CHECK(!review.check(device.id));
    review.finish(device.id, device, before);
    CHECK(review.stage == ReviewStage::done && review.after.progress == PlaybackState::stalled);
    CHECK(wstring(review.advice).find(L"重置 USB") != wstring::npos);
    recheck.progress = {PlaybackState::advancing};
    recheck.format = {48000, 24, 2};
    auto passing = diagnose(device, recheck, asio, L"");
    passing.time = L"00:00:01";
    review.finish(device.id, device, passing);
    CHECK(review.after.progress == PlaybackState::stalled);
    CHECK(review.check(device.id));
    review.finish(device.id, device, passing);
    CHECK(wstring(review.headline) == L"播放时钟已恢复" && review.before.time == before.time);
    CHECK(review.after.time == passing.time && review.before.format == ready.format && review.after.format == passing.format);
    CHECK(review.check(device.id));
    review.finish(device.id, {}, diagnose({}, {}, asio, L"", true));
    CHECK(wstring(review.after.connection) == L"已断开" && review.after.format.empty());
    CHECK(review.check(device.id));
    review.finish(device.id, device, passing);
    CHECK(review.before.progress == PlaybackState::stalled && review.after.progress == PlaybackState::advancing);
    auto other = device;
    other.id += L"-second";
    CHECK(review.check(device.id));
    review.finish(device.id, other, passing);
    CHECK(review.stage == ReviewStage::none && review.target.empty());
    review.begin(device, RecoveryMode::restart, ready);
    CHECK(!review.check(other.id) && review.stage == ReviewStage::none);
    for (DWORD error : {ERROR_SUCCESS_REBOOT_REQUIRED, ERROR_CANCELLED, ERROR_NOT_READY, ERROR_ACCESS_DENIED, ERROR_BUSY}) {
        review.begin(device, RecoveryMode::restart, before);
        CHECK(!review.check(device.id, error) && review.stage == ReviewStage::none);
    }
    review.begin(device, RecoveryMode::cycle, ready);
    CHECK(review.check(device.id, playbackUnverified));
    review.finish(device.id, device, before);
    CHECK(wstring(review.advice).find(L"重置 USB") == wstring::npos);
    CHECK(review.check(device.id));
    review.finish(device.id, device, passing);
    CHECK(wstring(review.headline) == L"播放时钟正常");
    for (int reason = 0; reason < 5; ++reason) {
        auto blocked = recheck;
        auto driver = asio;
        if (reason == 0) driver.state = 4;
        if (reason == 1) blocked.sessions.recording = Activity::playing;
        if (reason == 2) blocked.progress.state = PlaybackState::busy;
        if (reason == 3) blocked.sessions.playback = Activity::unknown;
        if (reason == 4) driver.state = -1;
        CHECK(review.check(device.id));
        review.finish(device.id, device, diagnose(device, blocked, driver, L""));
        CHECK(review.after.progress != PlaybackState::advancing && wstring(review.headline) == L"已连接，时钟待确认");
        CHECK(wstring(review.advice).find(L"重新检查") != wstring::npos);
    }
    CHECK(review.check(device.id));
    review.finish(device.id, device, {});
    CHECK(review.stage == ReviewStage::done && review.after.time.empty() && review.check(device.id));
    CHECK(status().text().find(L"PRIVATE") == wstring::npos);
    CHECK(oneClock.sample(1016, 19200, 0, 1016) == PlaybackState::unknown);
    CHECK(noHardware.sample(1016, 19200, 0, std::nullopt) == PlaybackState::unknown);
    CHECK(partial.sample(1016, 15000, 0, 0) == PlaybackState::unknown);
    CHECK(PlaybackWindow(19200).sample(1016, 19200, 0, 0) == PlaybackState::unknown);
    CHECK(PlaybackWindow(19200).sample(40, 19201, 0, 0) == PlaybackState::unknown);
    CHECK(PlaybackWindow(19200).sample(5000, 19200, 0, 0) == PlaybackState::unknown);
    CHECK(silent.sample(0, 19200, 0, 8765) == PlaybackState::unchecked);
    CHECK(silent.sample(45, 11520, 61440, 16445) == PlaybackState::advancing);
    CHECK(PlaybackWindow(4800).sample(40, 3100, 1700, std::nullopt) == PlaybackState::advancing);
    for (int state : {-1, 1, 2, 3, 4}) {
        asio.state = state;
        CHECK(!canCheckPlayback(out, state) && !status().stalled);
    }
    asio.state = 0;
    out.sessions = {Activity::idle, Activity::absent};
    CHECK(testBlocker(out, 0) && canCheckPlayback(out, 0));
    out.progress = {PlaybackState::advancing};
    CHECK(status().ready && !status().stalled && !testBlocker(out, 0));
    for (auto state : {PlaybackState::unknown, PlaybackState::busy}) {
        out.progress = {state};
        CHECK(!status().stalled && status().headline != ready.headline);
        CHECK(status().advice.find(L"重置 USB") == wstring::npos);
        if (state == PlaybackState::busy)
            CHECK(testBlocker(out, 0));
    }
    out.progress = {};
    for (auto activity : {Activity::playing, Activity::unknown}) {
        auto unsafe = out;
        unsafe.sessions.recording = activity;
        CHECK(!canCheckPlayback(unsafe, 0));
    }
    auto unsafe = out;
    unsafe.sessions.playback = Activity::unknown;
    CHECK(!canCheckPlayback(unsafe, 0));
    unsafe = out;
    unsafe.endpointId.clear();
    CHECK(!canCheckPlayback(unsafe, 0));
    CHECK(!diagnose({}, {}, {}, {}).ready);
    const auto unplugged = diagnose({}, {}, {}, {}, true);
    CHECK(!unplugged.ready && unplugged.headline == L"所选设备已断开");
    CHECK(unplugged.text().find(L"未选择") == wstring::npos);
    for (const int state : {-1, 1, 2, 3, 4})
        CHECK(testBlocker(out, state));
    for (auto activity : {Activity::playing, Activity::unknown, Activity::absent}) {
        out.sessions.playback = activity;
        CHECK((testBlocker(out, 0) == nullptr) == (activity == Activity::playing));
        CHECK(status().advice.empty() == (activity == Activity::playing));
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
    CHECK(report.signal.find(L"不适用") != wstring::npos);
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
        const unsigned frames = toneFrames(rate, Side::left);
        CHECK(frames == rate * 8u / 10 && frames == toneFrames(rate, Side::right));
        std::vector<float> left((frames + 3) * 2), right(left.size());
        toneSamples(left.data(), 0, frames + 3, rate, Side::left);
        for (unsigned i = 0; i < frames + 3; i += 257)
            toneSamples(right.data() + 2 * i, i, std::min(257u, frames + 3 - i), rate, Side::right);
        CHECK(left.front() == 0 && left[2 * (frames - 1)] == 0);
        for (unsigned i = 0; i < frames + 3; ++i) {
            CHECK(left[2 * i + 1] == 0 && right[2 * i] == 0);
            CHECK(left[2 * i] == right[2 * i + 1]);
            if (i >= frames)
                CHECK(left[2 * i] == 0);
        }
        const auto total = toneFrames(rate, Side::stereo);
        CHECK(total == frames * 4);
        std::vector<float> stereo(2 * (total + 3), 1.f);
        toneSamples(stereo.data(), 0, total + 3, rate, Side::stereo);
        float chunk[2 * 257], peak[3][2]{};
        for (unsigned i = 0; i < total + 3; i += 257) {
            const auto count = std::min(257u, total + 3 - i);
            toneSamples(chunk, i, count, rate, Side::stereo);
            for (unsigned j = 0; j < count; ++j) {
                const auto frame = i + j;
                for (unsigned c = 0; c < 2; ++c) {
                    const auto sample = chunk[2 * j + c];
                    CHECK(sample == stereo[2 * frame + c] && std::abs(sample) <= 1.f / 64);
                    if (frame < frames)
                        CHECK(sample == left[2 * frame + c]);
                    if (!frame || frame >= total - 1)
                        CHECK(sample == 0);
                    auto& value = peak[std::min(frame / frames, 2u)][c];
                    value = std::max(value, std::abs(sample));
                }
            }
        }
        CHECK(peak[0][0] > .005f && peak[0][1] == 0);
        CHECK(peak[1][0] == 0 && peak[1][1] > .005f);
        CHECK(peak[2][0] > .005f && peak[2][1] > .005f);
    }
    Audition cancelled(Side::left);
    cancelled.stop = true;
    CHECK(playTest(L"mock", L"mock", cancelled) == HRESULT_FROM_WIN32(ERROR_CANCELLED));
    return 0;
}
