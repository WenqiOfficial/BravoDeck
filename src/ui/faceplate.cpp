#include "panel.h"
#include <algorithm>
#include <cmath>
#include <wincodec.h>

namespace deck {
namespace {
using Color = COLORREF;
constexpr Color orange = RGB(255, 148, 66), amber = RGB(255, 182, 99), green = RGB(146, 222, 144);
constexpr Color face = RGB(43, 46, 50), ink = RGB(14, 16, 18), rim = RGB(71, 75, 79);
constexpr Color paper = RGB(238, 236, 228), sub = RGB(174, 180, 184), dim = RGB(116, 123, 127);
constexpr Color glass = RGB(17, 21, 21);
constexpr Color unlit = RGB(39, 37, 32);
constexpr double rad = 3.14159265358979 / 180.0;
constexpr int dialSide = 144;

Color blend(Color a, Color b, double t) {
    auto mix = [t](int x, int y) { return int(x + (y - x) * t); };
    return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)),
               mix(GetBValue(a), GetBValue(b)));
}

constexpr DWORD dibColor(Color color) {
    return RGB(GetBValue(color), GetGValue(color), GetRValue(color));
}

void renderDial(DialBitmap& dial) {
    const double scale = double(std::min(dial.width, dial.height)) / dialSide;
    const double cx = dial.width * .5, cy = dial.height * .5;
    const Color outline = dial.highlighted ? orange : RGB(15, 16, 18);
    dial.pixels.resize(size_t(dial.width) * dial.height);

    // Keep the coverage transition one physical pixel wide at every DPI.
    auto coverage = [scale](double inside) { return std::clamp(.5 + inside * scale, 0., 1.); };
    for (int row = 0; row < dial.height; ++row) {
        const double y = (row + .5 - cy) / scale;
        const double shade = std::clamp((y + 44.) / 88., 0., 1.);
        const Color surface = blend(RGB(92, 96, 99), RGB(43, 46, 49), shade);
        auto pixels = dial.pixels.data() + row * dial.width;
        for (int col = 0; col < dial.width; ++col) {
            double x = (col + .5 - cx) / scale;
            double distanceSquared = x * x + y * y;
            if (distanceSquared <= 44. * 44.) {
                pixels[col] = dibColor(surface);
                continue;
            }
            if (distanceSquared >= 61. * 61.) {
                pixels[col] = dibColor(face);
                continue;
            }

            double radius = std::sqrt(distanceSquared);
            Color color;
            if (radius > 56.) {
                double shadow = std::sqrt(x * x + (y - 3.) * (y - 3.));
                color = blend(face, ink, coverage(57.5 - shadow));
                color = blend(color, outline, coverage(56.5 - radius));
            } else if (radius > 46.) {
                double bevel = std::clamp((54.5 - radius) / 7., 0., 1.);
                Color metal = blend(RGB(57, 60, 63), RGB(145, 148, 149), bevel);
                color = blend(outline, metal, coverage(54.5 - radius));
                color = blend(color, RGB(24, 27, 30), coverage(46.5 - radius));
            } else {
                color = blend(RGB(24, 27, 30), surface, coverage(44.5 - radius));
            }
            pixels[col] = dibColor(color);
        }
    }

    // Rasterize each rounded mark only within its bounding box.
    auto mark = [&](double position, double start, double end, double thickness, Color color) {
        double angle = (-225. + 270. * position) * rad;
        double dx = std::cos(angle), dy = std::sin(angle);
        double radius = thickness * .5;
        double reach = ((end - start) * .5 + radius) * scale + 1.;
        double middle = (start + end) * .5 * scale;
        int left = std::max(0, int(cx + middle * dx - reach));
        int top = std::max(0, int(cy + middle * dy - reach));
        int right = std::min(dial.width, int(cx + middle * dx + reach));
        int bottom = std::min(dial.height, int(cy + middle * dy + reach));
        for (int row = top; row < bottom; ++row) {
            for (int col = left; col < right; ++col) {
                double x = (col + .5 - cx) / scale;
                double y = (row + .5 - cy) / scale;
                double along = std::clamp(x * dx + y * dy, start, end);
                x -= along * dx;
                y -= along * dy;
                double alpha = coverage(radius - std::sqrt(x * x + y * y));
                auto& pixel = dial.pixels[row * dial.width + col];
                pixel = blend(pixel, dibColor(color), alpha);
            }
        }
    };
    for (int i = 0; i <= 40; ++i) {
        const bool major = i % 4 == 0;
        const bool filled = dial.lit && dial.position > 0 && i <= dial.position * 40;
        const Color lit = major ? amber : orange;
        const Color dark = major ? sub : RGB(105, 113, 120);
        mark(i / 40., major ? 60.5 : 62., major ? 69. : 65.5, major ? 1.9 : 1.2,
             filled ? lit : dark);
    }
    mark(dial.position, 31., 41., 4.2, dial.lit ? orange : dim);
}

wstring khz(int rate) {
    if (rate <= 0)
        return L"—";
    wstring value = std::to_wstring(rate / 1000);
    if (rate % 1000) {
        value += L"." + std::to_wstring(1000 + rate % 1000).substr(1);
        while (value.back() == L'0')
            value.pop_back();
    }
    return value;
}

wstring recoveryResult(DWORD code) {
    switch (code) {
    case ERROR_SUCCESS: return L"输出设备已就绪";
    case playbackStalled: return L"播放仍停滞";
    case playbackUnverified: return L"已连接 · 待复查";
    case ERROR_NOT_READY: return L"设备连接超时";
    case ERROR_NOT_FOUND: return L"未找到设备或端口";
    case ERROR_ACCESS_DENIED: return L"权限不足";
    case ERROR_CANCELLED: return L"已取消";
    case ERROR_SUCCESS_REBOOT_REQUIRED: return L"需重启 Windows · 3010";
    default: return L"错误码  " + std::to_wstring(code);
    }
}

