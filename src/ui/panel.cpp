#include "panel.h"
#include <algorithm>
#include <audioclient.h>
#include <atomic>
#include <thread>
#include <optional>
#include <dbt.h>
#include <windowsx.h>

namespace deck {
struct DeviceScan {
    std::atomic<bool> ready{};
    std::vector<Device> hardware;
    Device selected;
    EndpointInfo output, input;
    std::optional<OutputCheck> check;
    wstring version;
    HRESULT result{};

    void probe(const DeviceTarget& wanted, bool capture, bool diagnostics, OutputProbe mode) {
        result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(result))
            return;
        hardware = devices();
        selected = wanted.resolve(hardware);
        if (selected.ready()) {
            output = probeEndpoint(selected.id, false, !capture);
            input = probeEndpoint(selected.id, true, capture);
        }
        if (diagnostics)
            check = checkOutput(selected.id, selected.ready() ? mode : OutputProbe::snapshot);
        version = asioVersion();
        CoUninitialize();
    }
};

namespace {
constexpr UINT_PTR monitorTimer = 1, meterTimer = 2, motionTimer = 3, scanTimer = 4, noticeTimer = 5,
                   processTimer = 6, flipTimer = 7, auditionTimer = 8, updateTimer = 9;
constexpr UINT refreshHardware = WM_APP + 12;
constexpr UINT volumeChanged = WM_APP + 13, scanReady = WM_APP + 14;
constexpr UINT defaultChanged = WM_APP + 16;
int logical(int n, UINT dpi) {
    return MulDiv(n, 96, int(dpi));
}
int pixels(int n, UINT dpi) {
    return MulDiv(n, int(dpi), 96);
}

bool motionDisabled() {
    BOOL motion = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0);
    return !motion;
}

class Notifications final : public IMMNotificationClient, public IAudioEndpointVolumeCallback {
    LONG refs{1};
    HWND window;
    HRESULT changed() const {
        PostMessageW(window, refreshHardware, 0, 0);
        return S_OK;
    }

  public:
    explicit Notifications(HWND win) : window(win) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id == __uuidof(IAudioEndpointVolumeCallback))
            *out = static_cast<IAudioEndpointVolumeCallback*>(this);
        else if (id == __uuidof(IMMNotificationClient) || id == IID_IUnknown)
            *out = static_cast<IMMNotificationClient*>(this);
        else
            return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = InterlockedDecrement(&refs);
        if (!n)
            delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return changed(); }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override {
        PostMessageW(window, volumeChanged, 0, 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return changed(); }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return changed(); }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole, LPCWSTR) override {
        if (flow == eRender)
            PostMessageW(window, defaultChanged, 0, 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY key) override {
        return IsEqualPropertyKey(key, PKEY_AudioEngine_DeviceFormat) ? changed() : S_OK;
    }
};

LRESULT CALLBACK dispatch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto p = reinterpret_cast<Panel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        p = static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        p->window = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(p));
    }
    return p ? p->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

bool dragAction(Action action) {
    return action == Action::knob || action == Action::left || action == Action::right;
}

int channel(Action action) {
    return action == Action::left ? 0 : action == Action::right ? 1 : -1;
}

wstring codeText(DWORD code) {
    wchar_t text[32];
    swprintf_s(text, L"  (0x%08lX)", code);
    return text;
}

bool copyText(HWND owner, const wstring& text) {
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    auto memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory)
        return false;
    auto data = GlobalLock(memory);
    if (!data) {
        GlobalFree(memory);
        return false;
    }
    memcpy(data, text.c_str(), bytes);
    GlobalUnlock(memory);
    if (OpenClipboard(owner)) {
        bool transferred = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
        CloseClipboard();
        if (transferred)
            return true;
    }
    GlobalFree(memory);
    return false;
}
} // namespace

RECT scaled(RECT area, UINT dpi) {
    return {pixels(area.left, dpi), pixels(area.top, dpi), pixels(area.right, dpi), pixels(area.bottom, dpi)};
}

void MeterFlip::advance(Clock::time_point now) {
    constexpr double durationMs = 280.;
    const std::chrono::duration<double, std::milli> elapsed = now - last;
    last = now;
    phase = std::clamp(phase + (details ? 1. : -1.) * elapsed.count() / durationMs, 0., 1.);
}

void Panel::hardwareChanged(UINT delay) {
    if (hidden)
        return;
    // Invalidate the old targets immediately, including during debounce.
    changingHardware = true;
    rescan = pending != nullptr;
    cancelTest();
    confirmation = Action::none;
    hover = pressed = focus = {};
    controls.clear();
    if (GetCapture() == window)
        ReleaseCapture();
    resetMeter();
    InvalidateRect(window, nullptr, FALSE);
    if (!SetTimer(window, scanTimer, delay, nullptr))
        scan();
}

void Panel::scan(const wstring& device) {
    if (!device.empty())
        selection.choose(device);
    if (pending) {
        rescan = true;
        return;
    }
    pending = std::make_shared<DeviceScan>();
    KillTimer(window, scanTimer);
    const auto mode = (verifyProgress || diagnosis.stalled) && !test && !process
                          ? OutputProbe::silentPlayback : OutputProbe::snapshot;
    try {
        std::thread([work = pending, hwnd = window, wanted = selection, captureInput = wantInput,
                     diagnostics = page == Page::recovery, mode] {
            work->probe(wanted, captureInput, diagnostics, mode);
            work->ready = true;
            PostMessageW(hwnd, scanReady, 0, 0);
        }).detach();
    } catch (const std::system_error&) {
        pending.reset();
        verifyProgress = false;
        diagnosis = {};
        finishReview();
        retryScan();
        notify(L"无法启动设备扫描", true);
    }
}

