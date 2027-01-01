#pragma once
#include "txvr_gaze_trim.h"
#include <algorithm>
namespace txvr {
// Five fixations estimate a constant angular bias, not distortion or pupil geometry.
struct Calibration {
    struct Ray { float x,y,z; };
    enum class Result { Next, Retry, MixedDevice, Inconsistent, Ready };
    unsigned count=0;
    txeye::Device device{};
    int right=0, up=0;
    float dx[5]{},dy[5]{};
    static bool valid(Ray r) {
        const float n=r.x*r.x+r.y*r.y+r.z*r.z;
        return n>.98f && n<1.02f && r.z<-.25f;
    }
    static float median(const float* v) {
        float a[5];std::copy_n(v,5,a);std::sort(a,a+5);return a[2];
    }
    Result add(txeye::Device source,Ray target,Ray measured) {
        if(count>=5 || !valid(target) || !valid(measured))return Result::Retry;
        if(count && device!=source)return Result::MixedDevice;
        constexpr float scale=1800.f/3.14159265358979323846f;
        const auto yaw=[](Ray a){return std::atan2(a.x,-a.z);};
        const auto pitch=[](Ray a){return std::atan2(a.y,-a.z);};
        const float x=(yaw(target)-yaw(measured))*scale;
        const float y=(pitch(target)-pitch(measured))*scale;
        if(std::fabs(x)>65 || std::fabs(y)>65)return Result::Retry;
        device=source;dx[count]=x;dy[count]=y;
        if(++count<5)return Result::Next;
        right=int(std::round(median(dx)));up=int(std::round(median(dy)));
        unsigned agree=0;
        for(unsigned i=0;i<5;++i)
            if(std::hypot(dx[i]-right,dy[i]-up)<=15.f)++agree;
        if(agree<4 || std::abs(right)>50 || std::abs(up)>50)return Result::Inconsistent;
        return Result::Ready;
    }
};
}
