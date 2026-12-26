#pragma once
#include <atomic>
#include <windows.h>

// The optional desktop panel creates one local auto-reset event per enabled
// channel. No game loads the vendor DLL or waits for the Player.
namespace trilex_vest {
inline void cue(const wchar_t* channel, unsigned quietMs=110, bool edge=false) noexcept {
    // One source per translation unit. Suppress repeated HUD draws and rumble samples.
    static std::atomic<ULONGLONG> last{0};
    const ULONGLONG now=GetTickCount64();
    auto prev=last.load(std::memory_order_relaxed);
    if(edge) prev=last.exchange(now,std::memory_order_relaxed);
    if(prev && now-prev<quietMs)return;
    if(!edge && !last.compare_exchange_strong(prev,now,std::memory_order_relaxed))return;
    const DWORD saved=GetLastError();
    HANDLE signal=OpenEventW(EVENT_MODIFY_STATE,FALSE,channel);
    if(signal){SetEvent(signal);CloseHandle(signal);}
    SetLastError(saved);
}
}
