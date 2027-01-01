#pragma once
#include <cmath>
namespace txvr::wheel {
// ------------------------------------------------------------ hand sector
// Planar offset of the hand from the wheel centre: u right, v DOWN, metres.
// Slot 0 is at the top, slots proceed clockwise (matches
// the wheel texture). Returns -1 inside the dead zone.
inline int SectorFromOffset(float u,float v,int count,float deadM) {
    if(count<1 || count>8 || !(std::isfinite(u) && std::isfinite(v))) return -1;
    if(u*u+v*v<deadM*deadM) return -1;
    if(count==1) return 0;
    const float pi=3.14159265358979323846f;
    float a=std::atan2(u,-v);
    if(a<0) a+=2*pi;
    int s=int(std::floor((a+pi/count)*count/(2*pi)));
    return s>=count ? 0 : s;
}

// Keeps the highlighted sector until the hand clearly enters another one or
// returns inside the dead zone. touched records any highlight during an open.
struct HandPick {
    int hover=-1; bool touched=false;
    bool stickOwns=false;
    void Reset() { hover=-1; touched=false; stickOwns=false; }
    // Preserve the choice through spring-back until the wheel closes.
    bool Stick(float x,float y,int count) {
        const int sector=SectorFromOffset(x,-y,count,.45f);
        if(sector>=0) { hover=sector; touched=true; stickOwns=true; }
        return stickOwns;
    }
    void Gaze(int sector,int count) {
        if(!stickOwns && sector>=0 && sector<count) { hover=sector; touched=true; }
    }
    void Update(float u,float v,int count,float deadM) {
        if(stickOwns) return;
        const int s=SectorFromOffset(u,v,count,deadM);
        hover=s;
        if(s>=0) touched=true;
    }
};

}
