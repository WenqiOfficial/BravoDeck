#pragma once
#include "audio/endpoint.h"
#include "drivers/bravo.h"

namespace deck {
// The one-shot reader returns only rate and depth in its thread exit code.
// Reserve the high nibble so a startup error cannot become a valid format.
constexpr DWORD packFormat(Format fmt) {
    if (fmt.rate < 8000 || fmt.rate > 0xfffff || fmt.bits < 1 || fmt.bits > 64)
        return 0;
    return 0x40000000u | (DWORD(fmt.bits) << 20) | DWORD(fmt.rate);
}
constexpr Format unpackFormat(DWORD code) {
    const Format fmt{int(code & 0xfffff), int((code >> 20) & 0xff), 0};
    return code && code == packFormat(fmt) ? fmt : Format{};
}
inline wstring sharedLabel(Format fmt) {
    if (!fmt.rate)
        return L"共享输出   —";
    return L"共享输出   " + std::to_wstring(fmt.rate) + L" Hz / " + std::to_wstring(fmt.bits) + L" bit";
}
inline wstring presetLabel(const Asio& driver) {
    if (!driver.installed)
        return L"ASIO   未安装";
    if (driver.state < 0 || driver.bits <= 0 || driver.delay <= 0)
        return L"ASIO 预设   —";
    PCWSTR name = L"自定义";
    for (const auto& preset : presets)
        if (driver.bits == preset.bits && driver.delay == preset.delay)
            name = preset.name;
    return wstring(L"ASIO 全局   ") + name + L"   " + std::to_wstring(driver.bits) + L" bit / " +
           std::to_wstring(driver.delay) + L" ms";
}
} // namespace deck
