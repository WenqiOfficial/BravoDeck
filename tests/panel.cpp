#include "app/tray.h"
#include "ui/meter.h"
#include "ui/motion.h"
#include "ui/placement.h"
#include <cstdio>
#include <limits>

using namespace deck;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); return 1; \
} } while (false)

static int checkMeter() {
    using namespace std::chrono_literals;
    using Time = PeakMeter::Clock::time_point;
    constexpr auto t = Time{} + 10s;
    constexpr auto lit = [](int n) { return (1ULL << n) - 1; };
    constexpr auto dot = [](int n) { return 1ULL << (n - 1); };
    PeakMeter m;
    CHECK(!m.update(.001f, -1.f, t) && m.interval() == PeakMeter::idleMs);
    CHECK(!m.update(std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), t));
    CHECK(m.update(.1f, .01f, t) && m.lights(0) == lit(30) && m.lights(1) == lit(15));
    CHECK(!m.update(.1f, .01f, t + 10ms));
    CHECK(m.update(1.2f, .01f, t + 20ms) && m.lights(0) == lit(45) && m.lights(1) == lit(15));
    CHECK(m.interval() == PeakMeter::activeMs);

    // At equal elapsed times neither missed timer messages nor irregular polls
    // should change the result. Only the part after the hold deadline decays.
    m = {};
    CHECK(m.update(1.f, 0.f, t));
    CHECK(!m.update(0.f, 0.f, t + 20ms)); // The dot still occupies the top segment.
    m.update(0.f, 0.f, t + 400ms);
    CHECK(m.lights(0) == (lit(23) | dot(45)) && !m.lights(1));
    m.update(0.f, 0.f, t + 750ms);
    CHECK(m.lights(0) == (lit(3) | dot(45)));
    m.update(0.f, 0.f, t + 800ms);
    CHECK(m.lights(0) == dot(44) && m.interval() == PeakMeter::tailMs);
    m.update(0.f, 0.f, t + 1250ms);
    CHECK(m.lights(0) == dot(30));
    PeakMeter late;
    late.update(1.f, 0.f, t);
    late.update(0.f, 0.f, t + 1250ms);
    CHECK(late.lights(0) == m.lights(0));
    m.update(0.f, 0.f, t + 2250ms);
    CHECK(!m.lights(0) && m.interval() == PeakMeter::idleMs);

    // A new observed peak overtakes the old falling marker and gets a full hold.
    late.update(.1f, .01f, t + 1400ms);
    CHECK(late.lights(0) == lit(30) && late.interval() == PeakMeter::activeMs);
    late.update(0.f, 0.f, t + 2150ms);
    CHECK(late.lights(0) == dot(30) && late.lights(1) == dot(15));
    late.update(0.f, 0.f, t + 20s);
    CHECK(!late.lights(0) && !late.lights(1));

    // Repeated identical readings extend the hold even without repainting.
    m = {};
    m.update(.01f, 1.f, t);
    CHECK(!m.update(.01f, 1.f, t + 500ms));
    m.update(0.f, 0.f, t + 900ms);
    CHECK(m.lights(0) == dot(15) && m.lights(1) == (lit(23) | dot(45)));
    CHECK(m.interval() == PeakMeter::activeMs);
    m = {};
    CHECK(!m.lights(0) && !m.lights(1) && m.interval() == PeakMeter::idleMs);
    return 0;
}

