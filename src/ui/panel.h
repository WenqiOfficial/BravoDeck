#pragma once
#include "audio/endpoint.h"
#include "audio/audition.h"
#include "devices/diagnostics.h"
#include "devices/history.h"
#include "devices/routing.h"
#include "drivers/bravo.h"
#include "placement.h"
#include "motion.h"
#include "meter.h"
#include "app/shortcuts.h"
#include "app/update.h"
#include <chrono>
#include <memory>
#include <map>
#include <tuple>

namespace deck {
enum class Page
{
    mixer,
    scenes,
    settings,
    updates,
    selectDevice,
    recovery,
    levels
};
enum class Job
{
    none,
    restart,
    cycle,
    install
};
enum class DiagnosticTab { status, listen, history, report };
enum class Action
{
    none,
    minimize,
    compact,
    pin,
    close,
    options,
    select,
    device,
    back,
    input,
    output,
    rate,
    bit,
    asioBit,
    buffer,
    preset,
    knob,
    mute,
    levels,
    link,
    left,
    right,
    recovery,
    diagnosticTab,
    refreshCheck,
    recoveryOptions,
    audition,
    stopTest,
    copyReport,
    clearHistory,
    cancelConfirm,
    confirm,
    restart,
    cycle,
    startup,
    automatic,
    checkUpdate,
    autoUpdate,
    downloadUpdate,
    openRelease,
    online,
    offline,
    vendor,
    sound,
    scenes,
    slot,
    sceneItem,
    captureScene,
    renameScene,
    deleteScene,
    importScene,
    exportScene,
    applyScene,
    shortcut,
    bindShortcut,
    acceptScene,
    cancelScene,
    exit
};
struct Control {
    RECT rect{};
    Action action{};
    int value{};
    bool enabled{}, button{};
    explicit operator bool() const { return enabled; }
    bool operator==(const Control& other) const { return action == other.action && value == other.value; }
};

struct DialBitmap {
    int width{}, height{};
    float position{};
    bool lit{}, highlighted{};
    std::vector<DWORD> pixels;
};

struct MeterFlip {
    using Clock = std::chrono::steady_clock;
    Clock::time_point last{};
    AsioStream stream;
    double phase{};
    bool details{};
    bool moving() const { return phase != double(details); }
    void advance(Clock::time_point now);
};

constexpr RECT meterStrip{27, 169, 386, 237};
constexpr RECT meterBars{55, 174, 374, 207};
constexpr RECT dialArea{409, 68, 555, 214};
constexpr RECT scoreArea{24, 120, 552, 389};
constexpr RECT updateLightArea{41, 133, 53, 145};
RECT scaled(RECT area, UINT dpi);
struct DeviceScan;

struct PaintCache {
    HDC dc{};
    HBITMAP strip{};
    std::uint64_t lights[2]{};
    bool barsValid{};
    HBITMAP outgoing{};
    RECT body{};
    void dropFrame();
    std::map<std::tuple<int, int, int>, HFONT> fonts;
    PaintCache() = default;
    PaintCache(const PaintCache&) = delete;
    PaintCache& operator=(const PaintCache&) = delete;
    ~PaintCache();
    void clear();
};

enum class SceneMode { browse, capture, rename, importing, remove, shortcut };
struct ScenePage {
    std::array<Slot, slotCount> slots;
    int index{};
    SceneMode mode{};
    Scene draft;
    Choices selected{true, true, true};
    Results results{};
    bool reported{}, keyConflict{};
    HWND edit{};
    HFONT font{};
    UINT fontDpi{};

    const Slot& current() const { return slots[index]; }
    bool editing() const { return mode == SceneMode::capture || mode == SceneMode::rename; }
    const Scene& shown() const {
        return editing() || mode == SceneMode::importing ? draft : current().scene;
    }
    void closeEdit();
    void layoutEdit(UINT dpi);
};

struct Panel {
    HWND window{};
    UINT dpi{96};
    Placement placement;
    ScenePage scenes;
    updates::View update;
    bool movingWindow{};
    std::vector<Device> hardware;
    Device selected;
    std::shared_ptr<DeviceScan> pending;
    DeviceTarget selection;
    bool changingHardware{}, singleAsio{};
    wstring badge;
    bool rescan{}, wantInput{}, verifyProgress{};
    ComPtr<IAudioEndpointVolumeCallback> volumeCallback;
    ULONGLONG lastRefresh{}, retryAfter{};
    Endpoint audio;
    bool input{}, capture{}, linked{true}, outputActive{}, startup{}, automatic{}, reducedMotion{};
    Asio asio;
    wstring version;
    Page page{Page::mixer};
    HANDLE process{};
    ULONGLONG jobStarted{};
    bool hidden{};
    Job job{};
    DiagnosticTab tab{DiagnosticTab::status};
    Diagnosis diagnosis;
    RecoveryReview review;
    RecoveryHistory history;
    bool historyReadable{};
    Action confirmation{Action::none};
    std::shared_ptr<Audition> test;
    wstring message;
    bool error{};
    std::vector<Control> controls;
    Control hover, pressed, focus;
    int listOffset{};
    int startY{};
    float startGain{};
    MeterFlip flip;
    bool meterFailed{};
    PeakMeter meter;
    UINT meterInterval{};
    float knob{};
    DialBitmap dialBitmap;
    PaintCache paintCache;
    PanelMotion motion;
    bool motionRunning{};

    void scan(const wstring& device = {});
    void hardwareChanged(UINT delay);
    bool switchingDevice() const {
        return changingHardware || (pending && selection.saveWhenOnline && !sameDevice(selection.id, selected.id));
    }
    bool offline() const { return selected.id.empty() && !selection.id.empty() && !switchingDevice(); }
    bool canAdjust() const { return !switchingDevice() && wantInput == input && selected.ready() && audio.active(); }
    bool asioTarget() const { return !switchingDevice() && singleAsio && outputActive; }
    void setMini(bool mini);
    void openScenes(int slot);
    void sceneAction(Action action, int value = 0);
    void loadPosition(UINT request);
    void finishMove();
    void restorePosition();
    void savePosition();
    void retryScan();
    void finishScan();
    void finishReview();
    void change(Page target);
    void syncUpdateIndicator();
    void setUpdateState(updates::State state, DWORD remote);
    void transition(bool back, int top = 50);
    void transition(bool back, RECT bounds);
    void notify(const wstring& text, bool failed = false);
    void animate();
    void stopMotion();
    void command(Control control);
    void diagnosePage(DiagnosticTab target);
    void startTest(Side side);
    void cancelTest();
    void finishTest();
    void confirmAction();
    void refresh(bool force = false);
    bool asioOutput() const;
    bool showMeter() const { return !switchingDevice() && !meterFailed && audio.metered(asioOutput()); }
    void resetMeter(bool failed = false);
    void setMeterInterval(UINT ms);
    void tickMeter();
    void pollJob();
    void gain(float value, int channel = -1);
    Control hit(int x, int y) const;
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
};

void paint(Panel& panel, HDC output, const RECT& dirty);
int exportPanel(const wchar_t* file);
} // namespace deck
