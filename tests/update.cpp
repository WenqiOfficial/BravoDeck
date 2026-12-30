#include "app/update.h"
#include <objbase.h>
#include <cstdio>
using namespace deck;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #x); return 1; } } while (false)

int main() {
    using namespace updates;
    CHECK(current == version(APP_VERSION) && version(L"0.10.0") > version(L"0.9.99"));
    CHECK(valid(version(L"0.0.0")) && label(version(L"11.2.123")) == L"11.2.123");
    for (auto bad : {L"", L"1.2", L"01.2.3", L"1..3", L"1.2.3-rc", L"1.2.3/", L"1.2.3.4", L"1.1000.0"})
        CHECK(!version(bad));
    CHECK(!valid(0) && !valid(259) && !valid(0xc0000005) && !valid(0x7fffffff));
    CHECK(parseLocation(L"https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.5.0") == version(L"0.5.0"));
    CHECK(!parseLocation(L"https://github.com/other/BravoDeck/releases/tag/v9.0.0"));
    CHECK(!parseLocation(L"https://github.com/WenqiOfficial/BravoDeck/releases/tag/v1.0.0?x"));
    CHECK(remaining(200000, 0) == 0 && remaining(200000, 200001) == 0);
    CHECK(remaining(200000, 200000) == day && remaining(200000, 200000 - day + 1) == 1);
    CHECK(remaining(200000, 200000 - day) == 0);
    View view{State::done, current};
    CHECK(!view.newer() && view.releaseUrl() == history);
    view.remote = version(L"0.0.0");
    CHECK(!view.newer() && view.releaseUrl() == history);
    view = {State::failed};
    CHECK(!view.newer() && view.releaseUrl() == latest);
    view.state = State::done;
    view.remote = version(L"999.999.999");
    CHECK(view.newer() && view.releaseUrl() == wstring(release) + L"999.999.999");
    view.state = State::downloading;
    CHECK(view.working() && view.busy() && view.newer());
    view.state = State::opened;
    CHECK(!view.working() && view.busy());
    view.state = State::downloadFailed;
    CHECK(!view.working() && !view.busy() && view.newer());
    view = {State::checking};
    CHECK(view.working() && view.busy() && !view.newer());
    CHECK(allowedAsset(L"https://release-assets.githubusercontent.com/path?token=abc"));
    CHECK(!allowedAsset(L"http://release-assets.githubusercontent.com/path"));
    CHECK(!allowedAsset(L"https://release-assets.githubusercontent.com.other.test/path"));

    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    const std::string package = R"({"name":"BravoDeck-Windows-x64-Setup.exe","size":3,"state":"uploaded",)"
                                R"("digest":"sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"})";
    const auto json = R"({"draft":false,"prerelease":false,"tag_name":"v1.2.3","assets":[)" + package + "]}";
    auto read = [](const std::string& text, DWORD code = version(L"1.2.3")) {
        return metadata({text.begin(), text.end()}, code);
    };
    auto replace = [&](const std::string& before, const std::string& after) {
        auto copy = json;
        copy.replace(copy.find(before), before.size(), after);
        return read(copy);
    };
    auto asset = read(json);
    CHECK(asset.size == 3 && asset.digest.size() == 64);
    std::vector<BYTE> bytes{'a','b','c'};
    CHECK(matches(bytes, asset));
    bytes.back() = 'd';
    CHECK(!matches(bytes, asset));
    bytes.pop_back();
    CHECK(!matches(bytes, asset));
    CHECK(!read(json, version(L"1.2.4")).size && !read("not json").size);
    CHECK(!replace("false", "true").size && !replace("prerelease\":false", "prerelease\":true").size);
    CHECK(!replace("uploaded", "new").size && !replace("Setup.exe", "Other.exe").size);
    CHECK(!replace("size\":3", "size\":16777217").size && !replace("size\":3", "size\":0").size);
    CHECK(!replace("sha256:", "sha512:").size && !replace("ba78", "xy78").size);
    CHECK(!replace(package, package + "," + package).size);
    CoUninitialize();
    return 0;
}
