#include "diagnostics.h"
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
    case Activity::absent: return L"无端点";
    case Activity::idle: return L"空闲";
    case Activity::playing: return L"活动";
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
    case PlaybackState::advancing: return L"缓冲有消耗，播放时钟前进";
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
        return L"检查 USB 连接，并在顶部选择要诊断的声卡。";
    if (device.statusKnown && (device.problem == CM_PROB_DISABLED || device.problem == CM_PROB_HARDWARE_DISABLED))
        return L"设备已停用。请检查设备管理器和硬件开关。";
    if (!device.statusKnown || out.state == OutputState::unknown)
        return L"状态读取不完整。请稍后刷新，先不要重置设备。";
    if (asioState == 4)
        return L"ASIO 正在播放。请核对播放器输出和耳放音量。";
    if (out.sessions.recording == Activity::playing)
        return L"检测到录音会话。恢复设备前请先停止录音。";
    if (asioState < 0 || out.sessions.recording == Activity::unknown || out.sessions.playback == Activity::unknown)
        return L"无法确认设备是否空闲。请关闭音频程序后重新检查。";
    if (asioState != 0)
        return L"请先释放 ASIO，重新检查后再操作。";
    if (out.state == OutputState::inactive)
        return L"请在系统声音中检查输出是否启用，并确认连接。";
    if (!device.ready() || out.state == OutputState::missing)
        return L"停止播放和录音后先重启音频接口，无效再重置 USB。";
    if (out.progress.state == PlaybackState::stalled)
        return device.isSk02() ? L"暂停播放、调低耳放，在「设备恢复」中重置 USB 端口。" :
                                 L"停止播放和录音后，在「设备恢复」中检查连接。";
    if (out.progress.state == PlaybackState::busy)
        return L"共享输出被占用。请关闭独占播放程序后重新检查。";
    if (out.volume == VolumeState::muted || out.volume == VolumeState::zero)
        return L"请先调低耳放音量，再检查 Windows 静音和音量。";
    if (out.multimedia != Route::selected && out.multimedia != Route::unknown)
        return L"默认输出未指向此设备。请核对系统和播放器输出。";
    if (out.progress.state == PlaybackState::unknown)
        return L"未能确认播放进度，请稍后重新检查。";
    if (out.sessions.playback == Activity::playing)
        return L"有播放会话。若仍无声，请检查声卡输入和耳机连接。";
    if (auto reason = testBlocker(out, asioState))
        return reason;
    return L"系统无法确认耳机是否出声。可在声道试听中核对。";
}
} // namespace

PCWSTR testBlocker(const OutputCheck& out, int asioState) {
    if (out.state != OutputState::active || out.endpointId.empty())
        return L"输出端点不可用";
    if (out.format.channels != 2)
        return L"仅支持立体声输出";
    if (asioState != 0)
        return asioState < 0 ? L"无法确认 ASIO 状态" : L"请先释放 ASIO 音频流";
    if (out.progress.state == PlaybackState::stalled)
        return L"播放停滞，请先恢复设备";
    if (out.progress.state == PlaybackState::busy)
        return L"请先释放独占输出";
    if (out.sessions.playback == Activity::playing || out.sessions.recording == Activity::playing)
        return L"请先停止播放和录音";
    if (!out.sessions.idle() || out.sessions.playback != Activity::idle)
        return L"无法确认设备是否空闲";
    if (out.volume != VolumeState::audibleLevel)
        return out.volume == VolumeState::unknown ? L"无法读取音量" : L"设备已静音或音量为零";
    return nullptr;
}

Diagnosis diagnose(const Device& device, OutputCheck output, const Asio& asio, const wstring& driver) {
    Diagnosis d;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t clock[16]{};
    swprintf_s(clock, L"%02u:%02u:%02u", now.wHour, now.wMinute, now.wSecond);
    d.time = clock;
    d.output = std::move(output);
    auto& out = d.output;
    // A change of ASIO ownership invalidates the preceding shared-mode observation.
    if (asio.state != 0 || !outputReady(device, out.state))
        out.progress = {};
    d.stalled = out.progress.state == PlaybackState::stalled;
    d.ready = outputReady(device, out.state) && !d.stalled;
    d.volumeBlocked = d.ready && !asio.running() &&
                      (out.volume == VolumeState::muted || out.volume == VolumeState::zero);
    if (device.id.empty())
        d.headline = L"未连接或未选择设备";
    else if (!device.statusKnown)
        d.headline = L"设备状态未知";
    else if (device.problem)
        d.headline = L"Windows 设备错误 " + std::to_wstring(device.problem);
    else if (!device.started)
        d.headline = L"设备尚未启动";
    else if (d.stalled)
        d.headline = L"播放停滞 · 时钟未前进";
    else if (d.volumeBlocked)
        d.headline = out.volume == VolumeState::muted ? L"Windows 输出已静音" : L"Windows 输出音量为零";
    else if (out.progress.state == PlaybackState::unknown)
        d.headline = L"端点在线 · 播放进度未确认";
    else if (out.progress.state == PlaybackState::busy)
        d.headline = L"端点在线 · 共享输出被占用";
    else
        d.headline = wstring(L"输出端点") + outputText(out.state);
    d.advice = advice(device, out, asio.state);
    const auto& fmt = out.format;
    d.format = fmt.rate > 0 && fmt.bits > 0 ? std::to_wstring(fmt.rate) + L" Hz / " +
               std::to_wstring(fmt.bits) + L" bit" : L"未知";
    d.route = wstring(routeText(out.multimedia)) + L" / " + routeText(out.communications);
    d.sessions = wstring(activityText(out.sessions.playback)) + L" / " + activityText(out.sessions.recording);
    const auto peak = asio.running() ? L"不判读" : out.peak == Peak::signal ? L"有峰值" :
                      out.peak == Peak::quiet ? L"未见峰值" : L"未知";
    d.signal = wstring(volumeText(out.volume)) + L" / " + peak;
    d.asio = asio.summary();
    d.progress = progressText(out.progress);

    // Only publish recognized model labels, bounded version numbers and derived states.
    // Never include friendly names, raw IDs, registry paths or host process details.
    d.report = {
        {L"BravoDeck", APP_VERSION L" / Windows x64"},
        {L"设备", device.id.empty() ? L"未选择" : device.isSk02() ? L"Fosi Audio SK02" : L"USB Audio"},
        {L"WDM / ASIO", versionText(device.version) + L" / " + versionText(driver)},
        {L"设备状态", d.headline},
        {L"Windows 共享", d.format},
        {L"多媒体 / 通信", d.route},
        {L"播放 / 录音", d.sessions},
        {L"系统音量 / 峰值", d.signal},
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
} // namespace deck
