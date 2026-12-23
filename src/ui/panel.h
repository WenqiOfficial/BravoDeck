#pragma once
#include "audio/endpoint.h"
#include "devices/recovery.h"
#include "drivers/bravo.h"
#include <chrono>

namespace deck {
constexpr int width = 576, height = 542;
enum class Page
{
    mixer,
    settings,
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
enum class Action
{
    minimize,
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
    restart,
    cycle,
    startup,
    automatic,
    online,
    offline,
    vendor,
    sound,
    exit
};
struct Control {
    RECT rect{};
    Action action{};
    int value{};
    bool enabled{};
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
RECT scaled(RECT area, UINT dpi);

struct Panel {
    HWND window{};
    UINT dpi{96};
    std::vector<Device> hardware;
    Device selected;
    Endpoint audio;
    bool input{}, capture{}, startup{}, automatic{}, reducedMotion{};
    Asio asio;
    wstring version;
    Page page{Page::mixer};
    HANDLE process{};
    Job job{};
    wstring message;
    bool error{};
    std::vector<Control> controls;
    int hover{-1}, pressed{-1}, focus{-1};
    int listOffset{};
    int startY{};
    float startGain{};
    MeterFlip flip;
    bool meterFailed{};
    float meter[2]{}, peak[2]{};
    ULONGLONG hold[2]{};
    float knob{};
    DialBitmap dialBitmap;
    ULONGLONG animStart{}, pageStart{};

    void scan(const wstring& device = {});
    void change(Page target);
    void notify(const wstring& text, bool failed = false);
    void animate();
    void command(Control control);
    void refresh();
    bool asioOutput() const;
    bool showMeter() const { return !meterFailed && audio.metered(asioOutput()); }
    void resetMeter(bool failed = false);
    void tickMeter();
    void pollJob();
    void gain(float value, int channel = -1);
    int hit(int x, int y) const;
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
};

void paint(Panel& panel, HDC output, const RECT& dirty);
int exportPanel(const wchar_t* file);
} // namespace deck
