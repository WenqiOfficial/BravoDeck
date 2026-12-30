#include "app/tray.h"
#include "ui/motion.h"
#include "ui/placement.h"
#include <cstdio>

using namespace deck;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); return 1; \
} } while (false)

int main() {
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
    CHECK(motion.switchPosition(2200, true) == 1.);
    motion.toggle = 2200;
    CHECK(motion.active() && motion.switchPosition(2200, true) == 0.);
    const double partial = motion.switchPosition(2228, true);
    CHECK(partial > 0. && partial < 1.);
    motion.toggleFrom = partial;
    motion.toggle = 2228;
    CHECK(motion.switchPosition(2228, false) == partial);
    CHECK(motion.switchPosition(2260, false) < partial);
    motion.expire(2228 + PanelMotion::innerMs);
    CHECK(!motion.active() && motion.switchPosition(2400, false) == 0.);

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
