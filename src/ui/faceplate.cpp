#include "panel.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <wincodec.h>

namespace deck {
namespace {
using Color = COLORREF;
constexpr Color orange = RGB(255, 148, 66), amber = RGB(255, 182, 99), green = RGB(146, 222, 144);
constexpr Color face = RGB(43, 46, 50), ink = RGB(14, 16, 18), rim = RGB(71, 75, 79);
constexpr Color paper = RGB(238, 236, 228), sub = RGB(174, 180, 184), dim = RGB(116, 123, 127);
constexpr Color glass = RGB(17, 21, 21);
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
        bool major = i % 5 == 0;
        mark(i / 40., 61.5, major ? 68.5 : 65., major ? 1.7 : 1.2,
             dial.lit && i <= dial.position * 40 ? orange : dim);
    }
    mark(dial.position, 32., 41., 4.4, orange);
}

wstring khz(int rate) {
    if (!rate)
        return L"—";
    wstring value = std::to_wstring(rate / 1000);
    if (rate % 1000)
        value += L"." + std::to_wstring(rate % 1000 / 100);
    return value;
}

class Face {
    Panel& p;
    HDC dc;
    std::map<std::tuple<int, int, int>, HFONT> fonts;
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
    void circle(int x, int y, int r, Color c) {
        SetDCPenColor(dc, c);
        SetDCBrushColor(dc, c);
        Ellipse(dc, x - r, y + yOffset - r, x + r + 1, y + yOffset + r + 1);
    }
    void text(int x, int y, int w, int h, const wstring& value, int size, Color color,
              UINT alignment = DT_LEFT, int weight = 500, int family = 0) {
        auto& font = fonts[{size, weight, family}];
        if (!font) {
            constexpr PCWSTR faces[]{L"Microsoft YaHei UI", L"Consolas", L"Segoe UI", L"Segoe Fluent Icons"};
            font =
                CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, faces[family]);
        }
        auto previous = SelectObject(dc, font);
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
    void led(int x, int y, Color c, bool on) {
        circle(x, y + 1, 5, rim);
        circle(x, y, 5, ink);
        circle(x, y, 3, on ? c : RGB(60, 64, 65));
        if (on)
            circle(x - 1, y - 1, 1, blend(c, paper, .7));
    }
    int control(Action a, int x, int y, int w, int h, int value = 0, bool enabled = true) {
        int id = int(p.controls.size());
        p.controls.push_back({{x, y, x + w, y + h}, a, value, enabled});
        return id;
    }
    void key(Action a, int x, int y, int w, int h, const wstring& label, int value = 0, bool active = false,
             bool enabled = true, int family = 0, int size = 14) {
        int id = control(a, x, y, w, h, value, enabled);
        const bool down = p.pressed == id;
        const double t = p.hover == id && enabled ? hoverAmount : 0;
        Color top = active ? RGB(112, 72, 43) : RGB(66, 71, 76);
        Color bottom = active ? RGB(81, 52, 34) : RGB(45, 49, 54);
        rect(x, y + 1, w, h, RGB(62, 65, 68));
        rect(x, y, w, h, p.focus == id ? paper : ink);
        gradient(x + 1, y + 1, w - 2, h - 2, blend(top, paper, t * .10), blend(bottom, paper, t * .08));
        if (!enabled)
            rect(x + 1, y + 1, w - 2, h - 2, RGB(40, 43, 46));
        if (down)
            rect(x + 1, y + 1, w - 2, h - 2, RGB(33, 35, 38));
        rect(x + 2, y + 1, w - 4, 1, active ? orange : enabled && !down ? RGB(94, 101, 106) : face);
        text(x + 2, y + int(down), w - 4, h, label, size,
             !enabled ? dim
             : active ? amber
                      : paper,
             DT_CENTER, active ? 700 : 500, family);
    }
    void section(int x, int y, int w, const wstring& title, const wstring& value = L"") {
        text(x, y, w, 23, title, 14, paper, DT_LEFT, 700);
        if (!value.empty())
            text(x + 90, y, w - 90, 23, value, 12, sub, DT_RIGHT);
    }
    void header() {
        gradient(0, 0, width, 49, RGB(53, 57, 61), RGB(37, 40, 44));
        rect(0, 48, width, 1, ink);
        rect(0, 49, width, 1, rim);
        int bars[]{10, 18, 25, 14};
        for (int i = 0; i < 4; ++i)
            rect(20 + i * 6, 24 - bars[i] / 2, 4, bars[i], orange);
        text(51, 0, 157, 48, L"BravoDeck", 23, paper, DT_LEFT, 700, 2);
        int picker = control(Action::select, 188, 8, 237, 32);
        well(188, 9, 237, 30, glass);
        led(203, 24, green, p.audio.active());
        text(216, 9, 175, 30, p.selected.id.empty() ? L"选择设备" : p.selected.name, 14,
             p.hover == picker || p.focus == picker ? amber : paper);
        stroke(402, 22, 407, 27, sub);
        stroke(407, 27, 413, 21, sub);
        constexpr Action actions[]{Action::options, Action::minimize, Action::close};
        constexpr PCWSTR icons[]{L"\uE713", L"\uE921", L"\uE8BB"};
        for (int i = 0; i < 3; ++i) {
            int x = 443 + 42 * i;
            auto id = control(actions[i], x, 5, 40, 38);
            bool warm = id == p.hover || id == p.focus || (i == 0 && p.page == Page::settings);
            text(x, 4, 40, 40, icons[i], 16, warm ? orange : sub, DT_CENTER, 400, 3);
        }
    }