int main() {
    CHECK(checkMeter() == 0);
    PanelMotion motion;
    CHECK(!motion.active() && motion.highlight(1000) == 1. && motion.offset(1000) == 0);
    motion.page = motion.hover = 1000;
    motion.track(1000, 0.f, 1.f);
    CHECK(motion.offset(1000) == 6 && motion.highlight(1000) > 0.);
    const float halfway = motion.position(1068);
    CHECK(halfway == .875f);
    motion.track(1068, halfway, 1.f);
    CHECK(motion.dial == 1000);
    motion.track(1068, halfway, 0.f);
    CHECK(motion.position(1068) == halfway);
    motion.expire(1096);
    CHECK(!motion.hover && motion.page && motion.dial && motion.highlight(1096) == 1.);
    motion.expire(1144);
    CHECK(!motion.page && motion.active() && motion.position(1144) < halfway);
    motion.expire(1204);
    CHECK(!motion.active() && motion.position(1204) == 0.f);
    motion.begin(1500, true, false);
    CHECK(motion.active() && motion.offset(1500) == -6 && motion.phase(1500) == 0.);
    CHECK(motion.phase(1564) == .875 && motion.offset(1564) == -1);
    CHECK(motion.incoming(1510) == 0. && motion.incoming(1550) > 0.);
    motion.begin(1564, false, true);
    CHECK(motion.phase(1564) == 0. && motion.offset(1564) == 0);
    motion.expire(1676);
    CHECK(!motion.active() && motion.phase(1676) == 1.);
    motion.begin(2000, true, false);
    motion.expire(2128);
    CHECK(!motion.active() && motion.offset(2128) == 0);

    const RECT left{-1920, -240, 0, 800}, primary{0, 36, 1920, 1080};
    for (UINT dpi : {96, 120, 144, 192}) {
        Placement pos;
        pos.mini = 1;
        auto r = pos.bounds(left, dpi);
        CHECK(r.right - r.left == MulDiv(miniWidth, dpi, 96));
        CHECK(r.bottom - r.top == MulDiv(miniHeight, dpi, 96));
        const auto threshold = MulDiv(10, dpi, 96);
        OffsetRect(&r, left.right - r.right + threshold, left.bottom - r.bottom - threshold);
        snapToWorkArea(r, left, dpi);
        CHECK(r.right == left.right && r.bottom == left.bottom);
        pos.remember(left, r);
        CHECK(pos.valid() && pos.x == Placement::range && pos.y == Placement::range);
        pos.mini = 0;
        r = pos.bounds(primary, pos.fitDpi(primary, dpi));
        CHECK(r.right == primary.right && r.bottom == primary.bottom);
        CHECK(r.top >= primary.top && r.left >= primary.left);
        OffsetRect(&r, primary.left - r.left + threshold + 1, primary.top - r.top - 1);
        snapToWorkArea(r, primary, dpi);
        CHECK(r.left == primary.left + threshold + 1 && r.top == primary.top);
        pos.remember(primary, {-900, -900, -324, -358});
        CHECK(pos.x == 0 && pos.y == 0);
        const auto restored = pos.bounds(left, pos.fitDpi(left, dpi));
        CHECK(restored.left == left.left && restored.top == left.top);
    }
    Placement corrupt;
    corrupt.x = -1;
    CHECK(!corrupt.valid());
    corrupt = {};
    corrupt.display[CCHDEVICENAME - 1] = L'x';
    CHECK(!corrupt.valid());
    for (const auto rate : rates) {
        const auto fmt = unpackFormat(packFormat({rate, 32, 2}));
        CHECK(fmt.rate == rate && fmt.bits == 32);
    }
    for (DWORD error : {0u, 1u, 259u, 0xc0000005u, 0x40000000u})
        CHECK(!unpackFormat(error).rate);
    CHECK(!packFormat({192000, 0, 2}) && !packFormat({0, 24, 2}));
    Asio driver;
    driver.installed = true;
    for (const auto& preset : presets) {
        driver.bits = preset.bits;
        driver.delay = preset.delay;
        CHECK(presetLabel(driver).find(preset.name) != wstring::npos);
    }
    driver.bits = 32;
    driver.delay = 10;
    CHECK(presetLabel(driver).find(L"日常") != wstring::npos);
    driver.delay = 7;
    CHECK(presetLabel(driver).find(L"自定义") != wstring::npos);
    driver.state = -1;
    CHECK(presetLabel(driver).find(L"7 ms") == wstring::npos);
    return 0;
}