class Face {
    Panel& p;
    HDC dc;
    double hoverAmount;
    int yOffset{};
    void rect(int x, int y, int w, int h, Color c) {
        RECT r{x, y + yOffset, x + w, y + h + yOffset};
        SetDCBrushColor(dc, c);
        FillRect(dc, &r, HBRUSH(GetStockObject(DC_BRUSH)));
    }
    void gradient(int x, int y, int w, int h, Color a, Color b) {
        auto vertex = [](int x, int y, Color color) -> TRIVERTEX {
            return {x,
                    y,
                    COLOR16(GetRValue(color) * 256),
                    COLOR16(GetGValue(color) * 256),
                    COLOR16(GetBValue(color) * 256),
                    0xff00};
        };
        TRIVERTEX v[]{vertex(x, y + yOffset, a), vertex(x + w, y + h + yOffset, b)};
        GRADIENT_RECT g{0, 1};
        GradientFill(dc, v, 2, &g, 1, GRADIENT_FILL_RECT_V);
    }
    void stroke(int x, int y, int endX, int endY, Color c) {
        SetDCPenColor(dc, c);
        MoveToEx(dc, x, y + yOffset, nullptr);
        LineTo(dc, endX, endY + yOffset);
    }
    HFONT typeface(int size, int weight, int family) {
        auto& font = p.paintCache.fonts[{size, weight, family}];
        if (!font) {
            constexpr PCWSTR faces[]{L"Microsoft YaHei UI", L"Consolas", L"Segoe UI", L"Segoe Fluent Icons"};
            font =
                CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, faces[family]);
        }
        return font;
    }
    void text(int x, int y, int w, int h, const wstring& value, int size, Color color,
              UINT alignment = DT_LEFT, int weight = 500, int family = 0) {
        auto previous = SelectObject(dc, typeface(size, weight, family));
        SetTextColor(dc, color);
        RECT r{x, y + yOffset, x + w, y + h + yOffset};
        DrawTextW(dc, value.c_str(), int(value.size()), &r,
                  DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | alignment);
        SelectObject(dc, previous);
    }
    void well(int x, int y, int w, int h, Color inside) {
        rect(x, y + 1, w, h, rim);
        rect(x, y, w, h, ink);
        rect(x + 1, y + 1, w - 2, h - 2, inside);
    }
    void led(int x, int y, Color c, bool on, Color background = glass) {
        // Resolve the small lens at output DPI, including the one-pixel bezel.
        constexpr int size = 12, maxSide = 48;
        const int n = std::clamp(MulDiv(size, p.dpi, 96), 1, maxSide);
        DWORD pixels[maxSide * maxSide];
        const double scale = double(n) / size;
        auto cover = [scale](double d) { return std::clamp(.5 + d * scale, 0., 1.); };
        for (int row = 0; row < n; ++row) {
            const double v = (row + .5) / scale - 6.;
            for (int col = 0; col < n; ++col) {
                const double u = (col + .5) / scale - 6.;
                const double r = std::sqrt(u * u + v * v);
                Color ring = blend(background, v > 2 ? rim : ink, cover(5.4 - r));
                ring = blend(ring, RGB(6, 9, 10), cover(4.6 - r));
                Color lens = on ? blend(c, ink, .32 * (1. - cover(2.4 - r))) : RGB(53, 60, 61);
                if (on)
                    lens = blend(lens, paper, .85 * cover(1. - std::sqrt((u + 1) * (u + 1) + (v + 1) * (v + 1))));
                pixels[row * n + col] = dibColor(blend(ring, lens, cover(3.3 - r)));
            }
        }
        BITMAPINFO info{};
        auto& h = info.bmiHeader;
        h.biSize = sizeof(h);
        h.biWidth = n;
        h.biHeight = -n;
        h.biPlanes = 1;
        h.biBitCount = 32;
        StretchDIBits(dc, x - 6, y + yOffset - 6, size, size, 0, 0, n, n, pixels, &info,
                      DIB_RGB_COLORS, SRCCOPY);
    }
    Control control(Action a, int x, int y, int w, int h, int value = 0, bool enabled = true) {
        p.controls.push_back({{x, y + yOffset, x + w, y + yOffset + h}, a, value, enabled});
        return p.controls.back();
    }
    int button(Action a, int x, int y, int w, int h, int value, bool active, bool enabled, bool secondary) {
        auto id = control(a, x, y, w, h, value, enabled);
        p.controls.back().button = true;
        const bool down = enabled && p.pressed == id;
        const double t = p.hover == id && enabled ? hoverAmount : 0;
        rect(x, y + 1, w, h, RGB(62, 65, 68));
        rect(x, y, w, h, enabled && p.focus == id ? paper : ink);
        if (down)
            gradient(x + 1, y + 1, w - 2, h - 2, RGB(24, 26, 29), RGB(52, 56, 59));
        else if (secondary)
            rect(x + 1, y + 1, w - 2, h - 2, blend(RGB(64, 71, 77), paper, t * .08));
        else if (!enabled)
            rect(x + 1, y + 1, w - 2, h - 2, RGB(40, 43, 46));
        else {
            Color top = active ? RGB(112, 72, 43) : RGB(66, 71, 76);
            Color bottom = active ? RGB(81, 52, 34) : RGB(45, 49, 54);
            gradient(x + 1, y + 1, w - 2, h - 2, blend(top, paper, t * .10), blend(bottom, paper, t * .08));
        }
        Color edge = enabled && !down ? RGB(94, 101, 106) : face;
        if (active && !down)
            edge = secondary ? sub : orange;
        rect(x + 2, y + 1, w - 4, 1, down ? ink : edge);
        if (down)
            rect(x + 2, y + h - 2, w - 4, 1, active ? orange : rim);
        return int(down);
    }
    void key(Action a, int x, int y, int w, int h, const wstring& label, int value = 0, bool active = false,
             bool enabled = true, int family = 0, int size = 14) {
        const bool shared = a == Action::rate || a == Action::bit || a == Action::output;
        const bool preference = a == Action::asioBit || a == Action::buffer;
        const bool secondary = active && ((preference && !enabled) || (shared && p.asioOutput()));
        const int shift = button(a, x, y, w, h, value, active, enabled, secondary);
        text(x + 2, y + shift, w - 4, h, label, size,
             secondary ? paper : !enabled ? dim : active ? amber : paper,
             DT_CENTER, active ? 700 : 500, family);
    }
    void section(int x, int y, int w, const wstring& title, const wstring& value = L"") {
        text(x, y, w, 23, title, 14, paper, DT_LEFT, 700);
        if (!value.empty())
            text(x + 90, y, w - 90, 23, value, 12, sub, DT_RIGHT);
    }
    void header() {
        const int w = p.placement.w();
        gradient(0, 0, w, 49, RGB(53, 57, 61), RGB(37, 40, 44));
        rect(0, 48, w, 1, ink);
        rect(0, 49, w, 1, rim);
        int bars[]{10, 18, 25, 14};
        for (int i = 0; i < 4; ++i)
            rect(20 + i * 6, 24 - bars[i] / 2, 4, bars[i], orange);
        auto icon = [&](Action a, int x, PCWSTR glyph, bool active = false) {
            auto id = control(a, x, 5, 40, 38);
            const bool warm = p.hover == id || p.focus == id || active;
            text(x, 4 + int(p.pressed == id), 40, 40, glyph, 16, warm ? orange : sub, DT_CENTER, 400, 3);
        };
        const bool switching = p.switchingDevice();
        const bool identify = !switching && !p.selected.id.empty() && p.hardware.size() > 1;
        const wstring caption = switching ? L"正在连接…" : p.offline() ? L"已断开  " + p.badge :
                                p.selected.id.empty() ? (p.placement.mini ? L"BravoDeck" : L"选择设备") :
                                identify && p.page == Page::mixer && p.selected.isSk02() ? L"Fosi SK02" :
                                p.selected.name;
        if (p.placement.mini) {
            text(54, 0, identify ? 160 : 220, 48, caption, 16, paper, DT_LEFT, 600);
            if (identify)
                text(214, 0, 56, 48, p.badge, 13, amber, DT_RIGHT, 600, 1);
            icon(Action::pin, 281, p.placement.pinned ? L"\uE77A" : L"\uE718", p.placement.pinned != 0);
            icon(Action::compact, 323, L"\uE740");
            icon(Action::close, 365, L"\uE8BB");
            return;
        }
        text(51, 0, 157, 48, L"BravoDeck", 23, paper, DT_LEFT, 700, 2);
        const int end = p.page == Page::mixer ? 391 : 425;
        auto picker = control(Action::select, 188, 8, end - 188, 32);
        well(188, 9, end - 188, 30, glass);
        const bool stalled = p.page == Page::recovery && p.diagnosis.stalled;
        const bool connected = p.page == Page::recovery ? p.diagnosis.ready : p.audio.active() || p.asioOutput();
        led(203, 24, stalled || switching ? amber : green, connected || stalled || switching);
        text(216, 9, end - 250 - (identify ? 53 : 0), 30, caption, 14,
             p.hover == picker || p.focus == picker ? amber : paper);
        if (identify)
            text(end - 87, 9, 56, 30, p.badge, 13, amber, DT_RIGHT, 600, 1);
        stroke(end - 23, 22, end - 18, 27, sub);
        stroke(end - 18, 27, end - 12, 21, sub);
        if (p.page == Page::mixer)
            icon(Action::compact, 401, L"\uE73F");
        icon(Action::options, 443, L"\uE713", p.page == Page::settings || p.page == Page::updates);
        icon(Action::minimize, 485, L"\uE921");
        icon(Action::close, 527, L"\uE8BB");
    }

    void digit(int x, int y, int mask) {
        for (int i = 0; i < 7; ++i) {
            Color color = mask & (1 << i) ? amber : unlit;
            if (i == 0 || i == 3 || i == 6) {
                int sy = y + (i == 0 ? 0 : i == 3 ? 40 : 20);
                rect(x + 4, sy, 17, 4, color);
                rect(x + 3, sy + 1, 19, 2, color);
            } else {
                int sx = x + (i == 1 || i == 2 ? 21 : 0);
                int sy = y + (i == 2 || i == 4 ? 24 : 4);
                rect(sx, sy, 4, 16, color);
                rect(sx + 1, sy - 1, 2, 18, color);
            }
        }
    }
    void readout(int rate, int bits) {
        constexpr int digitMasks[]{63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
        constexpr int dash = 64;
        constexpr int y = 111;
        // Fixed sockets, including the unlit segments of leading digits.
        auto integer = [&](int x, int places, int value) {
            const bool missing = value <= 0;
            for (int i = places - 1; i >= 0; --i) {
                const int mask = missing ? dash : value ? digitMasks[value % 10] : 0;
                digit(x + i * 30, y, mask);
                value /= 10;
            }
        };
        integer(40, 3, rate / 1000);
        rect(129, y + 40, 4, 4, rate > 0 ? amber : unlit);
        digit(137, y, rate > 0 ? digitMasks[rate / 100 % 10] : dash);
        rect(239, y + 1, 1, 42, RGB(55, 58, 53));
        integer(276, 2, bits <= 99 ? bits : 0);

        const int baseline = y + 44 + yOffset;
        auto previous = SelectObject(dc, typeface(19, 600, 1));
        auto alignment = SetTextAlign(dc, TA_LEFT | TA_BASELINE);
        SetTextColor(dc, sub);
        TextOutW(dc, 172, baseline, L"kHz", 3);
        TextOutW(dc, 341, baseline, L"bit", 3);
        SetTextAlign(dc, alignment);
        SelectObject(dc, previous);
    }
    void streamDetails(const AsioStream& stream) {
        constexpr int w = 115;
        auto field = [&](int column, PCWSTR name, const wstring& value) {
            const int x = 34 + column * w;
            if (column)
                rect(x, 183, 1, 40, RGB(55, 60, 58));
            text(x, 177, w, 19, name, 12, sub, DT_CENTER);
            text(x, 196, w, 32, value, 21, paper, DT_CENTER, 600, 1);
        };
        field(0, L"编码", stream.encoding());
        field(1, L"缓冲帧数", stream.frames > 0 ? std::to_wstring(stream.frames) : L"—");
        field(2, L"缓冲时长", stream.bufferTime());
    }
    void strip() {
        constexpr int x = 34, y = 171, w = 345, h = 64;
        constexpr Color slot = RGB(9, 12, 12);
        rect(meterStrip.left, meterStrip.top, meterStrip.right - meterStrip.left,
             meterStrip.bottom - meterStrip.top, slot);
        for (int pivot : {28, 379})
            gradient(pivot, 200, 6, 6, rim, glass);

        const bool moving = p.flip.moving();
        const bool details = moving ? p.flip.phase >= .5 : p.asioOutput() && !p.showMeter();
        gradient(x, y, w, h, RGB(27, 32, 32), RGB(15, 19, 19));
        if (details)
            streamDetails(moving ? p.flip.stream : p.asio.stream);
        else if (moving || p.showMeter())
            meters();
        else if (!p.switchingDevice()) {
            const auto reason = p.offline() ? L"等待设备重新连接" :
                p.selected.id.empty() && !p.hardware.empty() ? L"请在顶部选择设备" :
                p.input && !p.capture ? L"输入不可用" : L"电平不可用";
            text(x, y, w, h, reason, 13, sub, DT_CENTER);
        }

        int top = y, bottom = y + h;
        double tilt = 0;
        if (moving) {
            // Foreshorten the finished face in the paint buffer. Swap sides edge-on.
            const double angle = p.flip.phase * 180 * rad;
            tilt = std::sin(angle);
            const int visible = std::max(3, int(std::lround(h * std::abs(std::cos(angle)))));
            const int offset = int(std::lround(2 * std::sin(2 * angle)));
            top = y + std::clamp((h - visible) / 2 + offset, 0, h - visible);
            bottom = top + visible;
            if (visible < h) {
                const auto prior = SetStretchBltMode(dc, HALFTONE);
                SetBrushOrgEx(dc, 0, 0, nullptr);
                StretchBlt(dc, x, top + yOffset, w, visible, dc, x, y + yOffset, w, h, SRCCOPY);
                SetStretchBltMode(dc, prior);
                rect(x, y, w, top - y, slot);
                rect(x, bottom, w, y + h - bottom, slot);
                // Use a dark pixel from the fixed housing for the shadow, without another bitmap.
                BYTE shadow = BYTE(160 * tilt * tilt * tilt * tilt);
                AlphaBlend(dc, x, top + yOffset, w, visible, dc, 28, 172 + yOffset, 1, 1,
                           {AC_SRC_OVER, 0, shadow, 0});
            }
        }
        const Color edge = blend(RGB(48, 54, 53), sub, tilt * .85);
        rect(x, top, w, 1, edge);
        rect(x, bottom - 1, w, 1, blend(ink, rim, tilt));
    }
    void display() {
        well(19, 67, 375, 179, RGB(9, 11, 12));
        gradient(23, 71, 367, 171, RGB(25, 29, 28), RGB(13, 17, 17));
        const bool direct = p.asioOutput();
        const bool metered = direct && p.showMeter();
        const auto& stream = p.asio.stream;
        const int rate = direct ? stream.rate : p.audio.format.rate;
        const int bits = direct ? stream.actualBits : p.audio.format.bits;
        const bool showHz = rate > 0 && (rate < 1000 || rate > 999900 || rate % 100 != 0);
        const bool connected = direct || p.audio.active();
        const int statusX = metered ? 202 : 252;
        const bool switching = p.switchingDevice();
        led(45, 91, switching ? amber : green, connected || switching, RGB(23, 27, 26));
        wstring status;
        if (direct) {
            auto heading = [&](int x, int w, const wstring& label, Color color, int weight) {
                text(x, 78, w, 25, label, 16, color, DT_LEFT, weight, 2);
            };
            heading(58, 48, L"ASIO", paper, 700);
            rect(109, 84, 1, 14, rim);
            if (metered) {
                heading(122, statusX - 122, stream.encoding(), sub, 600);
                status = stream.bufferTime();
                if (stream.frames > 0)
                    status += L"  ·  " + std::to_wstring(stream.frames) + L" 帧";
            } else {
                const auto& device = p.asio.device;
                heading(122, statusX - 122, device.empty() ? L"BRAVO-HD" : device, sub, 600);
                status = stream.dsd ? L"驱动传输格式" : L"播放中";
            }
        } else {
            text(58, 78, 160, 25, L"Windows 共享", 14, paper, DT_LEFT, 700);
            status = switching ? L"" : !connected ? L"未连接" : p.input ? L"输入" : L"输出";
        }
        // Preserve the exact rate in the header if it cannot fit the fixed xxx.x kHz scale.
        if (showHz)
            status = std::to_wstring(rate) + L" Hz" + (metered ? L" · " + stream.bufferTime() : L"");
        text(statusX, 78, 373 - statusX, 25, status, 13, direct ? green : sub, DT_RIGHT, direct ? 600 : 500);
        readout(showHz ? 0 : rate, bits);
        strip();
    }
    void meters(bool barsOnly = false) {
        // The flip and the bars share one bitmap. Only a previous bars-only
        // paint has the right origin and background for incremental updates.
        auto& cache = p.paintCache;
        const bool reuse = barsOnly && cache.barsValid;
        if (!reuse)
            gradient(55, 174, 319, 33, RGB(18, 22, 21), RGB(16, 20, 20));
        for (int c = 0; c < 2; ++c) {
            int y = 177 + c * 16;
            if (!barsOnly)
                text(39, y - 4, 15, 18, c ? L"R" : L"L", 13, sub, DT_LEFT, 600, 1);
            const auto lights = p.meter.lights(c);
            const auto changed = lights ^ cache.lights[c];
            for (int i = 0; i < PeakMeter::segments; ++i) {
                if (reuse && !(changed & (1ULL << i)))
                    continue;
                Color bright = i < 35 ? green : i < 42 ? RGB(251, 191, 75) : RGB(255, 92, 57);
                bool lit = (lights & (1ULL << i)) != 0;
                rect(57 + i * 7, y, 5, 11, lit ? bright : blend(glass, bright, .16));
            }
            if (barsOnly)
                cache.lights[c] = lights;
        }
        if (barsOnly) {
            cache.barsValid = true;
            return;
        }
        constexpr PCWSTR scale[]{L"-60", L"-48", L"-36", L"-24", L"-12", L"0"};
        for (int i = 0; i < 6; ++i)
            text(43 + i * 62, 209, 32, 18, scale[i], 12, sub, DT_CENTER, 400, 1);
    }
    void dial() {
        constexpr int x = 482, y = 141;
        int left = x - dialSide / 2, top = y + yOffset - dialSide / 2;
        POINT bounds[]{{left, top}, {left + dialSide, top + dialSide}};
        if (LPtoDP(dc, bounds, 2)) {
            int w = bounds[1].x - bounds[0].x, h = bounds[1].y - bounds[0].y;
            bool lit = p.canAdjust() && p.audio.adjustable() && !p.audio.muted;
            bool highlighted = p.focus.action == Action::knob || p.hover.action == Action::knob ||
                               p.pressed.action == Action::knob;
            auto& bitmap = p.dialBitmap;
            if (w != bitmap.width || h != bitmap.height || p.knob != bitmap.position ||
                lit != bitmap.lit || highlighted != bitmap.highlighted) {
                bitmap.width = w;
                bitmap.height = h;
                bitmap.position = p.knob;
                bitmap.lit = lit;
                bitmap.highlighted = highlighted;
                renderDial(bitmap);
            }
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = w;
            info.bmiHeader.biHeight = -h;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            StretchDIBits(dc, left, top, dialSide, dialSide, 0, 0, w, h, bitmap.pixels.data(), &info,
                          DIB_RGB_COLORS, SRCCOPY);
        }
        auto amount = std::to_wstring(int(p.audio.gain * 100 + .5f));
        text(x - 32, y - 25, 64, 34, p.audio.adjustable() ? amount : L"—", 28, paper, DT_CENTER, 600, 1);
        text(x - 28, y + 2, 56, 18, L"系统音量", 12, sub, DT_CENTER);
    }
    void mixer() {
        display();
        const bool writable = p.canAdjust();
        control(Action::knob, 408, 68, 146, 143, 0, writable && p.audio.adjustable());
        dial();
        key(Action::mute, 412, 215, 67, 30, p.audio.muted ? L"已静音" : L"静音", 0, p.audio.muted,
            writable && p.audio.adjustable(), 0, 13);
        key(Action::levels, 487, 215, 68, 30, L"声道", 0, false, writable && p.audio.channels >= 2, 0, 13);
        rect(20, 262, 536, 1, ink);
        rect(20, 263, 536, 1, rim);
        rect(285, 282, 1, 187, ink);
        rect(286, 282, 1, 187, rim);
        auto fmt = p.audio.format;
        section(21, 276, 244, L"Windows 共享");
        key(Action::output, 158, 275, 50, 25, L"输出", 0, !p.input, p.outputActive && !p.switchingDevice(), 0, 12);
        key(Action::input, 213, 275, 50, 25, L"输入", 0, p.input, p.capture && !p.switchingDevice(), 0, 12);
        text(21, 306, 244, 22, L"采样率  /  kHz", 12, sub);
        int n = 0;
        for (int rate : rates) {
            bool supported = p.audio.choice(rate, 0).rate != 0;
            if (!supported && rate != fmt.rate && (rate == 32000 || rate > 384000))
                continue;
            key(Action::rate, 21 + (n % 4) * 62, 331 + (n / 4) * 31, 57, 27, khz(rate), rate,
                rate == fmt.rate, writable && supported, 1, 15);
            ++n;
        }
        if (n <= 8)
            text(21, 400, 244, 22, L"位深", 12, sub);
        for (int i = 0; i < 3; ++i)
            key(Action::bit, 21 + i * 83, 432, 77, 32, std::to_wstring(depths[i]) + L" bit", depths[i],
                fmt.bits == depths[i], writable && p.audio.choice(0, depths[i]).rate != 0, 1);
        if (p.asio.installed && !p.asioTarget())
            section(308, 276, 247, L"ASIO 偏好", L"全局只读");
        else if (p.asio.running()) {
            section(308, 276, 247, L"ASIO 偏好", L"已锁定");
            text(497, 276, 18, 23, L"\uE72E", 12, sub, DT_CENTER, 400, 3);
        } else
            section(308, 276, 247, L"ASIO 偏好", p.asio.summary());
        if (!p.asio.installed) {
            key(Action::options, 308, 323, 244, 40, L"安装 BRAVO-HD 驱动", 1);
            return;
        }
        text(308, 306, 246, 22, L"位深", 12, sub);
        for (int i = 0; i < 3; ++i)
            key(Action::asioBit, 308 + i * 83, 331, 78, 29, std::to_wstring(depths[i]) + L" bit", depths[i],
                p.asio.bits == depths[i], p.asioTarget() && p.asio.allows(depths[i]), 1);
        bool canEdit = p.asioTarget() && p.asio.allows(p.asio.bits);
        text(308, 370, 245, 22, L"缓冲  /  ms", 12, sub);
        for (int i = 0; i < int(buffers.size()); ++i) {
            int ms = buffers[i];
            key(Action::buffer, 308 + (i % 4) * 62, 397 + (i / 4) * 35, 58, 30, std::to_wstring(ms), ms,
                ms == p.asio.delay, canEdit, 1, 15);
        }
    }
    void settingSwitch(Action a, int x, PCWSTR label, bool on, bool enabled, int top = 110) {
        const int y = top + button(a, x, top, 256, 38, 0, on, enabled, false);
        text(x + 14, y, 180, 38, label, 14, !enabled ? dim : on ? amber : paper, DT_LEFT, 600);
        well(x + 197, y + 9, 47, 20, glass);
        led(x + 209, y + 19, green, on);
        text(x + 218, y + 1, 22, 36, on ? L"开" : L"关", 12, on ? green : sub, DT_CENTER);
    }
    void settingsPage() {
        section(24, 77, 526, L"启动与恢复");
        settingSwitch(Action::startup, 24, L"开机启动", p.startup, true);
        settingSwitch(Action::automatic, 295, L"登录或唤醒后自动恢复", p.automatic,
                      (!p.selected.id.empty() && !p.switchingDevice()) || p.automatic);
        section(24, 171, 526, L"ASIO 预设", p.asio.installed && !p.asioTarget() ? L"全局只读" : L"位深  /  缓冲");
        for (int i = 0; i < int(std::size(presets)); ++i) {
            const auto [name, bits, delay] = presets[i];
            const int x = 24 + i * 179;
            const bool current = p.asio.bits == bits && p.asio.delay == delay;
            const bool enabled = p.asioTarget() && p.asio.allows(bits);
            const int y = 205 + button(Action::preset, x, 205, 169, 38, i, current, enabled, current && !enabled);
            const auto values = std::to_wstring(bits) + L" / " + std::to_wstring(delay) + L" ms";
            const Color label = !enabled ? current ? paper : dim : current ? amber : paper;
            text(x + 12, y, 55, 38, name, 14, label, DT_LEFT, 600);
            text(x + 68, y, 90, 38, values, 14, current ? label : enabled ? sub : dim, DT_RIGHT, 500, 1);
        }
        section(24, 267, 526, L"驱动与诊断", L"BravoDeck  " APP_VERSION);
        well(24, 298, 527, 98, glass);
        text(40, 304, 492, 28, L"USB    " + (p.selected.id.empty() ? L"—" : p.selected.id.substr(4, 23)), 14,
             sub, DT_LEFT, 500, 1);
        text(40, 332, 492, 28, L"WDM    " + p.selected.version + L"       ASIO    " + p.version, 14, paper,
             DT_LEFT, 500, 1);
        text(40, 360, 492, 28,
             p.selected.problem ? L"设备错误  " + std::to_wstring(p.selected.problem)
                                : !p.asioTarget() && p.asio.installed ? L"全局    " + p.asio.summary()
                                : p.selected.name + L"    " + p.asio.summary(),
             13, amber);
        key(Action::online, 24, 415, 169, 38, L"官方驱动安装", 0, false, !p.process);
        key(Action::offline, 203, 415, 169, 38, L"本地 ZIP / MSI", 0, false, !p.process);
        key(Action::vendor, 382, 415, 169, 38, L"Fosi 支持页");
    }
    void devicePage() {
        const int count = int(p.hardware.size());
        const auto status = p.switchingDevice() ? L"正在检查…" :
                            p.offline() ? p.badge + L"  已断开" :
                            count > 6 ? std::to_wstring(p.listOffset + 1) + L"–" +
                                std::to_wstring(p.listOffset + 6) + L" / " + std::to_wstring(count) :
                            std::to_wstring(count) + L" 台已连接";
        section(24, 72, 527, L"USB 音频设备", status);
        if (!count) {
            text(24, 132, 528, 42, p.offline() ? L"等待设备重新连接" : L"等待连接 BRAVO-HD 设备", 16, sub, DT_CENTER);
            key(Action::options, 165, 207, 246, 42, L"驱动与诊断", 1);
            return;
        }
        for (int i = p.listOffset; i < count && i < p.listOffset + 6; ++i) {
            const auto& item = p.hardware[i];
            const bool current = sameDevice(p.selected.id, item.id);
            const bool enabled = !p.process && !p.changingHardware;
            const int top = 107 + 55 * (i - p.listOffset);
            const int y = top + button(Action::device, 24, top, 527, 48, i, current, enabled, false);
            if (current)
                rect(26, y + 9, 3, 30, orange);
            text(40, y + 2, 278, 24, item.name, 15, !enabled ? dim : current ? amber : paper, DT_LEFT, 600);
            const wstring type = item.bravoDriver ? L"BRAVO-HD" : L"Windows USB";
            text(40, y + 24, 342, 20, type + L"   " + item.version, 12, sub, DT_LEFT, 400, 1);
            const auto code = p.offline() ? deviceBadge(item.id, p.hardware, p.selection.id) :
                                            deviceBadge(item.id, p.hardware);
            text(326, y, 72, 48, code, 14, current ? amber : sub, DT_RIGHT, 600, 1);
            const bool issue = item.statusKnown && !item.ready();
            const auto state = !item.statusKnown ? L"未知" : item.ready() ? current ? L"已选择" : L"已启动" :
                               item.problem ? L"错误 " + std::to_wstring(item.problem) : L"未启动";
            well(416, y + 11, 121, 26, glass);
            led(430, y + 24, issue ? amber : green, item.statusKnown);
            text(445, y, 80, 48, state, 13, issue ? amber : sub, DT_RIGHT);
        }
        well(24, 443, 527, 31, glass);
        if (p.selected.id.empty() || p.switchingDevice()) {
            text(36, 443, 503, 31, p.switchingDevice() ? L"正在检查设备…" : L"请选择要控制的设备", 13, sub);
            return;
        }
        text(39, 443, 75, 31, p.badge, 14, amber, DT_LEFT, 600, 1);
        auto capability = [&](int x, PCWSTR label, bool on) {
            led(x, 459, green, on);
            text(x + 14, 443, 68, 31, label, 13, on ? paper : sub);
        };
        capability(130, L"输出", p.outputActive);
        capability(209, L"输入", p.capture);
        capability(287, L"电平", p.showMeter());
        capability(366, L"音量", p.audio.adjustable());
        capability(445, L"格式选项", p.audio.hasChoices());
    }
    void scenePage() {
        const auto& s = p.scenes;
        const auto& item = s.current();
        const auto& scene = s.shown();
        const bool empty = item.scene.name.empty();
        const bool browsing = s.mode == SceneMode::browse;
        const bool output = !p.input && p.canAdjust();
        const bool available = output && !p.pending;
        for (int i = 0; i < slotCount; ++i) {
            const auto& name = s.slots[i].scene.name;
            const auto label = L"0" + std::to_wstring(i + 1) + L"   " + (name.empty() ? L"未保存" : name);
            key(Action::slot, 24 + i * 179, 66, 169, 36, label, i, s.index == i, browsing);
        }

        well(24, 119, 527, 185, glass);
        const bool preview = s.editing() || s.mode == SceneMode::importing;
        text(39, 124, 118, 29, preview ? L"保存预览" : L"应用项目", 13, sub, DT_CENTER);
        text(165, 124, 126, 29, L"当前", 13, sub, DT_CENTER);
        text(304, 124, 134, 29, L"场景", 13, sub, DT_CENTER);
        text(447, 124, 94, 29, s.reported && browsing ? L"结果" : L"单位", 13, sub, DT_CENTER);
        rect(38, 154, 499, 1, RGB(52, 58, 58));

        auto outputText = [](int rate, int depth) -> wstring {
            if (!rate || !depth) return L"—";
            return khz(rate) + L" / " + std::to_wstring(depth);
        };
        auto numeric = [](int n) -> wstring { return n > 0 ? std::to_wstring(n) : L"—"; };
        const bool asioKnown = p.asioTarget() && p.asio.installed && p.asio.state >= 0;
        const wstring now[]{output ? outputText(p.audio.format.rate, p.audio.format.bits) : L"—",
                            numeric(asioKnown ? p.asio.bits : 0), numeric(asioKnown ? p.asio.delay : 0)};
        const wstring target[]{outputText(scene.rate, scene.depth), numeric(scene.asioDepth), numeric(scene.delay)};
        constexpr PCWSTR names[]{L"共享输出", L"ASIO 位深", L"ASIO 缓冲"};
        constexpr PCWSTR units[]{L"kHz / bit", L"bit", L"ms"};
        for (int i = 0; i < 3; ++i) {
            const int y = 163 + 46 * i;
            const bool exists = !scene.name.empty() && (!i || (scene.asioDepth && (preview || asioKnown)));
            const bool selected = exists && (preview || s.selected[i]);
            if (browsing)
                key(Action::sceneItem, 38, y, 118, 36, names[i], i, selected, exists, 0, 13);
            else
                text(38, y, 118, 36, names[i], 13, sub, DT_CENTER);
            text(165, y, 126, 36, now[i], 17, paper, DT_CENTER, 600, 1);
            text(286, y, 26, 36, L"→", 15, selected ? orange : dim, DT_CENTER);
            text(309, y, 126, 36, target[i], 17, selected ? amber : dim, DT_CENTER, 600, 1);
            if (!s.reported || !browsing)
                text(447, y, 94, 36, units[i], 13, sub, DT_CENTER, 400, 1);
            else {
                const auto step = s.results[i];
                const Color color = step == Step::saved || step == Step::unchanged ? green :
                                    step == Step::skip ? dim : amber;
                text(447, y, 94, 36, stepText(step), 13, color, DT_CENTER);
            }
        }
        if (browsing) {
            key(Action::captureScene, 24, 326, 127, 34, L"保存当前", 0, empty && available, available);
            key(Action::renameScene, 161, 326, 90, 34, L"改名", 0, false, !empty);
            key(Action::deleteScene, 261, 326, 90, 34, L"删除", 0, false, !empty);
            key(Action::importScene, 361, 326, 90, 34, L"导入");
            key(Action::exportScene, 461, 326, 90, 34, L"导出", 0, false, !empty);
            const auto shortcut = item.key ? L"Ctrl + Alt + " + std::to_wstring(item.key) : L"关闭";
            const bool any = s.selected[0] || (asioKnown && (s.selected[1] || s.selected[2]));
            key(Action::shortcut, 24, 405, 256, 44, (s.keyConflict ? L"冲突    " : L"快捷键    ") + shortcut,
                0, s.keyConflict, !empty);
            key(Action::applyScene, 295, 405, 256, 44, L"应用所选", 0, !empty && any, !empty && any && available);
            return;
        }
        if (s.mode == SceneMode::shortcut) {
            text(24, 310, 527, 30, L"Ctrl + Alt", 14, paper, DT_CENTER, 600, 1);
            for (int i = 1; i <= 9; ++i)
                key(Action::bindShortcut, 24 + (i - 1) * 59, 343, 55, 35, std::to_wstring(i), i,
                    i == item.key, true, 1, 16);
            key(Action::bindShortcut, 24, 405, 256, 44, L"停用快捷键", 0, false, item.key != 0);
        } else {
            if (s.editing()) {
                text(24, 326, 84, 40, L"场景名称", 14, paper);
                well(116, 325, 435, 41, glass);
            } else {
                const bool removing = s.mode == SceneMode::remove;
                text(24, 326, 527, 40, (removing ? L"删除场景    " : L"导入场景    ") + scene.name,
                     16, removing ? amber : paper, DT_CENTER, 600);
            }
            const auto label = s.mode == SceneMode::remove ? L"确认删除" :
                               empty || s.mode == SceneMode::rename ? L"保存" : L"确认覆盖";
            key(Action::acceptScene, 24, 405, 256, 44, label, 0, true);
        }
        key(Action::cancelScene, 295, 405, 256, 44, L"取消");
    }
    void updateLight() {
        const auto& u = p.update;
        auto color = u.state == updates::State::done && !u.newer() ? green : amber;
        if (u.working() && !p.reducedMotion) {
            const auto phase = double(GetTickCount64() % 1600) / 1600;
            color = blend(glass, amber, .7 - .3 * std::cos(360 * phase * rad));
        }
        led(updateLightArea.left + 6, updateLightArea.top + 6, color, true);
    }
    void updatePage() {
        using updates::State;
        const auto& u = p.update;
        const bool available = u.newer();
        const bool failed = u.state == State::failed || u.state == State::downloadFailed;
        PCWSTR title = L"正在检查更新…";
        switch (u.state) {
        case State::done:
            title = available ? L"有新版本可用" :
                    u.remote == updates::current ? L"已是最新版本" : L"暂无可用更新";
            break;
        case State::failed: title = L"暂时无法检查更新"; break;
        case State::downloading: title = L"正在下载更新…"; break;
        case State::opened: title = L"请在安装向导中确认"; break;
        case State::downloadFailed: title = L"更新未完成"; break;
        default: break;
        }

        section(24, 77, 527, L"软件更新");
        well(24, 110, 527, 154, glass);
        updateLight();
        text(64, 117, 466, 44, title, 17, paper, DT_LEFT, 700);
        rect(44, 166, 487, 1, rim);
        text(44, 174, 180, 36, L"当前版本", 13, sub);
        text(224, 174, 307, 36, APP_VERSION, 15, paper, DT_RIGHT, 500, 1);
        text(44, 212, 180, 36, L"最新正式版", 13, sub);
        text(224, 212, 307, 36, updates::label(u.remote), 15, available ? amber : paper, DT_RIGHT, 500, 1);

        const auto notes = failed ? L"手动下载" : available ? L"查看更新内容" : L"版本历史";
        const auto action = u.state == State::downloadFailed ? L"重新下载" :
                            failed ? L"重试" : available ? L"立即更新" : L"重新检查";
        key(Action::openRelease, 24, 284, 256, 38, notes, 0, false, !u.busy());
        key(available ? Action::downloadUpdate : Action::checkUpdate, 295, 284, 256, 38, action, 0,
            !u.busy() && (available || failed), !u.busy() && (!available || !p.process));

        rect(24, 359, 527, 1, ink);
        rect(24, 360, 527, 1, rim);
        settingSwitch(Action::autoUpdate, 24, L"自动更新", u.enabled, true, 397);
        text(295, 397, 256, 38, L"有新版时自动下载，安装前询问", 13, sub, DT_RIGHT);
    }
    void subpage() {
        if (p.page == Page::updates)
            return updatePage();
        if (p.page == Page::scenes)
            return scenePage();
        if (p.page == Page::settings) {
            settingsPage();
            return;
        }
        if (p.page == Page::selectDevice)
            return devicePage();
        if (p.page == Page::levels) {
            section(24, 78, 528, L"系统声道音量", p.selected.name);
            for (int i = 0; i < 2; ++i) {
                int y = 155 + 95 * i;
                auto val = p.audio.levels[i];
                text(27, y, 42, 32, i ? L"R" : L"L", 18, amber, DT_CENTER, 700, 1);
                auto id = control(i ? Action::right : Action::left, 75, y, 390, 34, 0, p.audio.channels >= 2);
                for (int tick = 0; tick <= 20; ++tick) {
                    const int mark = 77 + MulDiv(tick, 384, 20);
                    const bool major = tick % 5 == 0;
                    rect(mark, y - 4, 1, major ? 9 : 5, major ? sub : dim);
                }
                well(75, y + 12, 389, 10, ink);
                rect(77, y + 14, int(384 * val), 5, orange);
                int x = 77 + int(384 * val);
                const bool hot = p.focus == id || p.hover == id || p.pressed == id;
                rect(x - 8, y + 2, 17, 31, ink);
                gradient(x - 7, y + 3, 15, 28, hot ? amber : paper, hot ? orange : dim);
                rect(x, y + 5, 1, 23, ink);
                text(471, y, 78, 32, std::to_wstring(int(val * 100 + .5f)) + L"%", 16, paper, DT_CENTER, 500,
                     1);
            }
            key(Action::link, 166, 354, 244, 39, L"左右联动", 0, p.linked);
            return;
        }
        diagnostics();
    }

    void diagnostics() {
        constexpr PCWSTR tabs[]{L"状态诊断", L"声道试听", L"设备恢复", L"诊断报告"};
        for (int i = 0; i < 4; ++i)
            key(Action::diagnosticTab, 24 + 134 * i, 68, 126, 34, tabs[i], i, i == int(p.tab));
        if (p.tab == DiagnosticTab::history) {
            historyPage();
            return;
        }
        const auto& d = p.diagnosis;
        const bool idle = !p.pending && !p.process && !p.test;
        if (p.tab == DiagnosticTab::listen) {
            listenPage();
            return;
        }
        if (d.time.empty()) {
            well(24, 120, 528, 278, glass);
            text(40, 230, 496, 44, p.pending ? L"正在检查设备…" : L"暂时无法读取设备状态", 16, sub, DT_CENTER);
            key(Action::refreshCheck, 24, 418, 528, 40, L"重新检查", 0, false, idle);
            return;
        }
        if (p.tab == DiagnosticTab::report) {
            section(24, 115, 528, L"报告预览", p.pending ? L"检查中…" : L"检查时间  " + d.time);
            well(24, 146, 528, 254, glass);
            int y = 152;
            for (const auto& row : d.report) {
                text(42, y, 140, 24, row.label, 13, sub);
                text(182, y, 354, 24, row.value, 13, paper);
                y += 24;
            }
            key(Action::refreshCheck, 24, 418, 256, 40, L"刷新报告", 0, false, idle);
            key(Action::copyReport, 296, 418, 256, 40, L"复制诊断报告", 0, true, idle);
            return;
        }
        const int rowHeight = d.advice.empty() ? 34 : 29;
        well(24, 120, 528, 62 + 6 * rowHeight, glass);
        const bool uncertain = d.output.progress.state == PlaybackState::unknown ||
                               d.output.progress.state == PlaybackState::busy;
        led(47, 146, d.ready && !d.volumeBlocked && !uncertain ? green : amber, true);
        text(64, 124, 338, 44, d.headline, 17, paper, DT_LEFT, 700);
        text(390, 126, 142, 40, p.pending ? L"检查中…" : L"检查时间  " + d.time, 13, sub, DT_RIGHT);
        rect(44, 171, 488, 1, rim);
        int y = 176;
        auto line = [&](PCWSTR label, const wstring& value, bool warning = false) {
            text(44, y, 157, rowHeight, label, 13, sub);
            text(201, y, 331, rowHeight, value, 14, warning ? amber : paper, DT_RIGHT);
            y += rowHeight;
        };
        line(L"Windows 共享格式", d.format);
        line(L"默认输出 / 通信输出", d.route);
        line(L"播放 / 录音会话", d.sessions);
        line(L"系统音量 / 电平", d.signal, d.volumeBlocked);
        line(L"共享播放进度", d.progress, d.stalled || uncertain);
        line(L"ASIO 驱动（全局）", d.asio);
        if (!d.advice.empty()) {
            rect(25, 377, 3, 18, amber);
            text(40, 365, 511, 42, d.advice, 14, paper);
        }
        if (d.stalled)
            key(Action::recovery, 24, 418, 256, 40, L"前往设备恢复", 0, true, idle);
        else
            key(Action::sound, 24, 418, 256, 40, L"系统声音", 0, false, !p.process);
        key(Action::refreshCheck, 296, 418, 256, 40, L"重新检查", 0, !d.stalled, idle);
    }

    // A preview of the built-in score, independent of the system peak meter.
    // Keep only the peaks of each column. No audio device or full-length PCM buffer.
    static auto waveform(Side side) {
        std::array<std::array<BYTE, 112>, 2> bars{};
        // At this rate every column spans exactly 256 frames (64 for a solo).
        constexpr unsigned rate = 8960;
        const auto frames = toneFrames(rate, side) / 112;
        float samples[2 * toneFrames(rate, Side::stereo) / 112];
        for (unsigned x = 0; x < 112; ++x) {
            toneSamples(samples, frames * x, frames, rate, side);
            for (unsigned i = 0; i < 2 * frames; ++i) {
                auto& h = bars[i % 2][x];
                h = std::max(h, BYTE(std::min(44.f, std::abs(samples[i]) * 3000.f + .5f)));
            }
        }
        return bars;
    }

    PCWSTR listenBlocker() const {
        if (p.test)
            return nullptr;
        if (p.process)
            return L"设备正忙";
        // Keep the last display intact during a rescan. Transport stays locked.
        if (p.pending && p.diagnosis.time.empty())
            return L"正在检查输出…";
        const auto& d = p.diagnosis;
        return d.ready || d.stalled ? testBlocker(d.output, p.asio.state) : L"设备尚未就绪";
    }

    void scoreDisplay() {
        const auto side = p.test ? p.test->side : Side::stereo;
        const unsigned duration = auditionMs(side);
        const unsigned elapsed = p.test ? std::min(duration, p.test->elapsedMs.load(std::memory_order_relaxed)) : 0;
        constexpr int center = (scoreArea.top + scoreArea.bottom) / 2;
        const auto blocked = listenBlocker();
        well(24, 120, 528, 268, glass);
        if (blocked) {
            text(45, center - 24, 486, 48, blocked, 17, p.pending ? sub : amber, DT_CENTER, 600);
            return;
        }

        static const auto stereo = waveform(Side::stereo);
        static const auto solo = waveform(Side::left);
        const int cursor = 80 + int(448 * elapsed / duration);
        for (int i = 0; i <= 32; ++i) {
            const int h = i % 8 == 0 ? 7 : i % 4 == 0 ? 4 : 2;
            rect(80 + i * 14, center - h / 2, 1, h, i % 8 == 0 ? sub : rim);
        }
        for (int c = 0; c < 2; ++c) {
            const int y = center + (c ? 60 : -60);
            const bool selected = side == Side::stereo || int(side) == c;
            const auto& bars = side == Side::stereo ? stereo[c] : solo[0];
            const bool live = selected && p.test && bars[std::min(111u, elapsed * 112 / duration)] > 0;
            text(36, y - 20, 32, 40, c ? L"R" : L"L", 20, live ? amber : selected ? paper : dim,
                 DT_CENTER, 700, 1);
            for (int i = 0; i < 112; ++i) {
                const int x = 80 + 4 * i;
                const int h = selected ? bars[i] : 0;
                const bool passed = p.test && !p.reducedMotion && x < cursor;
                const Color bar = !h ? RGB(54, 61, 59) : passed ? RGB(100, 71, 44) :
                                  live ? amber : RGB(203, 139, 74);
                rect(x, y - h, 3, 2 * h + 1, bar);
            }
        }
        if (p.test && !p.reducedMotion) {
            rect(cursor, center - 111, 1, 223, paper);
            rect(cursor - 2, center - 112, 5, 3, paper);
            rect(cursor - 2, center + 110, 5, 3, paper);
        }
    }

    void listenPage() {
        scoreDisplay();
        const bool ready = !p.pending && !p.switchingDevice() && !listenBlocker() && !p.test;
        key(Action::audition, 24, 418, 154, 40, L"左声道", int(Side::left), false, ready);
        if (p.test)
            key(Action::stopTest, 190, 418, 196, 40, L"■  停止", 0, true);
        else
            key(Action::audition, 190, 418, 196, 40, L"▶  立体声", int(Side::stereo), ready, ready);
        key(Action::audition, 398, 418, 154, 40, L"右声道", int(Side::right), false, ready);
    }

    void reviewPage() {
        const auto& r = p.review;
        const bool done = r.stage == ReviewStage::done;
        const bool advancing = r.after.progress == PlaybackState::advancing;
        const bool stalled = r.after.progress == PlaybackState::stalled;
        const bool disconnected = done && p.offline();
        const bool options = stalled && !disconnected && r.mode == RecoveryMode::restart && p.selected.isSk02();
        well(24, 120, 528, 236, glass);
        led(47, 146, advancing && !disconnected ? green : amber, true);
        text(64, 124, 330, 44, disconnected ? L"所选设备已断开" : r.headline, 17, paper, DT_LEFT, 700);
        text(394, 126, 138, 40, r.mode == RecoveryMode::cycle ? L"重置 USB 端口" : L"重启音频接口", 13, sub, DT_RIGHT);
        rect(44, 171, 488, 1, rim);
        rect(349, 188, 1, 147, rim);
        text(44, 204, 115, 25, L"检查时间", 13, sub);
        text(44, 239, 115, 29, L"输出设备", 13, sub);
        text(44, 274, 115, 29, L"共享格式", 13, sub);
        text(44, 309, 115, 29, L"播放时钟", 13, sub);
        auto column = [&](int x, const RecoveryReading& value, bool current) {
            text(x, 177, 180, 29, current ? L"操作后" : L"操作前", 14, current ? amber : paper, DT_CENTER, 700);
            text(x, 204, 180, 25, value.time.empty() ? L"—" : value.time, 14, sub, DT_CENTER, 500, 1);
            text(x, 239, 180, 29, value.connection, 14, paper, DT_CENTER);
            const bool changed = current && !r.before.format.empty() && !value.format.empty() &&
                                 r.before.format != value.format;
            text(x, 274, 180, 29, value.format.empty() ? L"—" : value.format, 14, changed ? amber : paper, DT_CENTER);
            const auto color = value.progress == PlaybackState::advancing ? green :
                               value.progress == PlaybackState::stalled ? amber : sub;
            text(x, 309, 180, 29, value.clock, 15, color, DT_CENTER, 700);
        };
        column(165, r.before, false);
        column(354, r.after, true);
        if (done) {
            rect(25, 377, 3, 18, amber);
            text(40, 365, 511, 42, disconnected ? L"请重新连接所选设备后再检查。" : r.advice, 14, paper);
        }
        key(Action::recoveryOptions, 24, 418, 256, 40, L"恢复选项", 0, options, done);
        key(Action::refreshCheck, 296, 418, 256, 40, L"重新检查", 0, !options, done && !p.pending && !p.process);
    }

    void historyPage() {
        if (p.review.stage != ReviewStage::none) {
            reviewPage();
            return;
        }
        const bool idle = !p.test && !p.process && !p.pending && !p.switchingDevice();
        const auto& records = p.history.events;
        const bool empty = !records.front().time.dwHighDateTime;
        section(24, 120, 360, L"恢复记录", L"所有设备  ·  最近 5 条");
        key(Action::clearHistory, 454, 115, 98, 29, L"清空记录", 0, false,
            idle && (!empty || !p.historyReadable) && p.confirmation == Action::none, 0, 12);
        well(24, 155, 528, 162, glass);
        if (empty || !p.historyReadable)
            text(40, 210, 496, 46, p.historyReadable ? L"暂无恢复记录" : L"无法读取恢复记录", 14, sub, DT_CENTER);
        int y = 163;
        for (const auto& event : records) {
            if (!event.time.dwHighDateTime)
                break;
            FILETIME local{};
            SYSTEMTIME date{};
            wchar_t when[24] = L"—";
            if (FileTimeToLocalFileTime(&event.time, &local) && FileTimeToSystemTime(&local, &date))
                swprintf_s(when, L"%02u-%02u  %02u:%02u:%02u", date.wMonth, date.wDay,
                           date.wHour, date.wMinute, date.wSecond);
            const auto action = event.mode == RecoveryMode::automatic ? L"自动重启" :
                                event.mode == RecoveryMode::cycle ? L"重置 USB" : L"重启音频接口";
            text(42, y, 158, 29, when, 14, sub, DT_LEFT, 500, 1);
            text(216, y, 132, 29, action, 13, paper);
            text(339, y, 193, 29, recoveryResult(event.code), 13, event.code ? amber : green, DT_RIGHT);
            y += 29;
        }
        const bool enabled = idle && !p.selected.id.empty();
        const bool clear = p.confirmation == Action::clearHistory;
        const bool cycle = p.confirmation == Action::cycle;
        if (p.confirmation == Action::none) {
            const bool missing = p.selected.id.empty();
            const bool stalled = p.diagnosis.stalled && p.selected.isSk02();
            text(24, 332, 528, 30, p.offline() ? L"所选设备已断开" : missing ? L"未选择设备" :
                 stalled ? L"播放停滞，建议重置 USB 端口" : L"恢复前请停止播放和录音",
                 15, stalled ? amber : paper, DT_LEFT, 700);
            text(24, 365, 528, 26, missing ? L"请连接声卡并在顶部选择设备。" :
                 stalled ? L"请先停止播放和录音，调低耳放音量。" :
                 L"重置 USB 会断开并重新连接此设备的所有接口。", 14, sub);
            key(Action::restart, 24, 418, 256, 40, L"重启音频接口", 0, false, enabled);
            key(Action::cycle, 296, 418, 256, 40, L"重置 USB 端口", 0, stalled, enabled);
        } else {
            const auto question = clear ? L"清空当前账户的所有恢复记录？" :
                                  cycle ? L"确认重置 USB 端口？" : L"确认重启所选音频接口？";
            const auto impact = clear ? L"此操作无法撤销。" :
                                cycle ? L"请先调低耳放音量。此设备的所有接口将暂时断开。" :
                                        L"播放和录音将中断。此操作需要管理员权限。";
            text(24, 332, 528, 30, question, 15, amber, DT_LEFT, 700);
            if (!clear && p.hardware.size() > 1)
                text(414, 332, 136, 30, p.badge, 15, amber, DT_RIGHT, 600, 1);
            text(24, 365, 528, 26, impact, 13, paper);
            // A double-click on the original action must not confirm it.
            key(Action::cancelConfirm, cycle ? 296 : 24, 418, 256, 40, L"取消");
            key(Action::confirm, cycle ? 24 : 296, 418, 256, 40, clear ? L"确认清空" : cycle ? L"确认重置" : L"确认重启",
                0, true, clear ? idle : enabled);
        }
    }

  public:
    Face(Panel& owner, HDC target) : p(owner), dc(target) {
        hoverAmount = p.reducedMotion ? 1. : p.motion.highlight(GetTickCount64());
    }
    enum class Part { full, meters, strip, score, knob, update };
    void draw(Part part = Part::full) {
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SelectObject(dc, GetStockObject(DC_PEN));
        switch (part) {
        case Part::knob:
            rect(dialArea.left, dialArea.top, dialArea.right - dialArea.left, dialArea.bottom - dialArea.top, face);
            return dial();
        case Part::meters: return meters(true);
        case Part::strip:
            p.paintCache.barsValid = false;
            return strip();
        case Part::score: return scoreDisplay();
        case Part::update: return updateLight();
        case Part::full: break;
        }
        p.controls.clear();
        rect(0, 0, p.placement.w(), p.placement.h(), face);
        header();
        if (p.placement.mini) {
            display();
            rect(0, 0, miniWidth, 1, rim);
            rect(0, miniHeight - 1, miniWidth, 1, ink);
            if (!p.message.empty())
                text(19, 246, 375, 18, p.message, 12, p.error ? RGB(255, 150, 123) : amber, DT_CENTER);
            return;
        }
        if (!p.reducedMotion)
            yOffset = p.motion.offset(GetTickCount64());
        if (p.page == Page::mixer)
            mixer();
        else
            subpage();
        yOffset = 0;
        rect(0, 484, width, 1, ink);
        rect(0, 485, width, 1, rim);
        rect(0, 486, width, 56, RGB(34, 37, 40));
        bool main = p.page == Page::mixer;
        bool onSettings = p.page == Page::settings;
        const bool listening = p.page == Page::recovery && p.tab == DiagnosticTab::listen;
        const bool separateStream = main && p.asio.running() && !p.asioOutput();
        if (p.page == Page::scenes && p.message.empty()) {
            const auto& s = p.scenes;
            const auto hint = s.mode == SceneMode::importing ? L"保存后可手动应用" :
                              s.mode == SceneMode::shortcut ? L"快捷键打开场景预览" :
                              s.mode == SceneMode::remove ? L"同时解除对应快捷键" :
                              s.editing() ? L"最多 24 个字符" :
                              p.input ? L"请先在主面板选择输出" :
                              !p.audio.active() ? L"未连接输出设备" :
                              p.pending ? L"正在检查设备…" :
                              s.current().scene.name.empty() ? L"保存当前设置或导入场景" :
                              s.reported ? L"上次应用结果" :
                              !p.asioTarget() && s.current().scene.asioDepth ? L"仅应用共享输出，ASIO 偏好只读" :
                              L"更改共享格式可能中断播放";
            text(24, 496, 414, 36, hint, 13, sub);
        } else if (listening && !p.process) {
            if (p.test) {
                text(24, 496, 418, 36, p.test->stop ? L"正在停止…" : L"按 Esc 停止", 13, sub);
            } else {
                const bool blocked = listenBlocker() != nullptr;
                if (p.error && !p.message.empty())
                    text(24, 496, 301, 36, p.message, 14, RGB(255, 150, 123));
                else if (!blocked)
                    text(24, 496, 301, 36, L"试听前请调低耳放音量", 14, amber);
                key(Action::refreshCheck, 337, 498, 104, 32, p.pending ? L"检查中…" : L"重新检查",
                    0, blocked && !p.pending, !p.pending, 0, 13);
            }
        } else if (p.message.empty() && !p.process && !separateStream) {
            if (onSettings || main)
                key(Action::scenes, 20, 498, 76, 32, L"场景", 0, false, true, 0, 13);
            if (onSettings) {
                key(Action::exit, 105, 498, 92, 32, L"退出程序", 0, false, !p.process, 0, 13);
                key(Action::checkUpdate, 338, 498, 104, 32, L"检查更新", 0, false, true, 0, 13);
            } else if (main)
                key(Action::sound, 105, 498, 92, 32, L"系统声音", 0, false, true, 0, 13);
            if (main && p.audio.active()) {
                const bool sk02Output = !p.input && p.selected.isSk02();
                const auto info = std::to_wstring(p.audio.format.channels) + L"ch  " +
                                  (p.selected.bravoDriver ? L"BRAVO-HD" : L"Windows");
                text(199, 498, sk02Output ? 117 : 246, 32, info, 12, sub, DT_CENTER, 600, 1);
                if (sk02Output) {
                    rect(318, 507, 1, 14, rim);
                    text(321, 498, 126, 32, L"机身音量同步不可用", 12, sub, DT_CENTER);
                }
            } else if (main && !p.switchingDevice()) {
                text(202, 498, 242, 32, L"未检测到活动设备", 13, sub, DT_CENTER);
            }
        } else {
            auto message = p.message;
            if (message.empty())
                message = L"全局    " + p.asio.summary();
            text(20, 496, 419, 36, message, 13, p.error ? RGB(255, 150, 123) : amber);
        }
        key(main ? Action::recovery : Action::back, 451, 498, 104, 32,
            main ? L"诊断与恢复" : L"返回", 0,
            false, true, 0, 13);
        rect(0, 0, width, 1, rim);
        rect(0, height - 1, width, 1, ink);
    }
};
} // namespace

