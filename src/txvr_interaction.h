#pragma once
#include <cmath>

namespace txvr::interaction {
enum class ThrowMode { Game, Aim, Motion };
struct Vector { float x,y,z; };
struct Release {
    ThrowMode mode=ThrowMode::Game;
    Vector direction{};
    explicit operator bool() const { return mode!=ThrowMode::Game; }
};

// Called once after ownership is verified. A manual release replaces direction
// only. The host retains its launch speed, collision, spin and gravity.
inline Release choose(ThrowMode mode,bool object,bool swing,Vector velocity,Vector aim) {
    if(!object || !swing || (mode!=ThrowMode::Aim && mode!=ThrowMode::Motion))return {};
    const float speed=std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z);
    if(!(speed>=.8f && speed<=15.f))return {};
    if(mode==ThrowMode::Motion)return {mode,{velocity.x/speed,velocity.y/speed,velocity.z/speed}};
    const float length=std::sqrt(aim.x*aim.x+aim.y*aim.y+aim.z*aim.z);
    if(!(length>=.5f && length<=1.5f))return {};
    return {mode,{aim.x/length,aim.y/length,aim.z/length}};
}
}
