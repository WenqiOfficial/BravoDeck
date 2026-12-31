#include "scenes/scene.h"
#include <cstdio>
#include <cstdlib>

using namespace deck;
HANDLE deck::launch(const wstring&, bool, HWND) { std::abort(); }
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); return 1; \
} } while (false)

int main() {
    Asio driver;
    driver.installed = true;
    driver.bits = 24;
    driver.delay = 5;
    driver.mask = 14;
    driver.device = L"SECRET";
    auto s = captureScene({96000, 24, 2}, driver);
    s.name = L"录音 A";
    const auto text = s.encode();
    CHECK(!text.empty() && text.find(L"SECRET") == text.npos && Scene::decode(text) == s);
    CHECK(!Scene::decode(text + L"hotkey=1") && !Scene::decode(text.substr(1)));
    CHECK(!Scene::decode(text + wchar_t(0)) && !Scene::decode(wstring(600, L'0')));
    CHECK(!Scene::decode(L"BravoDeck Scene 1\nx\n96000 24 32 6\n"));
    CHECK(!Scene::decode(L"BravoDeck Scene 1\nx\n96000 24 32 000010\n"));
    CHECK(!Scene::decode(L"BravoDeck Scene 1\nx\n99999999999999999999 24 32 5\n"));
    for (const wstring& bad : {wstring(), wstring(L"a\nb"), wstring(25,L'a'), wstring(1, wchar_t(0xd800))}) {
        Scene invalid = s;
        invalid.name = bad;
        CHECK(!invalid.valid() && invalid.encode().empty());
    }
    Snapshot state{{192000, 32, 2}, driver, true, true, true};
    state.asio.bits = 32;
    state.asio.delay = 30;
    constexpr Choices all{true, true, true};
    // An idle global driver still needs an explicit owner before any write.
    const auto sharedOnly = planScene(s, all, state);
    CHECK((sharedOnly == Results{Step::ready, Step::unavailable, Step::unavailable}));
    int formatCalls = 0, driverCalls = 0;
    commitScene(s, sharedOnly, [&](int, int) { ++formatCalls; return S_OK; },
                [&](int, int) { ++driverCalls; return AsioResult::saved; });
    CHECK(formatCalls == 1 && driverCalls == 0);
    state.asioTarget = true;
    auto result = planScene(s, all, state);
    CHECK((result == Results{Step::ready, Step::ready, Step::ready}));
    int writes = 0;
    auto failFormat = [&](int rate, int bits) {
        ++writes;
        return rate == 96000 && bits == 24 ? E_FAIL : S_OK;
    };
    auto saveDriver = [&](int bits, int delay) {
        ++writes;
        return bits == 24 && delay == 5 ? AsioResult::saved : AsioResult::failed;
    };
    const auto partial = commitScene(s, result, failFormat, saveDriver);
    CHECK((writes == 2 && partial == Results{Step::failed, Step::saved, Step::saved}));
    const auto stale = commitScene(s, result, [](int, int) { return S_FALSE; },
                                   [](int, int) { return AsioResult::conflict; });
    CHECK((stale == Results{Step::unconfirmed, Step::unconfirmed, Step::unconfirmed}));
    state.output = {};
    CHECK(planScene(s, all, state)[0] == Step::unavailable);
    state.output = {192000, 32, 2};
    state.exact = false;
    result = planScene(s, {true, false, true}, state);
    CHECK((result == Results{Step::unsupported, Step::skip, Step::ready}));
    auto one = commitScene(s, result, failFormat, [&](int bits, int delay) {
        ++writes;
        return !bits && delay == 5 ? AsioResult::busy : AsioResult::failed;
    });
    CHECK((writes == 3 && one == Results{Step::unsupported, Step::skip, Step::busy}));
    state.asio.state = 1;
    state.asioTarget = false;
    CHECK((planScene(s, all, state) == Results{Step::busy, Step::unavailable, Step::unavailable}));
    state.asioTarget = true;
    CHECK((planScene(s, all, state) == Results{Step::busy, Step::busy, Step::busy}));
    commitScene(s, planScene(s, all, state), failFormat, saveDriver);
    CHECK(writes == 3);
    state.asio.state = -1;
    CHECK(planScene(s, all, state)[1] == Step::unavailable);
    state.asio.state = 0;
    state.asio.mask = 8;
    state.idle = false;
    CHECK((planScene(s, all, state) == Results{Step::busy, Step::unsupported, Step::ready}));
    state.attached = false;
    CHECK((planScene(s, all, state) == Results{Step::unavailable, Step::unavailable, Step::unavailable}));
    state.attached = true;
    auto noDriver = captureScene(state.output, {});
    noDriver.name = L"Windows";
    CHECK(noDriver.valid() && Scene::decode(noDriver.encode()) == noDriver);
    CHECK((planScene(noDriver, all, state) == Results{Step::unchanged, Step::skip, Step::skip}));
    return 0;
}