void Panel::retryScan() {
    // A dead endpoint can keep failing long after the first rescan.
    const auto now = GetTickCount64();
    if (!pending && now >= retryAfter) {
        retryAfter = now + 7000;
        SetTimer(window, scanTimer, 400, nullptr);
    }
}

void Panel::finishScan() {
    if (!pending || !pending->ready)
        return;
    auto result = std::move(pending);
    if (rescan) {
        rescan = false;
        scan();
        return;
    }
    verifyProgress = false;
    if (FAILED(result->result)) {
        diagnosis = {};
        finishReview();
        retryScan();
        notify(L"音频服务初始化失败", true);
        return;
    }
    changingHardware = false;
    hardware = std::move(result->hardware);
    auto& next = result->selected;
    const bool switched = !sameDevice(selected.id, next.id);
    if (switched && page == Page::levels)
        change(Page::mixer);
    if (switched) {
        cancelTest();
        confirmation = Action::none;
        scenes.reported = false;
    }
    selected = std::move(next);
    if (selection.accept(hardware, selected) && !save(L"Device", selected.id)) {
        selection.saveWhenOnline = true;
        notify(L"设备选择保存失败", true);
    }
    badge = deviceBadge(selection.id, hardware);
    singleAsio = ownsAsio(hardware, selected);
    listOffset = std::clamp(listOffset, 0, std::max(0, int(hardware.size()) - 6));
    capture = !result->input.id.empty();
    const bool previousInput = input;
    // Losing a microphone must not redirect its volume or format controls
    // to the speakers. Stay on input until it returns or the user switches.
    input = wantInput;
    outputActive = !result->output.id.empty();
    auto& info = input ? result->input : result->output;
    const bool sameEndpoint = !switched && previousInput == input && audio.matches(info);
    const bool expected = !info.id.empty();
    audio.bind(std::move(info), volumeCallback.Get());
    if (expected && !audio.active())
        retryScan();
    if (!input)
        outputActive = audio.active();
    else
        capture = audio.active();
    if (!sameEndpoint) {
        flip = {};
        scenes.reported = false;
    }
    motion.dial = 0;
    knob = audio.gain;
    asio = readAsio();
    version = std::move(result->version);
    if (page == Page::recovery && result->check) {
        if (test && (!selected.ready() || testBlocker(*result->check, asio.state) ||
                     diagnosis.output.endpointId != result->check->endpointId))
            cancelTest();
        diagnosis = diagnose(selected, std::move(*result->check), asio, version, offline());
        finishReview();
    }
    lastRefresh = GetTickCount64();
    startup = autoStart();
    automatic = number(settings, L"AutoRecover") != 0;
    if (page == Page::levels && audio.channels < 2)
        change(Page::mixer);
    // Device rows use indices, which may now refer to different instances.
    controls.clear();
    if (!sameEndpoint || !audio.active() || page == Page::selectDevice) {
        hover = pressed = focus = {};
        if (GetCapture() == window)
            ReleaseCapture();
    }
    resetMeter(sameEndpoint && meterFailed);
    InvalidateRect(window, nullptr, FALSE);
}

void Panel::finishReview() {
    if (review.stage != ReviewStage::checking)
        return;
    const bool visible = page == Page::recovery && tab == DiagnosticTab::history;
    if (visible)
        transition(false, 110);
    review.finish(selection.id, selected, diagnosis);
    if (visible) {
        controls.clear();
        hover = pressed = focus = {};
        animate();
    }
}

void Panel::stopMotion() {
    if (motionRunning)
        KillTimer(window, motionTimer);
    motionRunning = false;
    paintCache.dropFrame();
    motion = {};
    knob = audio.gain;
}

void Panel::animate() {
    const auto now = GetTickCount64();
    if (page != Page::mixer || pressed.action == Action::knob)
        knob = audio.gain;
    motion.track(now, knob, audio.gain);
    if (!hover.button)
        motion.hover = 0;
    if (reducedMotion || placement.mini || !motion.active())
        stopMotion();
    else if (!motionRunning) {
        motionRunning = SetTimer(window, motionTimer, 16, nullptr) != 0;
        if (!motionRunning)
            stopMotion();
    }
    InvalidateRect(window, nullptr, FALSE);
}

void Panel::notify(const wstring& text, bool failed) {
    message = text;
    error = failed;
    KillTimer(window, noticeTimer);
    if (!process)
        SetTimer(window, noticeTimer, failed ? 6500 : 3000, nullptr);
    InvalidateRect(window, nullptr, FALSE);
}

void Panel::setMini(bool mini) {
    if (mini == bool(placement.mini))
        return;
    if (mini && (process || test)) {
        if (!process)
            notify(L"请先停止试听");
        return;
    }
    if (page != Page::mixer)
        change(Page::mixer);
    placement.mini = mini;
    if (GetCapture() == window)
        ReleaseCapture();
    controls.clear();
    pressed = hover = focus = {};
    message.clear();
    stopMotion();
    if (mini)
        dialBitmap = {};
    restorePosition();
    savePosition();
}

void Panel::syncUpdateIndicator() {
    if (page == Page::updates && update.working() && !reducedMotion && !hidden)
        SetTimer(window, updateTimer, 64, nullptr);
    else
        KillTimer(window, updateTimer);
}

void Panel::setUpdateState(updates::State state, DWORD remote) {
    const bool visible = page == Page::updates && !hidden;
    if (visible && !motion.page && update.state != state)
        transition(update.busy(), {24, 104, 551, 326});
    update.state = state;
    update.remote = remote;
    if (!visible)
        return;
    // A completed check can replace the check button with a download button.
    // A pending press must never activate the replacement.
    for (auto* id : {&pressed, &hover, &focus})
        if (id->action == Action::checkUpdate || id->action == Action::downloadUpdate ||
            id->action == Action::openRelease)
            *id = {};
    controls.clear();
    syncUpdateIndicator();
    animate();
}

