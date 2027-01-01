#pragma once
#include <cmath>
#include <cstdint>

namespace txvr::holsters {
// Body coordinates in metres, relative to eye level. X points toward the
// primary side, Y up, Z forward. The host supplies yaw-only body orientation.
struct Point {float x=0,y=0,z=0;};
enum class Slot { PrimaryHip, OtherHip, PrimaryShoulder, OtherShoulder, None };
enum class Mode { Off, Standing, Seated };
inline Point center(Slot slot,Mode mode) {
    const bool hip=slot==Slot::PrimaryHip || slot==Slot::OtherHip;
    const float sign=(slot==Slot::PrimaryHip || slot==Slot::PrimaryShoulder)?1.f:-1.f;
    if(!hip)return {sign*.23f,-.155f,.015f};
    return mode==Mode::Seated?Point{sign*.225f,-.425f,.14f}:Point{sign*.235f,-.655f,.055f};
}
inline float distance2(Point a,Point b){
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z;
}
inline Slot nearest(Point p,Mode mode,float radius) {
    Slot result=Slot::None;
    if(mode==Mode::Off)return result;
    float best=radius*radius;
    for(int i=0;i<4;i++){
        const auto s=Slot(i);
        const float d=distance2(p,center(s,mode));
        if(d<best){best=d;result=s;}
    }
    return result;
}
struct Event {Slot ready=Slot::None,draw=Slot::None;};
// Freeze the body forward axis at the ready cue. Turning the head or
// stepping back while the controller stays still must not equip anything.
class Motion {
    Point origin{},axis{};
    bool armed=false;
public:
    void anchor(Point hand,Point forward) {
        const float n=distance2(forward,{});
        armed=n>.99f && n<1.01f;
        origin=hand;axis=forward;
    }
    bool confirm(Point hand) {
        if(!armed)return false;
        armed=false;
        const float advance=(hand.x-origin.x)*axis.x+(hand.y-origin.y)*axis.y+(hand.z-origin.z)*axis.z;
        return advance>=.12f && distance2(hand,origin)<1.f;
    }
};
class Draw {
    enum class Phase {OutsideRequired,Idle,Dwell,Armed};
    Phase phase=Phase::OutsideRequired;
    Slot slot=Slot::None;
    Mode mode=Mode::Off;
    Point start{};
    std::uint64_t since=0,last=0;
public:
    void reset(){*this=Draw{};}
    Event step(Mode layout,Point hand,std::uint64_t ms,unsigned available) {
        if(layout==Mode::Off || !available || !std::isfinite(hand.x) ||
           !std::isfinite(hand.y) || !std::isfinite(hand.z) || distance2(hand,{})>2.25f) {
            reset();return {};
        }
        if(layout!=mode || ms<last || ms-last>125)reset();
        mode=layout;last=ms;
        if(phase==Phase::OutsideRequired) {
            if(nearest(hand,mode,.165f)==Slot::None)phase=Phase::Idle;
            return {};
        }
        if(phase==Phase::Idle){
            slot=nearest(hand,mode,.115f);
            if(slot!=Slot::None && (available&(1u<<unsigned(slot)))){
                phase=Phase::Dwell;since=ms;start=hand;
            }
            return {};
        }
        if(!(available&(1u<<unsigned(slot)))){reset();return {};}
        if(phase==Phase::Dwell) {
            if(distance2(hand,center(slot,mode))>.135f*.135f){reset();return {};}
            if(distance2(hand,start)>.055f*.055f){start=hand;since=ms;return {};}
            if(ms-since>=200){phase=Phase::Armed;since=ms;start=hand;return {slot,Slot::None};}
            return {};
        }
        // A deliberate forward draw. Drifting down toward the reload gesture cancels.
        if(ms-since>900 || hand.y<start.y-.135f || hand.z<start.z-.09f ||
           std::fabs(hand.x-start.x)>.39f){reset();return {};}
        if(hand.z-start.z>=.18f && ms-since>=60) {
            const Slot drawn=slot;reset();return {Slot::None,drawn};
        }
        return {};
    }
};
}
