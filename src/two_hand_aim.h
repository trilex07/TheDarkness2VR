#pragma once
#include <openxr/openxr.h>
#include <cmath>
#include "txvr_hands.h"

namespace d2vr_twohand {
inline bool Pose(const XrPosef& right,const XrVector3f& left,XrPosef& out,int influence=100) {
    return txvr::hands::supported(right,left,out,influence);
}
inline float SupportedCone(float cone,bool supported) {
    return supported && std::isfinite(cone) && cone>0 ? cone*.5f:cone;
}
}