void Panel::change(Page target) {
    if (page != target)
        transition(target == Page::mixer || (page == Page::updates && target == Page::settings));
    if (page == Page::scenes) {
        scenes.closeEdit();
        scenes = {};
    }
    cancelTest();
    verifyProgress = target == Page::recovery;
    confirmation = Action::none;
    diagnosis = {};
    review = {};
    page = target;
    controls.clear();
    hover = pressed = focus = {};
    if (!process)
        message.clear();
    error = false;
    resetMeter();
    if (target == Page::settings) {
        startup = autoStart();
        automatic = number(settings, L"AutoRecover") != 0;
    }
    if (target == Page::updates)
        update.enabled = number(settings, updates::preference) != 0;
    syncUpdateIndicator();
    if (target == Page::recovery) {
        tab = DiagnosticTab::status;
        scan();
    }
    animate();
}

void Panel::gain(float value, int c) {
    if (!canAdjust())
        return;
    const bool muted = audio.muted;
    if (c >= 0 && linked) {
        float old = audio.levels[c];
        if (!audio.setVolume(value, c) || !audio.setVolume(value, 1 - c)) {
            audio.setVolume(old, c);
            notify(L"无法调整声道音量", true);
        }
    } else if (!audio.setVolume(value, c))
        notify(L"无法调整音量", true);
    if (pressed.action == Action::knob && muted == audio.muted) {
        knob = audio.gain;
        const RECT area = scaled(dialArea, dpi);
        InvalidateRect(window, &area, FALSE);
        return;
    }
    if (pressed || reducedMotion)
        knob = audio.gain;
    animate();
}

void Panel::diagnosePage(DiagnosticTab target) {
    if (page != Page::recovery || tab == target)
        return;
    transition(target < tab, 110);
    cancelTest();
    confirmation = Action::none;
    tab = target;
    controls.clear();
    focus = hover = pressed = {};
    if (!process) {
        message.clear();
        error = false;
    }
    if (target == DiagnosticTab::history)
        historyReadable = readHistory(history);
    if (target == DiagnosticTab::listen) {
        verifyProgress = true;
        scan();
    }
}

void Panel::startTest(Side side) {
    if (page != Page::recovery || tab != DiagnosticTab::listen || !diagnosis.ready ||
        process || pending || test || switchingDevice() || testBlocker(diagnosis.output, asio.state))
        return;
    test = std::make_shared<Audition>(side);
    try {
        std::thread([work = test, hwnd = window, id = selected.id, endpoint = diagnosis.output.endpointId] {
            const auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            work->result = FAILED(hr) ? hr : playTest(id, endpoint, *work);
            if (SUCCEEDED(hr))
                CoUninitialize();
            work->done = true;
            PostMessageW(hwnd, auditionFinished, 0, 0);
        }).detach();
        message.clear();
        focus = {{}, Action::stopTest, 0, true};
        SetTimer(window, auditionTimer, reducedMotion ? 100 : 16, nullptr);
    } catch (const std::system_error&) {
        test.reset();
        notify(L"无法开始试听", true);
    }
}

void Panel::cancelTest() {
    if (test) {
        test->stop = true;
        KillTimer(window, auditionTimer);
        InvalidateRect(window, nullptr, FALSE);
    }
}

void Panel::finishTest() {
    if (!test || !test->done)
        return;
    KillTimer(window, auditionTimer);
    const auto work = std::move(test);
    if (page != Page::recovery || tab != DiagnosticTab::listen) {
        InvalidateRect(window, nullptr, FALSE);
        return;
    }
    focus = {{}, Action::audition, int(work->side), true};
    if (work->stop || work->result == HRESULT_FROM_WIN32(ERROR_CANCELLED) || SUCCEEDED(work->result))
        InvalidateRect(window, nullptr, FALSE);
    else if (work->result == AUDCLNT_E_DEVICE_IN_USE)
        notify(L"设备状态已变化，请重新检查", true);
    else if (work->result == AUDCLNT_E_UNSUPPORTED_FORMAT)
        notify(L"当前混音格式不支持试听", true);
    else
        notify(L"试听失败" + codeText(work->result), true);
    if (FAILED(work->result) || pending || diagnosis.output.sessions.playback == Activity::playing)
        scan();
}

void Panel::confirmAction() {
    if (page != Page::recovery || tab != DiagnosticTab::history || review.stage != ReviewStage::none ||
        process || test || pending || switchingDevice())
        return;
    const auto action = confirmation;
    transition(true, action == Action::clearHistory ? 315 : 110);
    confirmation = Action::none;
    controls.clear();
    focus = hover = {};
    if (action == Action::clearHistory) {
        bool cleared = clearHistory();
        historyReadable = readHistory(history);
        notify(cleared ? L"已清空恢复记录" : L"未能清空恢复记录", !cleared);
        return;
    }
    if (selected.id.empty() || (action != Action::restart && action != Action::cycle))
        return;
    const bool cycle = action == Action::cycle;
    RecoveryReview started;
    started.begin(selected, cycle ? RecoveryMode::cycle : RecoveryMode::restart, diagnosis);
    auto args = wstring(cycle ? L"--cycle \"" : L"--restart \"") + selected.id + L"\"";
    process = launch(args, true, window);
    if (process) {
        job = cycle ? Job::cycle : Job::restart;
        if (page == Page::recovery && sameDevice(selection.id, started.target))
            review = std::move(started);
        jobStarted = GetTickCount64();
        SetTimer(window, processTimer, 350, nullptr);
        if (review.stage == ReviewStage::none || tab != DiagnosticTab::history)
            notify(L"正在等待声卡重新连接…");
        else {
            message.clear();
            error = false;
        }
    } else {
        bool cancelled = GetLastError() == ERROR_CANCELLED;
        notify(cancelled ? L"已取消" : L"无法启动设备恢复", !cancelled);
    }
}

