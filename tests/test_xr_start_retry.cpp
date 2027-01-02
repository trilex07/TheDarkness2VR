// Start policy, then the real x86 OpenXR loader with a fake runtime whose headset appears late.
#include "../src/xr_start_retry.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
using xr_start::Retry; using xr_start::Runtime; using xr_start::Selection;

static XrResult Create(XrInstance* instance) {
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(info.applicationInfo.applicationName, "start-test");
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34);
    return xrCreateInstance(&info, instance);
}
static XrResult System(XrInstance instance) {
    XrSystemGetInfo info{XR_TYPE_SYSTEM_GET_INFO}; info.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId id{}; return xrGetSystem(instance, &info, &id);
}
int main() {
    const std::vector<Runtime> two{{L"C:\\vr\\steamxr_win32.json", true}, {L"C:\\vr\\oculus_openxr_32.json", false}};
    {   // Timing: at once, every 3 s, then every 10 s, then the end.
        Retry r; CHECK(r.Due(1000)); r.Failed(true, true, 1000);
        CHECK(!r.Due(3999) && r.Due(4000)); r.Failed(true, true, 62000); CHECK(!r.Due(71999) && r.Due(72000));
        r.Failed(true, true, 1000 + Retry::kGiveUpMs); CHECK(!r.Pending() && !r.Due(~0ull));
    }
    {   // No headset: the system's runtime keeps its turns, the only neighbour used is one that already runs.
        Retry r; int system = 0, steam = 0;
        for (int i = 0; i < 12; ++i) {
            const auto m = r.Choose(two); CHECK(m != two[1].manifest);
            if (i < 3) CHECK(m.empty());
            m.empty() ? ++system : ++steam; r.Failed(true, m.empty(), 1000);
        }
        CHECK(system >= 6 && steam >= 4);
        Retry alone; for (int i = 0; i < 12; ++i) { CHECK(alone.Choose({{two[1].manifest, false}}).empty()); alone.Failed(true, true, 1000); }
    }
    {   // The system's runtime cannot be loaded: every registered one gets a turn from the second attempt on.
        Retry r; CHECK(r.Choose(two).empty()); r.Failed(false, true, 1000);
        CHECK(r.Choose(two) == two[0].manifest); r.Failed(true, false, 1000);
        CHECK(r.Choose(two) == two[1].manifest); r.Failed(true, false, 1000); CHECK(r.Choose(two).empty());
    }
    CHECK(!std::wcscmp(xr_start::HeadsetProcess(L"X:\\SteamVR\\STEAMXR_WIN32.json"), L"vrserver.exe") && !xr_start::HeadsetProcess(L"other.json"));
    CHECK(!std::wcscmp(xr_start::HeadsetProcess(L"C:/a/virtualdesktop-openxr-32.json"), L"VirtualDesktop.Streamer.exe"));
    {   // The very first attempt: a Quest on Virtual Desktop while the system's default is SteamVR or Meta Link.
        const std::wstring steam = L"C:\\vr\\steamxr_win32.json", meta = L"C:\\vr\\oculus_openxr_32.json", vd = L"C:\\vr\\virtualdesktop-openxr-32.json";
        using xr_start::Early;
        CHECK(Early(steam, false, {{meta, false}, {vd, true}}) == vd && Early(meta, false, {{steam, false}, {vd, true}}) == vd);
        CHECK(Early(steam, true, {{meta, false}, {vd, true}}).empty());           // SteamVR runs: the player's choice stays
        CHECK(Early(steam, false, {{meta, false}, {vd, false}}).empty());         // nothing runs: as before
        CHECK(Early(meta, false, {{vd, true}, {steam, true}}) == steam);          // proof of a headset beats the Streamer
        CHECK(Early(L"C:\\vr\\other.json", false, {{vd, true}}).empty() && Early(L"", false, {{vd, true}}).empty());
        Retry r; r.Failed(true, false, 1000);                       // no headset there: back to the default
        CHECK(r.Choose({{vd, true}}).empty()); r.Failed(true, true, 1000); CHECK(r.Choose({{vd, true}}).empty());
        r.Failed(true, true, 1000); CHECK(r.Choose({{vd, true}}) == vd);
    }
    for (const auto& other : xr_start::OtherRuntimes()) std::printf("registered: %ls running=%d\n", wcsrchr(other.manifest.c_str(), L'\\') + 1, other.running);

    // Real loader. The fake runtime sits beside this program.
    wchar_t self[MAX_PATH]{}; GetModuleFileNameW(nullptr, self, MAX_PATH); std::wstring dir(self); dir.resize(dir.find_last_of(L'\\') + 1);
    const std::wstring good = dir + L"fake_runtime.json", missing = dir + L"fake_missing.json";
    std::ofstream(good) << "{\"file_format_version\":\"1.0.0\",\"runtime\":{\"library_path\":\".\\\\fake_xr_runtime.dll\"}}";
    std::ofstream(missing) << "{\"file_format_version\":\"1.0.0\",\"runtime\":{\"library_path\":\".\\\\not_there.dll\"}}";
    {   // What the mod did before: the failed instance stays, so a second try can never work.
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", good.c_str());
        XrInstance first{}, second{}; CHECK(XR_SUCCEEDED(Create(&first)) && System(first) == XR_ERROR_FORM_FACTOR_UNAVAILABLE);
        CHECK(XR_FAILED(Create(&second))); xrDestroyInstance(first);
    }
    {   // Now: broken system runtime, then the neighbour, whose headset appears at the third attempt.
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", missing.c_str());
        Selection respected; CHECK(respected.Apply(Retry{}, {{good, true}}).empty()); // a preset value wins
        wchar_t kept[MAX_PATH]{}; GetEnvironmentVariableW(L"XR_RUNTIME_JSON", kept, MAX_PATH); CHECK(missing == kept);
        XrInstance instance{}; CHECK(XR_FAILED(Create(&instance)));
        Retry r; r.Failed(false, true, 1000); int attempts = 1; bool ready = false;
        for (ULONGLONG now = 1000; r.Pending() && !ready; now += 500) {
            if (!r.Due(now)) continue;
            if (attempts == 3) SetEnvironmentVariableA("FAKE_XR_HEADSET", "1");
            const auto m = r.Choose({{good, true}});
            SetEnvironmentVariableW(L"XR_RUNTIME_JSON", m.empty() ? missing.c_str() : m.c_str());
            const bool created = XR_SUCCEEDED(Create(&instance)); ready = created && XR_SUCCEEDED(System(instance)); ++attempts;
            if (!ready) { if (created) xrDestroyInstance(instance); r.Failed(created, m.empty(), now); }
        }
        CHECK(ready && attempts >= 4 && attempts <= 5); xrDestroyInstance(instance);
    }
    std::printf("XR start retry PASS\n");
    return 0;
}
