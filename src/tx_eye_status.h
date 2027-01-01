#pragma once
#include <chrono>
#include <mutex>
#include <cstring>
#include <cmath>
namespace txeye {
enum class Device { Unknown, Quest, Pimax, Frame, Sony };
inline Device identify(const char* name) {
    char lower[256]{};
    for (unsigned i=0; name && name[i] && i<255; ++i)
        lower[i]=name[i]>='A' && name[i]<='Z' ? char(name[i]+32) : name[i];
    auto has=[&](const char* s){return std::strstr(lower,s)!=nullptr;};
    if(has("quest pro")||has("quest_pro")||has("questpro")) return Device::Quest;
    if(has("pimax")||has("p1max")) return Device::Pimax;
    if(has("steam frame")||has("steam_frame")||has("steamframe")) return Device::Frame;
    if(has("psvr2")||has("ps vr2")||has("playstation vr2")||has("psvr 2")) return Device::Sony;
    return Device::Unknown;
}
using Clock=std::chrono::steady_clock;
struct Cache {
    Clock::time_point xr{}, ps{};
    Device device{};
    float ray[3]{};
};
inline Cache cache;
inline std::mutex guard;
inline void toolkit(bool valid=true) {
    std::lock_guard<std::mutex> lock(guard);
    cache.ps=valid?Clock::now():Clock::time_point{};
}
inline bool fresh(Clock::time_point t) {
    return t!=Clock::time_point{} && Clock::now()-t<std::chrono::milliseconds(100);
}
inline bool read(float* out=nullptr, unsigned* age=nullptr, Device* device=nullptr) {
    std::lock_guard<std::mutex> lock(guard);
    if(!fresh(cache.xr)) return false;
    if(device) *device=cache.device;
    if(out) std::memcpy(out,cache.ray,sizeof cache.ray);
    if(age) *age=unsigned(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-cache.xr).count());
    return true;
}
inline const char* status() {
    std::lock_guard<std::mutex> lock(guard);
    if(!fresh(cache.xr)&&!fresh(cache.ps)) return "";
    switch(fresh(cache.xr)?cache.device:Device::Sony) {
    case Device::Quest:return "Eye tracking available - Meta Quest Pro";
    case Device::Pimax:return "Eye tracking available - Pimax";
    case Device::Frame:return "Eye tracking available - Steam Frame";
    case Device::Sony:return "Eye tracking available - PSVR2";
    default:return "Eye tracking available - OpenXR";
    }
}
inline const wchar_t* wide() {
    thread_local wchar_t w[64];
    const char* s=status();
    for(unsigned i=0;i<64;++i) if(!(w[i]=wchar_t(s[i]))) break;
    return w;
}
}
