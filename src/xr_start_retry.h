#pragma once
// When and with which OpenXR runtime the mod tries to reach the headset.
//
// The mod used to try once, on the first rendered frame. With SteamVR or Meta Link still starting, or the headset
// asleep, the game then stayed flat until a restart. Only "no instance" and "no headset" are retried. The caller
// destroys the instance after each failure, because the loader allows one instance at a time.
//
// The runtime is the system's x86 choice. Another registered runtime is used only if that choice cannot be loaded, or
// if it found no headset several times while the other one's own headset software is already running. So the mod never
// starts a second VR system. The choice lives in this process' XR_RUNTIME_JSON; the registry is only read.
#include <windows.h>
#include <tlhelp32.h>
#include <openxr/openxr.h>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>
#pragma comment(lib, "advapi32.lib")

namespace xr_start {

struct Runtime {
    std::wstring manifest;
    bool running{}; // its headset software runs already
};

class Retry {
public:
    static constexpr ULONGLONG kFirstMinuteMs = 3000, kLaterMs = 10000, kGiveUpMs = 3ull * 60 * 1000;
    static constexpr unsigned kPatience = 3; // attempts without a headset before a neighbour runtime gets a turn

    bool Due(ULONGLONG now) const { return !finished_ && (!attempts_ || now >= next_); }
    bool Pending() const { return !finished_; }
    unsigned Attempts() const { return attempts_; }
    void Finish() { finished_ = true; }

    // Manifest for this attempt. Empty: leave the choice to the loader.
    std::wstring Choose(const std::vector<Runtime>& others) const {
        const bool unusable = attempts_ && !runtimeAnswered_;
        const bool noHeadset = attempts_ >= kPatience && runtimeAnswered_;
        if (!unusable && !noHeadset) return {};
        std::vector<std::wstring> usable;
        for (const auto& other : others)
            if (other.running || unusable) usable.push_back(other.manifest);
        if (usable.empty()) return {};
        // Take turns, the system's own runtime included.
        const std::size_t turn = (attempts_ - (unusable ? 1u : kPatience)) % (usable.size() + 1);
        return turn < usable.size() ? usable[turn] : std::wstring();
    }

    // answered: xrCreateInstance worked, only the headset was missing. systemChoice: Choose returned empty.
    void Failed(bool answered, bool systemChoice, ULONGLONG now) {
        if (!attempts_++) first_ = now;
        if (systemChoice) runtimeAnswered_ = answered;
        next_ = now + (now - first_ < 60000 ? kFirstMinuteMs : kLaterMs);
        if (now - first_ >= kGiveUpMs) finished_ = true;
    }

private:
    unsigned attempts_{};
    ULONGLONG first_{}, next_{};
    bool runtimeAnswered_ = true, finished_{};
};

inline bool EndsWith(std::wstring text, const wchar_t* tail) {
    const std::size_t size = std::wcslen(tail);
    return text.size() >= size && !_wcsicmp(text.c_str() + text.size() - size, tail);
}
// The process that must run for this runtime to have a headset, or null if unknown.
// OVRServer_x64.exe is a background service that runs without a headset, the Dash does not.
inline const wchar_t* HeadsetProcess(const std::wstring& manifest) {
    if (EndsWith(manifest, L"steamxr_win32.json")) return L"vrserver.exe";
    if (EndsWith(manifest, L"oculus_openxr_32.json")) return L"OculusDash.exe";
    if (EndsWith(manifest, L"virtualdesktop-openxr-32.json")) return L"VirtualDesktop.Server.exe";
    return nullptr;
}
inline bool ProcessRunning(const wchar_t* name) {
    if (!name) return false;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry))
        found = !_wcsicmp(entry.szExeFile, name);
    CloseHandle(snapshot);
    return found;
}

// Registered, enabled x86 runtimes other than the active one.
inline std::vector<Runtime> OtherRuntimes() {
    std::vector<Runtime> result;
    wchar_t active[1024]{};
    DWORD size = sizeof(active);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime",
                     RRF_SUBKEY_WOW6432KEY | RRF_RT_REG_SZ, nullptr, active, &size) != ERROR_SUCCESS) active[0] = 0;
    HKEY key{};
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1\\AvailableRuntimes", 0,
                      KEY_QUERY_VALUE | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS) return result;
    for (DWORD i = 0; i < 32; ++i) {
        wchar_t path[1024]{};
        DWORD length = _countof(path), type{}, disabled = 1;
        size = sizeof(disabled);
        const LSTATUS status = RegEnumValueW(key, i, path, &length, nullptr, &type, reinterpret_cast<BYTE*>(&disabled), &size);
        if (status == ERROR_NO_MORE_ITEMS) break;
        if (status != ERROR_SUCCESS || type != REG_DWORD || disabled || !length || !_wcsicmp(path, active)) continue;
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) continue;
        result.push_back({path, ProcessRunning(HeadsetProcess(path))});
    }
    RegCloseKey(key);
    return result;
}

// Owns XR_RUNTIME_JSON for the attempts. A value set by the player, a launcher or a lab run always wins.
class Selection {
public:
    // Call before the first OpenXR loader call of an attempt. Returns the chosen manifest, empty for the system's.
    std::wstring Apply(const Retry& retry, const std::vector<Runtime>& others) {
        if (!checked_) {
            checked_ = true;
            foreign_ = GetEnvironmentVariableW(L"XR_RUNTIME_JSON", nullptr, 0) != 0;
        }
        if (foreign_) return {};
        const std::wstring manifest = retry.Choose(others);
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", manifest.empty() ? nullptr : manifest.c_str());
        return manifest;
    }
private:
    bool checked_{}, foreign_{};
};

}  // namespace xr_start