PaintCache::~PaintCache() {
    clear();
}

void PaintCache::dropFrame() {
    if (outgoing)
        DeleteObject(outgoing);
    outgoing = nullptr;
}

void PaintCache::clear() {
    dropFrame();
    if (dc)
        DeleteDC(dc);
    if (strip)
        DeleteObject(strip);
    dc = nullptr;
    strip = nullptr;
    barsValid = false;
    for (const auto& [key, font] : fonts)
        DeleteObject(font);
    fonts.clear();
}

// Render the previous body offscreen, including any interrupted transition.
// Never capture desktop pixels. The header, footer and live hit targets stay independent.
void Panel::transition(bool back, int top) {
    transition(back, {0, top, width, 484});
}

void Panel::transition(bool back, RECT bounds) {
    if (reducedMotion || placement.mini || !IsWindowVisible(window))
        return;
    auto area = scaled(bounds, dpi);
    HDC screen = GetDC(window);
    if (!screen)
        return;
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP next = CreateCompatibleBitmap(screen, area.right - area.left, area.bottom - area.top);
    ReleaseDC(window, screen);
    if (memory && next) {
        auto old = SelectObject(memory, next);
        SetViewportOrgEx(memory, -area.left, -area.top, nullptr);
        paint(*this, memory, area);
        SelectObject(memory, old);
        paintCache.dropFrame();
        paintCache.outgoing = next;
        paintCache.body = area;
        motion.begin(GetTickCount64(), back, bounds.top != 50);
    } else if (next)
        DeleteObject(next);
    if (memory)
        DeleteDC(memory);
}

