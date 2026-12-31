#include "diagnostics.h"
#include "audio/playback.h"
#include "recovery_policy.h"

namespace deck {
namespace {
PCWSTR routeText(Route route) {
    switch (route) {
    case Route::selected: return L"本设备";
    case Route::other: return L"其他设备";
    case Route::none: return L"未设置";
    default: return L"未知";
    }
}

PCWSTR activityText(Activity a) {
    switch (a) {
    case Activity::absent: return L"—";
    case Activity::idle: return L"空闲";
    case Activity::playing: return L"使用中";
    default: return L"未知";
    }
}

PCWSTR volumeText(VolumeState state) {
    switch (state) {
    case VolumeState::muted: return L"已静音";
    case VolumeState::zero: return L"音量为零";
    case VolumeState::audibleLevel: return L"未静音";
    default: return L"未知";
    }
}

PCWSTR outputText(OutputState state) {
    switch (state) {
    case OutputState::active: return L"已就绪";
    case OutputState::inactive: return L"未启用或未连接";
    case OutputState::missing: return L"未找到";
    default: return L"未知";
    }
}

wstring progressText(const PlaybackProgress& check) {
    switch (check.state) {
    case PlaybackState::advancing: return L"时钟正常";
    case PlaybackState::stalled:
        return L"停滞 · " + std::to_wstring(check.elapsedMs) + L" ms · " +
               std::to_wstring(check.bufferFrames) + L" 帧未消耗";
    case PlaybackState::busy: return L"设备被占用";
    case PlaybackState::unknown: return L"无法确认";
    default: return L"未检测";
    }
}

wstring versionText(const wstring& s) {
    if (s.empty() || s.size() > 23 || s.find_first_not_of(L"0123456789.") != wstring::npos ||
        s.front() == L'.' || s.back() == L'.' || s.find(L"..") != wstring::npos)
        return L"未知";
    return s;
}

PCWSTR advice(const Device& device, const OutputCheck& out, int asioState) {
    if (device.id.empty())
        return L"请连接声卡并选择设备。";
    if (device.statusKnown && (device.problem == CM_PROB_DISABLED || device.problem == CM_PROB_HARDWARE_DISABLED))
        return L"设备已停用，请在设备管理器中检查。";
    if (!device.statusKnown || out.state == OutputState::unknown)
        return L"无法读取设备状态，请稍后重试。";
    if (asioState == 4)
        return L"ASIO 播放期间无法检测共享输出。";
    if (out.sessions.recording == Activity::playing)
        return L"恢复设备前请先停止录音。";
    if (asioState < 0 || out.sessions.recording == Activity::unknown || out.sessions.playback == Activity::unknown)
        return L"请关闭音频应用后重新检查。";
    if (asioState != 0)
        return L"请先关闭使用 ASIO 的应用。";
    if (out.state == OutputState::inactive)
        return L"请检查连接并在系统声音设置中启用此设备。";
    if (!device.ready() || out.state == OutputState::missing)
        return L"停止播放和录音后，重启音频接口。";
    if (out.progress.state == PlaybackState::stalled)
        return device.isSk02() ? L"建议重置 USB 端口。操作前请暂停播放并调低耳放音量。" :
                                 L"请停止播放和录音，检查设备连接。";
    if (out.progress.state == PlaybackState::busy)
        return L"请关闭正在独占此设备的应用。";
    if (out.volume == VolumeState::muted || out.volume == VolumeState::zero)
        return L"请先调低耳放音量，再调整系统音量。";
    if (out.multimedia != Route::selected && out.multimedia != Route::unknown)
        return L"此设备不是默认输出，请检查播放器的输出设置。";
    if (out.progress.state == PlaybackState::unknown)
        return L"请稍后重新检查。";
    if (auto reason = testBlocker(out, asioState))
        return reason;
    return L"";
}
} // namespace

PCWSTR testBlocker(const OutputCheck& out, int asioState) {
    if (out.state != OutputState::active || out.endpointId.empty())
        return L"输出设备不可用";
    if (out.format.channels != 2)
        return L"仅支持立体声输出";
    if (asioState != 0)
        return asioState < 0 ? L"无法确认 ASIO 状态" : L"请先关闭使用 ASIO 的应用";
    if (out.progress.state == PlaybackState::stalled)
        return L"播放停滞，请先恢复设备";
    if (out.progress.state == PlaybackState::busy)
        return L"请关闭正在独占此设备的应用";
    if (out.sessions.recording == Activity::playing)
        return L"请先停止录音";
    if (!canCheckPlayback(out, asioState))
        return L"无法确认播放或录音状态";
    if (out.volume == VolumeState::muted)
        return L"系统已静音";
    if (out.volume == VolumeState::zero)
        return L"系统音量为零";
    if (out.volume == VolumeState::unknown)
        return L"无法读取系统音量";
    return nullptr;
}

Diagnosis diagnose(const Device& device, OutputCheck output, const Asio& asio, const wstring& driver, bool offline) {
    Diagnosis d;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t clock[16]{};
    swprintf_s(clock, L"%02u:%02u:%02u", now.wHour, now.wMinute, now.wSecond);
    d.time = clock;
    d.output = std::move(output);
    auto& out = d.output;
    d.asioState = asio.state;
    // A change of ownership invalidates the preceding shared-mode observation.
    if (!outputReady(device, out.state) || !canCheckPlayback(out, asio.state))
        out.progress = {};
    d.stalled = out.progress.state == PlaybackState::stalled;
    d.ready = outputReady(device, out.state) && !d.stalled;
    d.volumeBlocked = d.ready && !asio.running() &&
                      (out.volume == VolumeState::muted || out.volume == VolumeState::zero);
    if (device.id.empty())
        d.headline = offline ? L"所选设备已断开" : L"未选择设备";
    else if (!device.statusKnown)
        d.headline = L"设备状态未知";
    else if (device.problem)
        d.headline = L"Windows 设备错误 " + std::to_wstring(device.problem);
    else if (!device.started)
        d.headline = L"设备尚未启动";
    else if (d.stalled)
        d.headline = L"播放停滞";
    else if (d.volumeBlocked)
        d.headline = out.volume == VolumeState::muted ? L"Windows 输出已静音" : L"Windows 输出音量为零";
    else if (out.progress.state == PlaybackState::unknown)
        d.headline = L"无法确认播放进度";
    else if (out.progress.state == PlaybackState::busy)
        d.headline = L"共享输出被占用";
    else
        d.headline = wstring(L"输出设备") + outputText(out.state);
    d.advice = advice(device, out, asio.state);
    const auto& fmt = out.format;
    d.format = fmt.rate > 0 && fmt.bits > 0 ? std::to_wstring(fmt.rate) + L" Hz / " +
               std::to_wstring(fmt.bits) + L" bit" : L"未知";
    d.route = wstring(routeText(out.multimedia)) + L" / " + routeText(out.communications);
    d.sessions = wstring(activityText(out.sessions.playback)) + L" / " + activityText(out.sessions.recording);
    const auto peak = asio.running() ? L"不适用" : out.peak == Peak::signal ? L"有信号" :
                      out.peak == Peak::quiet ? L"峰值为零" : L"未知";
    d.signal = wstring(volumeText(out.volume)) + L" / " + peak;
    d.asio = asio.summary();
    d.progress = progressText(out.progress);

    // Only publish recognized model labels, bounded version numbers and derived states.
    // Never include friendly names, raw IDs, registry paths or host process details.
    d.report = {
        {L"BravoDeck", APP_VERSION L" / Windows x64"},
        {L"设备", device.id.empty() ? (offline ? L"已断开" : L"未选择") :
                                    device.isSk02() ? L"Fosi Audio SK02" : L"USB Audio"},
        {L"WDM / ASIO", versionText(device.version) + L" / " + versionText(driver)},
        {L"设备状态", d.headline},
        {L"Windows 共享格式", d.format},
        {L"默认输出 / 通信输出", d.route},
        {L"播放 / 录音会话", d.sessions},
        {L"系统音量 / 电平", d.signal},
        {L"共享播放进度", d.progress},
        {L"ASIO 驱动（全局）", d.asio}
    };
    return d;
}

wstring Diagnosis::text() const {
    wstring result;
    for (const auto& line : report)
        result += wstring(line.label) + L"    " + line.value + L"\r\n";
    return result;
}
namespace {
RecoveryReading reading(const Device& device, const Diagnosis& d) {
    RecoveryReading r;
    if (d.time.empty())
        return r;
    r.time = d.time;
    const auto& out = d.output;
    if (!outputReady(device, out.state)) {
        r.connection = device.id.empty() ? L"已断开" :
                       !device.statusKnown || out.state == OutputState::unknown ? L"未知" : L"未就绪";
        return r;
    }
    r.connection = L"已连接";
    r.format = d.format;
    r.progress = out.progress.state;
    switch (r.progress) {
    case PlaybackState::advancing: r.clock = L"正常"; break;
    case PlaybackState::stalled: r.clock = L"停滞"; break;
    case PlaybackState::busy: r.clock = L"独占中"; break;
    default:
        r.clock = d.asioState > 0 ? L"ASIO 占用" :
                  out.sessions.recording == Activity::playing ? L"录音中" : L"未确认";
    }
    return r;
}
} // namespace

void RecoveryReview::begin(const Device& device, RecoveryMode operation, const Diagnosis& d) {
    *this = {};
    if (device.id.empty())
        return;
    target = device.id;
    mode = operation;
    stage = ReviewStage::reconnecting;
    before = reading(device, d);
    headline = L"正在重新连接…";
}

bool RecoveryReview::check(const wstring& selection, DWORD result) {
    if (stage != ReviewStage::reconnecting && stage != ReviewStage::done)
        return false;
    if (!sameDevice(target, selection) ||
        (result != ERROR_SUCCESS && result != playbackStalled && result != playbackUnverified)) {
        *this = {};
        return false;
    }
    stage = ReviewStage::checking;
    after = {};
    headline = L"正在复查播放时钟…";
    advice = nullptr;
    return true;
}

void RecoveryReview::finish(const wstring& selection, const Device& device, const Diagnosis& d) {
    if (stage != ReviewStage::checking)
        return;
    if (!sameDevice(target, selection) || (!device.id.empty() && !sameDevice(target, device.id))) {
        *this = {};
        return;
    }
    stage = ReviewStage::done;
    after = reading(device, d);
    const auto& out = d.output;
    if (d.time.empty()) {
        headline = L"复查未完成";
        advice = L"请稍后重新检查。";
    } else if (!outputReady(device, out.state)) {
        headline = device.id.empty() ? L"所选设备已断开" : L"输出尚未就绪";
        advice = L"请检查设备连接，待设备就绪后重新检查。";
    } else if (after.progress == PlaybackState::advancing) {
        headline = before.progress == PlaybackState::stalled ? L"播放时钟已恢复" : L"播放时钟正常";
        advice = d.volumeBlocked ? L"Windows 输出已静音或音量为零，请检查系统音量。" :
                 out.multimedia == Route::other ? L"请确认播放器已选择此设备。" :
                 L"请继续播放，确认声音是否正常。";
    } else if (after.progress == PlaybackState::stalled) {
        headline = before.progress == PlaybackState::stalled ? L"播放时钟仍停滞" : L"播放时钟停滞";
        advice = mode == RecoveryMode::restart && device.isSk02() ?
                 L"请停止播放和录音，调低耳放音量，再手动重置 USB 端口。" :
                 L"请检查 USB 接线和接口，再重新检查。";
    } else {
        headline = L"已连接，时钟待确认";
        advice = d.asioState > 0 ? L"请关闭使用 ASIO 的应用后重新检查。" :
                 out.sessions.recording == Activity::playing ? L"请停止录音后重新检查。" :
                 after.progress == PlaybackState::busy ? L"请关闭独占设备的应用后重新检查。" :
                 L"请稍后重新检查。";
    }
}
} // namespace deck