    void digit(int x, int y, wchar_t c, Color lit) {
        constexpr int masks[]{63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
        int mask = c == '-' ? 64 : masks[c - L'0'];
        for (int i = 0; i < 7; ++i) {
            Color color = mask & (1 << i) ? lit : RGB(45, 40, 33);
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
    void digits(int x, int y, const wstring& value) {
        for (wchar_t ch : value) {
            if (ch == L'.') {
                rect(x - 1, y + 40, 4, 4, amber);
                x += 7;
            } else {
                digit(x, y, ch, amber);
                x += 30;
            }
        }
    }
    void display() {
        well(19, 67, 375, 179, RGB(9, 11, 12));
        gradient(23, 71, 367, 171, RGB(25, 29, 28), RGB(13, 17, 17));
        text(39, 79, 165, 19, p.input ? L"INPUT  /  kHz" : L"OUTPUT  /  kHz", 13, sub, DT_LEFT, 600, 1);
        text(230, 79, 145, 19, L"DEPTH  /  bit", 13, sub, DT_LEFT, 600, 1);
        auto fmt = p.audio.format;
        digits(40, 105, fmt.rate ? khz(fmt.rate) : L"---");
        digits(231, 105, fmt.bits ? std::to_wstring(fmt.bits) : L"--");
        rect(207, 85, 1, 65, RGB(55, 58, 53));
        led(319, 116, green, p.audio.active());
        text(331, 106, 49, 20, L"USB", 14, p.audio.active() ? green : dim, DT_LEFT, 600, 1);
        led(319, 139, orange, p.asio.state == 4);
        text(331, 129, 49, 20, L"ASIO", 14, p.asio.state == 4 ? amber : dim, DT_LEFT, 600, 1);
        rect(39, 164, 331, 1, RGB(52, 55, 51));
        meters();
    }
    void meters() {
        gradient(55, 174, 319, 33, RGB(18, 22, 21), RGB(16, 20, 20));
        for (int c = 0; c < 2; ++c) {
            int y = 177 + c * 16;
            text(39, y - 4, 15, 18, c ? L"R" : L"L", 13, sub, DT_LEFT, 600, 1);
            for (int i = 0; i < 45; ++i) {
                Color bright = i < 35 ? green : i < 42 ? RGB(251, 191, 75) : RGB(255, 92, 57);
                bool lit = p.meter[c] * 45 > i || int(p.peak[c] * 45 + .5f) == i + 1;
                rect(57 + i * 7, y, 5, 11, lit ? bright : blend(glass, bright, .16));
            }
        }
        constexpr PCWSTR scale[]{L"-60", L"-48", L"-36", L"-24", L"-12", L"0"};
        for (int i = 0; i < 6; ++i)
            text(43 + i * 62, 209, 32, 18, scale[i], 12, sub, DT_CENTER, 400, 1);
        if (!p.audio.metered())
            text(41, 224, 320, 16, L"电平不可用", 11, dim, DT_CENTER);
    }
    void dial() {
        int id = control(Action::knob, 408, 68, 146, 143, 0, p.audio.adjustable());
        constexpr int x = 482, y = 141;
        int left = x - dialSide / 2, top = y + yOffset - dialSide / 2;
        POINT bounds[]{{left, top}, {left + dialSide, top + dialSide}};
        if (LPtoDP(dc, bounds, 2)) {
            int w = bounds[1].x - bounds[0].x, h = bounds[1].y - bounds[0].y;
            bool lit = p.audio.adjustable() && !p.audio.muted;
            bool highlighted = p.focus == id || p.hover == id;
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
        key(Action::mute, 412, 215, 67, 30, p.audio.muted ? L"已静音" : L"静音", 0, p.audio.muted,
            p.audio.adjustable(), 0, 13);
        key(Action::levels, 487, 215, 68, 30, L"声道", 0, false, p.audio.channels >= 2, 0, 13);
    }
    void mixer() {
        display();
        dial();
        rect(20, 262, 536, 1, ink);
        rect(20, 263, 536, 1, rim);
        rect(285, 282, 1, 187, ink);
        rect(286, 282, 1, 187, rim);
        auto fmt = p.audio.format;
        section(21, 276, 244, L"Windows 共享");
        key(Action::output, 158, 275, 50, 25, L"输出", 0, !p.input, true, 0, 12);
        key(Action::input, 213, 275, 50, 25, L"输入", 0, p.input, p.capture, 0, 12);
        text(21, 306, 244, 22, L"采样率  /  kHz", 12, sub);
        int n = 0;
        for (int rate : rates) {
            bool supported = p.audio.supports(rate, fmt.bits);
            if (!supported && rate != fmt.rate && (rate == 32000 || rate > 384000))
                continue;
            key(Action::rate, 21 + (n % 4) * 62, 331 + (n / 4) * 31, 57, 27, khz(rate), rate,
                rate == fmt.rate, supported, 1, 15);
            ++n;
        }
        if (n <= 8)
            text(21, 400, 244, 22, L"位深", 12, sub);
        for (int i = 0; i < 3; ++i)
            key(Action::bit, 21 + i * 83, 432, 77, 32, std::to_wstring(depths[i]) + L" bit", depths[i],
                fmt.bits == depths[i], p.audio.supports(fmt.rate, depths[i]), 1);
        section(308, 276, 247, L"ASIO",
                p.asio.state == 4 && !p.asio.device.empty() ? p.asio.device : p.asio.summary());
        if (!p.asio.installed) {
            key(Action::options, 308, 323, 244, 40, L"安装 BRAVO-HD 驱动");
            return;
        }
        text(308, 306, 246, 22, L"首选位深", 12, sub);
        for (int i = 0; i < 3; ++i)
            key(Action::asioBit, 308 + i * 83, 331, 78, 29, std::to_wstring(depths[i]) + L" bit", depths[i],
                p.asio.bits == depths[i], p.asio.allows(depths[i]), 1);
        bool canEdit = p.asio.allows(p.asio.bits);
        text(308, 370, 245, 22, L"缓冲  /  ms", 12, sub);
        for (int i = 0; i < int(buffers.size()); ++i) {
            int ms = buffers[i];
            key(Action::buffer, 308 + (i % 4) * 62, 397 + (i / 4) * 35, 58, 30, std::to_wstring(ms), ms,
                ms == p.asio.delay, canEdit, 1, 15);
        }
    }
    void settingsPage() {
        section(24, 77, 526, L"启动与恢复");
        key(Action::startup, 24, 110, 255, 38, p.startup ? L"开机启动     开" : L"开机启动     关", 0,
            p.startup);
        key(Action::automatic, 294, 110, 257, 38,
            p.automatic ? L"登录或唤醒后自动恢复     开" : L"登录或唤醒后自动恢复     关", 0, p.automatic,
            !p.selected.id.empty() || p.automatic);
        section(24, 171, 526, L"ASIO 预设", L"位深  /  缓冲");
        constexpr PCWSTR labels[]{L"低延迟   24 · 5 ms", L"日常   32 · 10 ms", L"稳定   32 · 30 ms"};
        for (int i = 0; i < 3; ++i) {
            int bits = i == 0 ? 24 : 32;
            int delay = i == 0 ? 5 : i == 1 ? 10 : 30;
            key(Action::preset, 24 + i * 179, 205, 169, 38, labels[i], delay,
                p.asio.bits == bits && p.asio.delay == delay, p.asio.allows(bits), 0, 13);
        }
        section(24, 267, 526, L"驱动与诊断", L"BravoDeck  " APP_VERSION);
        well(24, 298, 527, 98, glass);
        text(40, 304, 492, 28, L"USB    " + (p.selected.id.empty() ? L"—" : p.selected.id.substr(4, 23)), 14,
             sub, DT_LEFT, 500, 1);
        text(40, 332, 492, 28, L"WDM    " + p.selected.version + L"       ASIO    " + p.version, 14, paper,
             DT_LEFT, 500, 1);
        text(40, 360, 492, 28,
             p.selected.problem ? L"设备错误  " + std::to_wstring(p.selected.problem)
                                : p.selected.name + L"    " + p.asio.summary(),
             13, amber);
        key(Action::online, 24, 415, 169, 38, L"官方驱动安装", 0, false, !p.process);
        key(Action::offline, 203, 415, 169, 38, L"本地 ZIP / MSI", 0, false, !p.process);
        key(Action::vendor, 382, 415, 169, 38, L"Fosi 支持页");
    }
    void subpage() {
        if (p.page == Page::settings) {
            settingsPage();
            return;
        }
        if (p.page == Page::selectDevice) {
            section(24, 78, 528, L"USB 音频设备");
            if (p.hardware.empty()) {
                text(24, 132, 528, 42, L"等待连接 BRAVO-HD 设备", 16, sub, DT_CENTER);
                key(Action::options, 165, 207, 246, 42, L"驱动与诊断");
            }
            for (int i = p.listOffset; i < int(p.hardware.size()) && i < p.listOffset + 6; ++i) {
                const auto& item = p.hardware[i];
                key(Action::device, 24, 122 + 55 * (i - p.listOffset), 527, 44,
                    item.name + L"    ·    " + item.id.substr(item.id.find_last_of(L'\\') + 1), i,
                    p.selected.id == item.id, !p.process);
            }
            return;
        }
        if (p.page == Page::levels) {
            section(24, 78, 528, L"系统声道音量", p.selected.name);
            for (int i = 0; i < 2; ++i) {
                int y = 155 + 95 * i;
                auto val = p.audio.levels[i];
                text(27, y, 42, 32, i ? L"R" : L"L", 18, amber, DT_CENTER, 700, 1);
                int id = control(i ? Action::right : Action::left, 75, y, 390, 34, 0, p.audio.channels >= 2);
                well(75, y + 12, 389, 10, ink);
                rect(77, y + 14, int(384 * val), 5, orange);
                int x = 77 + int(384 * val);
                gradient(x - 6, y + 3, 13, 28, p.focus == id ? orange : paper, dim);
                rect(x, y + 5, 1, 23, ink);
                text(471, y, 78, 32, std::to_wstring(int(val * 100 + .5f)) + L"%", 16, paper, DT_CENTER, 500,
                     1);
            }
            key(Action::link, 166, 354, 244, 39, L"左右联动", 0, p.audio.linked);
            return;
        }
        section(24, 78, 528, L"设备恢复", p.selected.name);
        well(24, 123, 527, 108, glass);
        led(51, 156, green, p.audio.active());
        text(70, 136, 448, 40, p.audio.active() ? L"Windows 已识别输出端点" : L"输出端点不可用", 17, paper);
        text(70, 182, 447, 27, p.selected.id, 13, sub, DT_LEFT, 500, 1);
        text(25, 259, 523, 26, L"恢复操作会中断此设备的播放与录音。", 14, sub);
        key(Action::restart, 24, 304, 254, 44, L"重启声卡", 0, true, !p.process && !p.selected.id.empty());
        key(Action::cycle, 296, 304, 255, 44, L"重置 USB 端口", 0, false,
            !p.process && !p.selected.id.empty());
        text(25, 371, 525, 26, L"USB 重置会重新连接这台设备的全部接口。", 13, sub);
    }

  public:
    Face(Panel& owner, HDC target) : p(owner), dc(target) {
        hoverAmount = std::min(1., double(GetTickCount64() - p.animStart) / 115.);
    }
    ~Face() {
        for (auto& [key, font] : fonts)
            DeleteObject(font);
    }
    void draw(bool onlyMeters = false) {
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SelectObject(dc, GetStockObject(DC_PEN));
        if (onlyMeters) {
            meters();
            return;
        }
        p.controls.clear();
        rect(0, 0, width, height, face);
        header();
        if (!p.reducedMotion) {
            double t = std::min(1., double(GetTickCount64() - p.pageStart) / 160.);
            yOffset = int(9 * (1 - t) * (1 - t) * (1 - t));
        }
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
        if (p.message.empty() && !p.process && (p.asio.state != 4 || !main)) {
            if (onSettings)
                key(Action::exit, 20, 499, 101, 29, L"退出程序", 0, false, !p.process, 0, 13);
            else if (main)
                key(Action::sound, 20, 499, 101, 29, L"系统声音", 0, false, true, 0, 13);
            if (main && p.audio.active()) {
                const bool sk02Output = !p.input && p.selected.isSk02();
                const auto info = L"USB / " + std::to_wstring(p.audio.format.channels) + L" CH · " +
                                  (p.asio.installed ? L"BRAVO-HD" : L"Windows Audio");
                text(125, 498, sk02Output ? 189 : 322, 32, info, 13, sub, DT_CENTER, 600, 1);
                if (sk02Output) {
                    rect(318, 507, 1, 14, rim);
                    text(321, 498, 126, 32, L"机身音量同步不可用", 12, sub, DT_CENTER);
                }
            } else if (main) {
                text(133, 498, 306, 32, L"未检测到活动设备", 13, sub, DT_CENTER);
            }
        } else {
            auto message = p.message;
            if (message.empty())
                message = p.asio.summary();
            text(20, 496, 419, 36, message, 13, p.error ? RGB(255, 150, 123) : amber);
        }
        key(main ? Action::recovery : Action::back, 451, 498, 104, 32, main ? L"设备恢复" : L"返回", 0, false,
            !main || !p.selected.id.empty(), 0, 13);
        rect(0, 0, width, 1, rim);
        rect(0, height - 1, width, 1, ink);
    }
};
} // namespace

void paint(Panel& p, HDC output, const RECT& dirty) {
    RECT size{};
    GetClientRect(p.window, &size);
    auto dc = CreateCompatibleDC(output);
    auto bitmap = CreateCompatibleBitmap(output, dirty.right - dirty.left, dirty.bottom - dirty.top);
    if (!dc || !bitmap) {
        if (bitmap)
            DeleteObject(bitmap);
        if (dc)
            DeleteDC(dc);
        return;
    }
    auto old = SelectObject(dc, bitmap);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, width, height, nullptr);
    SetViewportExtEx(dc, size.right, size.bottom, nullptr);
    SetViewportOrgEx(dc, -dirty.left, -dirty.top, nullptr);
    bool metersOnly = p.page == Page::mixer && dirty.top == MulDiv(174, int(p.dpi), 96) &&
                      dirty.bottom == MulDiv(207, int(p.dpi), 96) &&
                      dirty.left == MulDiv(55, int(p.dpi), 96) && dirty.right == MulDiv(374, int(p.dpi), 96);
    Face(p, dc).draw(metersOnly);
    SetMapMode(dc, MM_TEXT);
    SetViewportOrgEx(dc, 0, 0, nullptr);
    BitBlt(output, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top, dc, 0, 0,
           SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

int exportPanel(const wchar_t* file) {
    if (GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES)
        return ERROR_FILE_EXISTS;
    Panel p;
    p.hardware = devices();
    auto wanted = preferred();
    if (!p.hardware.empty()) {
        auto chosen =
            std::find_if(p.hardware.begin(), p.hardware.end(), [&](auto& d) { return d.id == wanted; });
        p.selected = chosen == p.hardware.end() ? p.hardware.front() : *chosen;
        p.audio.connect(p.selected.id);
        Endpoint recording;
        recording.connect(p.selected.id, true);
        p.capture = recording.active();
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
