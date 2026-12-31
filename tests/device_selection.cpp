#include "devices/routing.h"
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #x); return 1; } } while (false)

int main() {
    using namespace deck;
    const Device a{L"USB\\VID_262A&PID_0001&MI_01\\AB01", L"SK02"};
    const Device b{L"USB\\VID_262A&PID_0001&MI_01\\AB02", L"SK02"};
    if (!usbInterface(a.id) || !usbInterface(L"usb\\vid_262a&pid_0001&mi_01\\ab01") ||
        usbInterface(L"USB\\VID_262A&PID_0001\\SERIAL&MI_01") || usbInterface(L"USB\\")) {
        std::fprintf(stderr, "Wrong composite USB interface\n");
        return 1;
    }
    if (!matchesBackingDevice(L"{1}.usb\\vid_262a&pid_0001&mi_01\\ab01", a.id) ||
        !matchesBackingDevice(a.id, a.id) || matchesBackingDevice(L"{1}." + b.id, a.id) ||
        matchesBackingDevice(L"OTHER\\" + a.id, a.id) || matchesBackingDevice(a.id + L"0", a.id) ||
        matchesBackingDevice(a.id.substr(0, a.id.size() - 1), a.id) || matchesBackingDevice(L"{1}.", L"")) {
        std::fprintf(stderr, "Wrong backing device match\n");
        return 1;
    }
    struct Case {
        const char* scenario;
        std::vector<Device> attached;
        wstring preferred, expected;
    };
    const Case cases[]{
        {"no hardware", {}, a.id, {}},
        {"first use with one device", {a}, {}, a.id},
        {"ambiguous first use", {a, b}, {}, {}},
        {"preferred device offline", {b}, a.id, {}},
        {"order changed", {b, a}, a.id, a.id},
        {"different PnP casing", {a, b}, L"usb\\vid_262a&pid_0001&mi_01\\ab02", b.id},
        {"incomplete instance", {a}, a.id.substr(0, a.id.size() - 1), {}},
    };
    for (const auto& test : cases) {
        if (selectDevice(test.attached, test.preferred).id != test.expected) {
            std::fprintf(stderr, "Unexpected device selection: %s\n", test.scenario);
            return 1;
        }
    }

    DeviceTarget choice;
    auto scan = [&](std::vector<Device> list, const wstring& expected, bool persist) {
        auto selected = choice.resolve(list);
        return selected.id == expected && choice.accept(list, selected) == persist;
    };
    CHECK(scan({}, {}, false));
    CHECK(scan({a, b}, {}, false));
    CHECK(scan({b}, {}, false)); // Losing one of two must not imply a choice.
    choice.choose(a.id);
    CHECK(scan({b}, {}, false)); // Unplugged before the requested scan finished.
    CHECK(scan({b, a}, a.id, true));
    CHECK(scan({b}, {}, false));
    CHECK(scan({a, b}, a.id, false));
    choice.choose(b.id);
    CHECK(scan({b, a}, b.id, true));
    CHECK(scan({a}, {}, false)); // Even a failed preference save cannot retarget this panel.
    choice = {};
    CHECK(scan({}, {}, false));
    CHECK(scan({a}, a.id, true));
    CHECK(scan({b}, {}, false));

    auto left = a, right = b;
    left.bravoDriver = left.statusKnown = left.started = true;
    right.bravoDriver = right.statusKnown = right.started = true;
    CHECK(ownsAsio({left}, left));
    CHECK(!ownsAsio({right}, left));
    CHECK(!ownsAsio({right, left}, left));
    right.started = false;
    CHECK(!ownsAsio({left, right}, left));
    right.bravoDriver = false;
    CHECK(ownsAsio({right, left}, left));
    CHECK(!ownsAsio({right, left}, right));
    left.statusKnown = false;
    CHECK(!ownsAsio({left}, left));

    left.id += L"&IDENTICAL-SUFFIX";
    right.id += L"&IDENTICAL-SUFFIX";
    CHECK(deviceBadge(left.id, {left, right}) != deviceBadge(right.id, {left, right}));
    CHECK(deviceBadge(left.id, {left, right}) == deviceBadge(left.id, {right, left}));
    CHECK(deviceBadge(a.id, {a, b}) == deviceBadge(L"usb\\vid_262a&pid_0001&mi_01\\ab01", {b, a}));
    CHECK(deviceBadge({}, {a, b}).empty());
    // Same visual code, different instances. Reserve the unplugged device's badge.
    left.id = L"USB\\VID_262A&PID_0001&MI_01\\TEST0";
    right.id = L"USB\\VID_262A&PID_0001&MI_01\\TEST2080";
    const auto tag = deviceBadge(right.id, {left, right});
    CHECK(tag != deviceBadge(left.id, {left, right}));
    CHECK(tag == deviceBadge(right.id, {right, left}));
    CHECK(tag == deviceBadge(right.id, {right}, left.id));
}