static void overlay(Panel& p, HDC dc, const RECT& dirty) {
    const auto& cache = p.paintCache;
    if (!cache.outgoing || !p.motion.page || p.reducedMotion)
        return;
    const auto now = GetTickCount64();
    const double t = p.motion.phase(now);
    const BYTE opacity = BYTE(255. * (1. - p.motion.incoming(now)) + .5);
    if (!opacity)
        return;
    const auto& area = cache.body;
    const int x = area.left - dirty.left, y = area.top - dirty.top;
    const int w = area.right - area.left, h = area.bottom - area.top;
    HDC source = CreateCompatibleDC(dc);
    if (!source)
        return;
    auto old = SelectObject(source, cache.outgoing);
    // Fade through the local background at the top left. Two sets of labels are
    // never visible at once, even if the transition reverses halfway.
    AlphaBlend(dc, x, y, w, h, source, 0, 0, 1, 1, {AC_SRC_OVER, 0, opacity, 0});
    if (t < PanelMotion::handoff) {
        const auto travel = t / PanelMotion::handoff;
        const int shift = int(travel * 4 * p.dpi / 96 + .5);
        const BYTE oldAlpha = BYTE((1. - travel) * 255. + .5);
        AlphaBlend(dc, x, y + (p.motion.returning ? shift : 0), w, h - shift,
                   source, 0, p.motion.returning ? 0 : shift, w, h - shift,
                   {AC_SRC_OVER, 0, oldAlpha, 0});
    }
    SelectObject(source, old);
    DeleteDC(source);
}

