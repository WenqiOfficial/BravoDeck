#include "devices/recovery.h"
#include <cstdio>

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
}
