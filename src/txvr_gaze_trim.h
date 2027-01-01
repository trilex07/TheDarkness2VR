#pragma once
#include "tx_eye_status.h"
#include <cstdlib>

namespace txvr {
// Corrections in tenths of a degree. Positive horizontal is right, positive vertical is up.
// Construct only while loading a profile. No trigonometry, allocation or I/O on the gaze path.
struct GazeTrim {
    float cx=1, sx=0, cy=1, sy=0;
    static int parse(const char* text) {
        if(!text || !*text) return 0;
        char* end=nullptr;
        const long value=std::strtol(text,&end,10);
        return *end || value < -50 || value > 50 ? 0 : int(value);
    }
    static GazeTrim fromText(const char* right,const char* up) {
        constexpr float step=3.14159265358979323846f/1800.f;
        const float x=parse(right)*step, y=parse(up)*step;
        return {std::cos(x),std::sin(x),std::cos(y),std::sin(y)};
    }
    // Call only for validated, normalized directions in OpenXR VIEW coordinates.
    void apply(float& x,float& y,float& z) const {
        if(sx==0 && sy==0) return;
        const float horizontal=cx*x-sx*z, depth=sx*x+cx*z;
        const float vertical=cy*y-sy*depth, forward=sy*y+cy*depth;
        if(forward>-.15f) return;
        x=horizontal; y=vertical; z=forward;
    }
};
struct GazeProfiles {
    GazeTrim generic,quest,pimax,frame,sony;
    const GazeTrim& get(txeye::Device device) const {
        switch(device) {
        case txeye::Device::Quest:return quest;
        case txeye::Device::Pimax:return pimax;
        case txeye::Device::Frame:return frame;
        case txeye::Device::Sony:return sony;
        default:return generic;
        }
    }
};
}