void paint(Panel& p, HDC output, const RECT& dirty) {
    if (IsRectEmpty(&dirty))
        return;
    RECT size{};
    GetClientRect(p.window, &size);
    const auto bars = scaled(meterBars, p.dpi);
    const auto strip = scaled(meterStrip, p.dpi);
    // A moving body cannot use a fixed meter/dial rectangle. Re-enable the
    // small blits on the first settled frame.
    const bool mixer = p.page == Page::mixer && !p.motion.page;
    const bool barsOnly = mixer && EqualRect(&dirty, &bars) && !p.flip.moving() && p.showMeter();
    const bool stripOnly = mixer && EqualRect(&dirty, &strip);
    const auto dial = scaled(dialArea, p.dpi);
    const bool dialOnly = mixer && !p.placement.mini && EqualRect(&dirty, &dial);
    const auto score = scaled(scoreArea, p.dpi);
    const bool scoreOnly = !p.motion.page && p.page == Page::recovery && p.tab == DiagnosticTab::listen &&
                           !p.diagnosis.time.empty() && p.test && EqualRect(&dirty, &score);
    const auto light = scaled(updateLightArea, p.dpi);
    const bool lightOnly = p.page == Page::updates && !p.motion.page && EqualRect(&dirty, &light);
    auto& cache = p.paintCache;
    if (!cache.dc)
        cache.dc = CreateCompatibleDC(output);
    auto dc = cache.dc;
    if (!dc)
        return;
    if ((barsOnly || stripOnly) && !cache.strip)
        cache.strip = CreateCompatibleBitmap(output, strip.right - strip.left, strip.bottom - strip.top);
    auto bitmap = barsOnly || stripOnly
                      ? cache.strip
                      : CreateCompatibleBitmap(output, dirty.right - dirty.left, dirty.bottom - dirty.top);
    if (!bitmap)
        return;
    auto old = SelectObject(dc, bitmap);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, p.placement.w(), p.placement.h(), nullptr);
    SetViewportExtEx(dc, size.right, size.bottom, nullptr);
    SetViewportOrgEx(dc, -dirty.left, -dirty.top, nullptr);
    Face(p, dc).draw(dialOnly ? Face::Part::knob : barsOnly ? Face::Part::meters : stripOnly ? Face::Part::strip :
                     scoreOnly ? Face::Part::score : lightOnly ? Face::Part::update : Face::Part::full);
    SetMapMode(dc, MM_TEXT);
    SetViewportOrgEx(dc, 0, 0, nullptr);
    overlay(p, dc, dirty);
    BitBlt(output, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top, dc, 0, 0,
           SRCCOPY);
    SelectObject(dc, old);
    if (bitmap != cache.strip)
        DeleteObject(bitmap);
}