void Panel::command(Control c) {
    if (!c.enabled)
        return;
    auto a = c.action;
    int v = c.value;
    if (a == Action::scenes) {
        openScenes(0);
        return;
    }
    if (a >= Action::slot && a <= Action::cancelScene) {
        if (page == Page::scenes)
            sceneAction(a, v);
        return;
    }
    switch (a) {
    case Action::compact:
        setMini(!placement.mini);
        return;
    case Action::pin:
        if (placement.mini) {
            const bool pin = !placement.pinned;
            if (SetWindowPos(window, pin ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) {
                placement.pinned = pin;
                savePosition();
            } else
                notify(L"无法更改置顶状态", true);
        }
        break;
    case Action::close:
    case Action::minimize:
        SendMessageW(window, WM_CLOSE, 0, 0);
        return;
    case Action::exit:
        if (auto tray = FindWindowW(trayClass, nullptr))
            PostMessageW(tray, closeDeck, 0, 0);
        else
            DestroyWindow(window);
        return;
    case Action::back:
        change(page == Page::updates ? Page::settings : Page::mixer);
        break;
    case Action::options:
        change(page == Page::settings ? Page::mixer : Page::settings);
        break;
    case Action::select:
        change(page == Page::selectDevice ? Page::mixer : Page::selectDevice);
        break;
    case Action::device: {
        if (v < 0 || v >= int(hardware.size()) || process || changingHardware)
            break;
        auto id = hardware[v].id;
        wantInput = false;
        if (!sameDevice(id, selected.id)) {
            selected = {};
            singleAsio = false;
            badge.clear();
            audio.bind({});
            knob = 0;
            capture = outputActive = false;
        }
        change(Page::mixer);
        scan(id);
        break;
    }
    case Action::input:
    case Action::output:
        if (switchingDevice() || (a == Action::input ? !capture : !outputActive))
            break;
        if (wantInput != (a == Action::input)) {
            wantInput = a == Action::input;
            scan();
        }
        break;
    case Action::rate:
    case Action::bit: {
        if (!canAdjust())
            break;
        auto fmt = audio.format;
        auto target = a == Action::rate ? audio.choice(v, 0) : audio.choice(0, v);
        if (!target.rate || target == fmt)
            break;
        auto hr = audio.apply(target.rate, target.bits);
        if (FAILED(hr))
            notify(L"格式切换失败，请检查占用或打开系统声音" + codeText(hr), true);
        else if (hr == S_FALSE)
            notify(L"正在切换音频格式…");
        else if (target.rate != fmt.rate && target.bits != fmt.bits)
            notify(L"已匹配 " + std::to_wstring(target.rate) + L" Hz · " + std::to_wstring(target.bits) + L" bit");
        SetTimer(window, scanTimer, 500, nullptr);
        break;
    }
    case Action::asioBit:
    case Action::buffer:
    case Action::preset: {
        if (!asioTarget())
            break;
        if (!ownsAsio(devices(), selected)) {
            hardwareChanged(100);
            break;
        }
        int bits = a == Action::asioBit ? v : 0;
        int delay = a == Action::buffer ? v : 0;
        if (a == Action::preset) {
            if (v < 0 || v >= int(std::size(presets)))
                return;
            bits = presets[v].bits;
            delay = presets[v].delay;
        }
        switch (setAsio(bits, delay)) {
        case AsioResult::busy:
            notify(L"请先关闭使用 ASIO 的应用", true);
            break;
        case AsioResult::conflict:
            notify(L"ASIO 状态已变化，请核对位深和缓冲", true);
            break;
        case AsioResult::failed:
            notify(L"ASIO 偏好保存失败", true);
            break;
        case AsioResult::saved:
            notify(L"已保存，下次启动 ASIO 时生效");
            break;
        }
        refresh(true);
        break;
    }
    case Action::mute:
        if (canAdjust() && !audio.mute())
            notify(L"设备无法切换静音", true);
        break;
    case Action::levels:
        change(Page::levels);
        break;
    case Action::link:
        linked = !linked;
        break;
    case Action::recovery:
        if (page == Page::recovery)
            diagnosePage(DiagnosticTab::history);
        else
            change(Page::recovery);
        break;
    case Action::diagnosticTab:
        diagnosePage(static_cast<DiagnosticTab>(v));
        break;
    case Action::recoveryOptions:
        if (page == Page::recovery && tab == DiagnosticTab::history && review.stage == ReviewStage::done) {
            transition(true, 110);
            review = {};
            controls.clear();
            focus = hover = pressed = {};
        }
        break;
    case Action::refreshCheck:
        if (page == Page::recovery && !pending && !test && !process) {
            if (tab == DiagnosticTab::history) {
                if (review.stage != ReviewStage::done)
                    break;
                transition(false, 110);
                controls.clear();
                focus = hover = pressed = {};
                if (!review.check(selection.id))
                    break;
            }
            confirmation = Action::none;
            verifyProgress = true;
            scan();
        }
        break;
    case Action::audition:
        startTest(static_cast<Side>(v));
        break;
    case Action::stopTest:
        cancelTest();
        break;
    case Action::copyReport:
        if (page == Page::recovery && tab == DiagnosticTab::report && !pending && !diagnosis.report.empty()) {
            if (copyText(window, diagnosis.text()))
                notify(L"已复制诊断报告");
            else
                notify(L"无法访问剪贴板，请重试", true);
        }
        break;
    case Action::restart:
    case Action::cycle:
    case Action::clearHistory:
        if (page == Page::recovery && tab == DiagnosticTab::history && review.stage == ReviewStage::none &&
            !process && !test && !pending && !switchingDevice()) {
            transition(false, 315);
            confirmation = a;
            controls.clear();
            focus = hover = {};
        }
        break;
    case Action::cancelConfirm:
        transition(true, 315);
        confirmation = Action::none;
        controls.clear();
        focus = hover = {};
        break;
    case Action::confirm:
        confirmAction();
        break;
    case Action::checkUpdate: {
        if (page != Page::updates)
            change(Page::updates);
        if (update.busy())
            break;
        message.clear();
        auto tray = FindWindowW(trayClass, nullptr);
        const bool started = tray && PostMessageW(tray, updates::request, 0, 0);
        setUpdateState(started ? updates::State::checking : updates::State::failed, 0);
        break;
    }
    case Action::autoUpdate:
        if (toggle(updates::preference, !update.enabled)) {
            update.enabled = !update.enabled;
            if (auto tray = FindWindowW(trayClass, nullptr))
                PostMessageW(tray, updates::reschedule, 0, 0);
        } else
            notify(L"无法保存更新设置", true);
        break;
    case Action::downloadUpdate: {
        if (!update.newer() || update.busy() || process || test)
            break;
        auto tray = FindWindowW(trayClass, nullptr);
        const bool started = tray && PostMessageW(tray, updates::fetch, update.remote, 0);
        setUpdateState(started ? updates::State::downloading : updates::State::downloadFailed, update.remote);
        break;
    }
    case Action::openRelease: {
        const auto url = update.releaseUrl();
        if (INT_PTR(ShellExecuteW(window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            notify(L"无法打开 GitHub 发布页", true);
        break;
    }
    case Action::startup:
        if (!setAutoStart(!startup))
            notify(L"开机启动设置失败", true);
        startup = autoStart();
        break;
    case Action::automatic:
        if (!automatic && (switchingDevice() || selected.id.empty() || !save(L"Device", selected.id))) {
            notify(L"请先选择要恢复的设备", true);
            break;
        }
        if (!toggle(L"AutoRecover", !automatic))
            notify(L"恢复设置保存失败", true);
        automatic = number(settings, L"AutoRecover") != 0;
        if (automatic && !startup)
            notify(L"登录时检查还需打开开机启动");
        break;
    case Action::online:
    case Action::offline:
        if (!process) {
            process = setupDriver(a == Action::offline, window);
            if (process) {
                job = Job::install;
                SetTimer(window, processTimer, 400, nullptr);
                notify(a == Action::offline ? L"等待选择与校验驱动包…" : L"正在获取并校验 Fosi 官方驱动…");
            } else
                notify(L"安装程序启动失败", true);
        }
        break;
    case Action::vendor:
        openVendor();
        break;
    case Action::sound:
        openSound();
        break;
    default:
        break;
    }
    animate();
}

void Panel::pollJob() {
    if (!process)
        return;
    auto wait = WaitForSingleObject(process, 0);
    if (wait == WAIT_TIMEOUT) {
        if (jobStarted && GetTickCount64() - jobStarted > 30000) {
            jobStarted = 0;
            notify(L"设备恢复仍在运行，请等待操作结束");
        }
        return;
    }
    DWORD code{};
    if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(process, &code))
        code = GetLastError();
    CloseHandle(process);
    process = nullptr;
    KillTimer(window, processTimer);
    jobStarted = 0;
    bool saved = true;
    if ((job == Job::restart || job == Job::cycle) && code != ERROR_BUSY) {
        saved = recordRecovery(job == Job::restart ? RecoveryMode::restart : RecoveryMode::cycle, code);
        historyReadable = readHistory(history);
    }
    if (hidden) {
        if (auto tray = FindWindowW(trayClass, nullptr))
            PostMessageW(tray, jobFinished, code, !saved);
        DestroyWindow(window);
        return;
    }
    const bool showReview = page == Page::recovery && tab == DiagnosticTab::history &&
                            review.stage == ReviewStage::reconnecting;
    if (showReview)
        transition(false, 110);
    const bool checking = review.stage == ReviewStage::reconnecting && review.check(selection.id, code);
    if (showReview) {
        controls.clear();
        focus = hover = pressed = {};
        animate();
    }
    if (showReview && checking) {
        message.clear();
        error = false;
    } else if (!code)
        notify(job == Job::install ? L"安装完成" : L"输出设备已就绪");
    else if (code == playbackUnverified && job != Job::install)
        notify(L"设备已连接，播放时钟待复查");
    else if (code == ERROR_CANCELLED || code == 1602)
        notify(L"已取消");
    else if (code == playbackStalled && job != Job::install)
        notify(job == Job::cycle ? L"重连后播放仍停滞，请检查接线及 USB 接口" :
                                   L"音频接口已重启，播放仍停滞，请手动重置 USB", true);
    else if (code == ERROR_SUCCESS_REBOOT_REQUIRED) {
        if (job == Job::restart)
            notify(L"需重启 Windows（3010），也可停止播放后重置 USB", true);
        else if (job == Job::cycle)
            notify(L"需重启 Windows 才能完成设备恢复（3010）", true);
        else
            notify(L"请重启 Windows 完成操作");
    } else if (job == Job::install && code == 13)
        notify(L"文件与已验证的官方版本不符，安装已停止", true);
    else if (job == Job::install)
        notify(L"安装失败，可从 Fosi 支持页下载后选本地安装" + codeText(code), true);
    else if (code == ERROR_BUSY)
        notify(L"设备正忙，请等待当前操作完成后再试", true);
    else if (code == ERROR_NOT_READY)
        notify(L"设备连接超时，请检查 USB 连接", true);
    else if (code == ERROR_ACCESS_DENIED)
        notify(L"设备恢复被拒绝，请检查管理员权限", true);
    else if (code == ERROR_NOT_FOUND)
        notify(L"未找到目标设备或端口，请重新连接", true);
    else
        notify(L"设备尚未恢复，请检查 USB 连接" + codeText(code), true);
    if (!saved)
        notify(message.empty() ? L"恢复记录未保存" : message + L" · 记录未保存", true);
    verifyProgress = page == Page::recovery && job != Job::install;
    job = Job::none;
    scan();
}

void Panel::refresh(bool force) {
    const auto now = GetTickCount64();
    const bool reconcile = force || now - lastRefresh >= 7000;
    auto next = readAsio(reconcile ? nullptr : &asio);
    const auto old = audio.format;
    bool changed = false;
    if (reconcile) {
        lastRefresh = now;
        changed = audio.refresh();
        if (old != audio.format)
            scan();
    } else if (!audio.watching())
        changed = audio.refreshVolume();
    if (placement.mini) {
        knob = audio.gain;
        changed = old != audio.format;
    }
    if (next != asio || changed) {
        const bool streamChanged = asio.running() != next.running() || asio.stream != next.stream;
        asio = std::move(next);
        if (test && asio.state != 0)
            cancelTest();
        if (streamChanged)
            resetMeter();
        if (knob != audio.gain)
            animate();
        else
            InvalidateRect(window, nullptr, FALSE);
    }
}

bool Panel::asioOutput() const {
    // BRAVO-HD reports a driver-wide stream, without a USB instance ID.
    return asio.running() && !input && asioTarget();
}

void Panel::setMeterInterval(UINT ms) {
    if (ms == meterInterval)
        return;
    if (!ms)
        KillTimer(window, meterTimer);
    else if (!SetTimer(window, meterTimer, ms, nullptr))
        return;
    meterInterval = ms;
}

void Panel::resetMeter(bool failed) {
    meterFailed = failed;
    const bool direct = asioOutput();
    const bool available = !switchingDevice() && audio.metered(direct);
    flip.details = direct && (!available || failed);
    if (flip.details)
        flip.stream = asio.stream;
    else
        meter = {};
    const bool canFlip = page == Page::mixer && !reducedMotion && (flip.details || showMeter());
    if (canFlip && flip.moving() && SetTimer(window, flipTimer, 15, nullptr)) {
        flip.last = MeterFlip::Clock::now();
    } else {
        KillTimer(window, flipTimer);
        flip.phase = double(flip.details);
    }
    setMeterInterval(!hidden && page == Page::mixer && available ? (failed ? 700 : PeakMeter::activeMs) : 0);
}

void Panel::tickMeter() {
    if (page != Page::mixer || switchingDevice() || !audio.metered(asioOutput()))
        return;
    float sample[2]{};
    auto hr = audio.peaks(sample);
    if (FAILED(hr)) {
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED || hr == AUDCLNT_E_RESOURCES_INVALIDATED ||
            hr == E_INVALIDARG || hr == RPC_E_DISCONNECTED)
            retryScan();
        if (!meterFailed) {
            resetMeter(true);
            InvalidateRect(window, nullptr, FALSE);
        }
        return;
    }
    if (meterFailed) {
        resetMeter();
        InvalidateRect(window, nullptr, FALSE);
    }
    if (meter.update(sample[0], sample[1], PeakMeter::Clock::now()) && !flip.moving()) {
        RECT r = scaled(meterBars, dpi);
        InvalidateRect(window, &r, FALSE);
    }
    setMeterInterval(meter.interval());
}

Control Panel::hit(int x, int y) const {
    for (const auto& control : controls)
        if (control.enabled && PtInRect(&control.rect, {x, y}))
            return control;
    return {};
}

LRESULT Panel::handle(UINT msg, WPARAM wp, LPARAM lp) {
    if (sceneRequest(msg)) {
        if (IsWindowEnabled(window))
            openScenes(msg - showScene);
        return 0;
    }
    int x = logical(GET_X_LPARAM(lp), dpi), y = logical(GET_Y_LPARAM(lp), dpi);
    switch (msg) {
    case WM_CREATE: {
        selection.id = preferred();
        dpi = GetDpiForWindow(window);
        reducedMotion = motionDisabled();
        asio = readAsio();
        SetTimer(window, monitorTimer, 700, nullptr);
        scan();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(window, &ps);
        paint(*this, dc, ps.rcPaint);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return TRUE;
    case WM_SIZE:
        scenes.layoutEdit(dpi);
        break;
    case WM_CTLCOLOREDIT:
        if (scenes.edit && HWND(lp) == scenes.edit) {
            auto dc = HDC(wp);
            SetTextColor(dc, RGB(238, 236, 228));
            SetBkColor(dc, RGB(17, 21, 21));
            SetDCBrushColor(dc, RGB(17, 21, 21));
            return LRESULT(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_CLOSE:
        cancelTest();
        if (!process) {
            DestroyWindow(window);
            return 0;
        }
        hidden = true;
        ShowWindow(window, SW_HIDE);
        stopMotion();
        setMeterInterval(0);
        for (auto id : {monitorTimer, flipTimer, scanTimer, updateTimer})
            KillTimer(window, id);
        pending.reset();
        rescan = false;
        audio.bind({});
        paintCache.clear();
        dialBitmap = {};
        return 0;
    case WM_WINDOWPOSCHANGED:
        if (hidden && (reinterpret_cast<WINDOWPOS*>(lp)->flags & SWP_SHOWWINDOW)) {
            hidden = false;
            syncUpdateIndicator();
            SetTimer(window, monitorTimer, 700, nullptr);
            scan();
        }
        break;
    case WM_SETTINGCHANGE:
        if (wp == SPI_SETWORKAREA && !movingWindow)
            restorePosition();
        if (wp == SPI_SETCLIENTAREAANIMATION) {
            reducedMotion = motionDisabled();
            syncUpdateIndicator();
            if (reducedMotion) {
                stopMotion();
                resetMeter(meterFailed);
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        break;
    case WM_DISPLAYCHANGE:
        if (!movingWindow)
            restorePosition();
        break;
    case WM_ENTERSIZEMOVE:
        movingWindow = true;
        return 0;
    case WM_MOVING: {
        auto& r = *reinterpret_cast<RECT*>(lp);
        if (placement.mini && !(GetKeyState(VK_SHIFT) & 0x8000))
            snapToWorkArea(r, workArea(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST)).rcWork, dpi);
        return TRUE;
    }
    case WM_EXITSIZEMOVE:
        finishMove();
        return 0;
    case WM_DPICHANGED: {
        stopMotion();
        paintCache.clear();
        auto r = reinterpret_cast<RECT*>(lp);
        const auto work = workArea(MonitorFromRect(r, MONITOR_DEFAULTTONEAREST)).rcWork;
        dpi = placement.fitDpi(work, HIWORD(wp));
        const auto bounds = placement.bounds(work, dpi);
        SetWindowPos(window, nullptr, movingWindow ? r->left : bounds.left, movingWindow ? r->top : bounds.top,
                     bounds.right - bounds.left, bounds.bottom - bounds.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_TIMER:
        if (hidden && wp != processTimer)
            return 0;
        switch (wp) {
        case monitorTimer:
            if (test && test->done)
                finishTest();
            refresh();
            break;
        case meterTimer:
            tickMeter();
            break;
        case updateTimer:
            if (page == Page::updates && update.working() && !reducedMotion && !motion.page) {
                const RECT area = scaled(updateLightArea, dpi);
                InvalidateRect(window, &area, FALSE);
            }
            break;
        case auditionTimer:
            if (test && test->done)
                finishTest();
            else if (test && !test->stop && page == Page::recovery && tab == DiagnosticTab::listen) {
                const RECT area = scaled(scoreArea, dpi);
                InvalidateRect(window, &area, FALSE);
            }
            break;
        case flipTimer: {
            if (!flip.moving())
                break;
            flip.advance(MeterFlip::Clock::now());
            if (!flip.moving())
                KillTimer(window, flipTimer);
            RECT area = scaled(meterStrip, dpi);
            InvalidateRect(window, &area, FALSE);
            break;
        }
        case processTimer:
            pollJob();
            break;
        case motionTimer: {
            if (!motionRunning)
                break;
            const auto now = GetTickCount64();
            const bool dialOnly = motion.dial && !motion.hover && !motion.page;
            motion.expire(now);
            if (!motion.page)
                paintCache.dropFrame();
            knob = motion.dial ? motion.position(now) : audio.gain;
            if (!motion.active())
                stopMotion();
            const RECT dial = scaled(dialArea, dpi);
            InvalidateRect(window, dialOnly ? &dial : nullptr, FALSE);
            break;
        }
        case noticeTimer:
            KillTimer(window, noticeTimer);
            message.clear();
            error = false;
            InvalidateRect(window, nullptr, FALSE);
            break;
        case scanTimer:
            KillTimer(window, scanTimer);
            scan();
            break;
        }
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) {
            cancelTest();
            if (confirmation != Action::none)
                command({{}, Action::cancelConfirm, 0, true});
        }
        if (!hidden && wp == PBT_APMRESUMEAUTOMATIC) {
            verifyProgress = page == Page::recovery;
            hardwareChanged(1800);
        }
        return TRUE;
    case WM_DEVICECHANGE:
        if (!hidden && wp == DBT_DEVNODES_CHANGED)
            hardwareChanged(800);
        return TRUE;
    case refreshHardware:
        hardwareChanged(400);
        return 0;
    case defaultChanged:
        if (!hidden && page == Page::recovery)
            SetTimer(window, scanTimer, 400, nullptr);
        return 0;
    case auditionFinished:
        finishTest();
        return 0;
    case scanReady:
        if (!hidden)
            finishScan();
        return 0;
    case volumeChanged:
        if (!hidden && audio.refreshVolume()) {
            if (placement.mini)
                knob = audio.gain;
            else
                animate();
        }
        if (!hidden && page == Page::recovery)
            SetTimer(window, scanTimer, 400, nullptr);
        return 0;
    case updates::result:
        if (update.state == updates::State::checking) {
            setUpdateState(updates::valid(DWORD(wp)) ? updates::State::done : updates::State::failed, DWORD(wp));
        }
        return 0;
    case updates::progress:
        if (updates::valid(DWORD(wp)) && wp > updates::current &&
            lp >= LPARAM(updates::State::done) && lp <= LPARAM(updates::State::downloadFailed)) {
            setUpdateState(updates::State(lp), DWORD(wp));
        }
        return 0;
    case showSetup:
        setMini(false);
        change(Page::settings);
        return 0;
    case showMini:
    case showFull:
        setMini(msg == showMini);
        return 0;
    case WM_MOUSEMOVE: {
        auto id = hit(x, y);
        if (id != hover) {
            hover = id;
            motion.hover = id.button ? GetTickCount64() : 0;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            animate();
        }
        if (pressed) {
            auto a = pressed.action;
            if (a == Action::knob)
                gain(startGain + float(startY - y) / 180);
            else if (dragAction(a))
                gain(float(x - 77) / 384, channel(a));
        }
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, hover ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSELEAVE:
        hover = {};
        animate();
        return 0;
    case WM_LBUTTONDBLCLK:
        // A second press can land on the next step's confirmation or command.
        if (page == Page::scenes || motion.page)
            return 0;
        if (page == Page::mixer && x >= 19 && x < 394 && y >= 67 && y < 246) {
            setMini(!placement.mini);
            return 0;
        }
        [[fallthrough]];
    case WM_LBUTTONDOWN:
        focus = {};
        pressed = hit(x, y);
        if (!pressed) {
            if (y < 48)
                SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, GetMessagePos());
            return 0;
        }
        SetCapture(window);
        startY = y;
        startGain = audio.gain;
        if (auto a = pressed.action; a == Action::left || a == Action::right)
            gain(float(x - 77) / 384, channel(a));
        animate();
        return 0;
    case WM_LBUTTONUP: {
        auto down = pressed;
        pressed = {};
        if (GetCapture() == window)
            ReleaseCapture();
        if (down && down == hit(x, y))
            command(down);
        else
            animate();
        return 0;
    }
    case WM_CAPTURECHANGED:
        pressed = {};
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        int step = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1;
        if (page == Page::selectDevice) {
            listOffset = std::clamp(listOffset - step, 0, std::max(0, int(hardware.size()) - 6));
            controls.clear();
            hover = pressed = focus = {};
            InvalidateRect(window, nullptr, FALSE);
        } else if (hover && dragAction(hover.action)) {
            auto c = channel(hover.action);
            gain((c < 0 ? audio.gain : audio.levels[c]) + step * .01f, c);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == 'M' && (GetKeyState(VK_CONTROL) & 0x8000) && page == Page::mixer) {
            if (!(lp & (1LL << 30)))
                setMini(!placement.mini);
            return 0;
        }
        if (wp == VK_ESCAPE) {
            if (lp & (1LL << 30))
                return 0;
            if (test)
                cancelTest();
            else if (page == Page::scenes && scenes.mode != SceneMode::browse)
                sceneAction(Action::cancelScene);
            else if (confirmation != Action::none)
                command({{}, Action::cancelConfirm, 0, true});
            else if (page == Page::recovery && tab == DiagnosticTab::history && review.stage == ReviewStage::done)
                command({{}, Action::recoveryOptions, 0, true});
            else if (page == Page::mixer)
                SendMessageW(window, WM_CLOSE, 0, 0);
            else
                command({{}, Action::back, 0, true});
        } else {
            auto it = std::find(controls.begin(), controls.end(), focus);
            if (wp == VK_TAB && !controls.empty()) {
                const bool reverse = GetKeyState(VK_SHIFT) < 0;
                for (size_t i = 0; i < controls.size(); ++i) {
                    if (reverse)
                        it = (it == controls.begin() ? controls.end() : it) - 1;
                    else
                        it = it == controls.end() || it + 1 == controls.end() ? controls.begin() : it + 1;
                    if (it->enabled) {
                        focus = *it;
                        break;
                    }
                }
                InvalidateRect(window, nullptr, FALSE);
            } else if (it != controls.end() && it->enabled) {
                if ((wp == VK_SPACE || wp == VK_RETURN) && !(lp & (1LL << 30)))
                    command(*it);
                else if (dragAction(it->action) && wp >= VK_LEFT && wp <= VK_DOWN) {
                    int target = channel(it->action);
                    gain((target < 0 ? audio.gain : audio.levels[target]) +
                             ((wp == VK_UP || wp == VK_RIGHT) ? .01f : -.01f),
                         target);
                }
            }
        }
        return 0;
    case WM_DESTROY:
        scenes.closeEdit();
        cancelTest();
        audio.bind({});
        if (process)
            CloseHandle(process);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wp, lp);
}

int runPanel(UINT request) {
    HANDLE lock = CreateMutexW(nullptr, TRUE, L"Local\\BravoDeck.Panel");
    if (!lock || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (lock)
            CloseHandle(lock);
        return 0;
    }
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = dispatch;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = panelClass;
    RegisterClassW(&wc);
    Panel panel;
    panel.loadPosition(sceneRequest(request) ? showFull : request);
    const auto work = targetWorkArea(panel.placement.display);
    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, panelClass, L"BravoDeck", WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN,
                                work.left, work.top, 1, 1,
                                nullptr, nullptr, instance, &panel);
    if (!hwnd)
        return 1;
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<Notifications> watcher;
    watcher.Attach(new Notifications(hwnd));
    panel.volumeCallback = watcher;
    if (SUCCEEDED(
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))))
        enumerator->RegisterEndpointNotificationCallback(watcher.Get());
    panel.restorePosition();
    if (request == showMini || request == showFull)
        panel.savePosition();
    if (request == showSetup)
        panel.change(Page::settings);
    if (sceneRequest(request))
        panel.openScenes(request - showScene);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (panel.scenes.edit && msg.hwnd == panel.scenes.edit && msg.message == WM_KEYDOWN &&
            (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE || msg.wParam == VK_TAB)) {
            if (msg.wParam == VK_TAB) {
                SetFocus(hwnd);
                panel.focus = {{}, Action::acceptScene, 0, true};
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (!(msg.lParam & (1LL << 30)))
                panel.sceneAction(msg.wParam == VK_RETURN ? Action::acceptScene : Action::cancelScene);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (enumerator)
        enumerator->UnregisterEndpointNotificationCallback(watcher.Get());
    CloseHandle(lock);
    return 0;
}
} // namespace deck