int exportPanel(const wchar_t* file) {
    if (GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES)
        return ERROR_FILE_EXISTS;
    Panel p;
    p.hardware = devices();
    auto wanted = preferred();
    if (!p.hardware.empty()) {
        p.selected = selectDevice(p.hardware, wanted);
        p.selection.id = wanted.empty() ? p.selected.id : wanted;
        p.badge = deviceBadge(p.selection.id, p.hardware);
        p.singleAsio = ownsAsio(p.hardware, p.selected);
        p.audio.bind(probeEndpoint(p.selected.id, false));
        p.outputActive = p.audio.active();
        p.capture = !probeEndpoint(p.selected.id, true, false).id.empty();
        p.knob = p.audio.gain;
    }
    p.asio = readAsio();
    p.asio.device.clear();
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(file, GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(width, height)))
        return ERROR_WRITE_FAULT;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(frame->SetPixelFormat(&format)) || format != GUID_WICPixelFormat24bppBGR)
        return ERROR_BAD_FORMAT;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    void* pixels{};
    HDC dc = CreateCompatibleDC(nullptr);
    auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap) {
        DeleteDC(dc);
        return ERROR_OUTOFMEMORY;
    }
    auto old = SelectObject(dc, bitmap);
    Face(p, dc).draw();
    GdiFlush();
    auto hr = frame->WritePixels(height, width * 3, width * height * 3, static_cast<BYTE*>(pixels));
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return SUCCEEDED(hr) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()) ? 0
                                                                                       : ERROR_WRITE_FAULT;
}
} // namespace deck
