#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace txvr::display {
inline unsigned slider(int x,int left,int right){
    if(right<=left)return 100;
    const auto span=int64_t(right)-left;
    return unsigned(50+5*(((int64_t(std::clamp(x,left,right))-left)*30+span/2)/span));
}
struct Size {unsigned w{},h{};};
inline Size resolution(unsigned width,unsigned height,unsigned percent,Size maximum,uint64_t pixels){
    if(percent<50 || percent>200)return {};
    const uint64_t w=uint64_t(width)*percent/100,h=uint64_t(height)*percent/100;
    if(!w || !h || w>maximum.w || h>maximum.h || w*h>pixels)return {};
    return {unsigned(w),unsigned(h)};
}
enum class Pad {Unknown,Sense,Touch};
inline Pad controller(std::string_view path){
    if(path.find("/oculus/touch_controller")!=path.npos || path.find("/meta/touch_")!=path.npos)return Pad::Touch;
    if(path.find("/sony/")!=path.npos || path.find("/playstation/")!=path.npos)return Pad::Sense;
    return Pad::Unknown;
}
struct Buttons {const wchar_t *grip,*stick,*trigger,*face;};
inline Buttons buttons(Pad pad,bool right,bool pl){
    if(pad==Pad::Sense)return right?Buttons{L"R1",L"R3",L"R2",L"\u2715 / \u25cb"}:
                                     Buttons{L"L1",L"L3",L"L2",L"\u25a1 / \u25b3"};
    return {right?(pl?L"P chwyt":L"R grip"):(pl?L"L chwyt":L"L grip"),
            right?(pl?L"P klik":L"R click"):(pl?L"L klik":L"L click"),
            right?(pl?L"P spust":L"R trigger"):(pl?L"L spust":L"L trigger"),
            pad==Pad::Touch?(right?L"A/B":L"X/Y"):(pl?L"przyciski":L"buttons")};
}
enum class Focus {Off,Fixed,Gaze};
struct Capabilities {bool txfg{},dlaa{},window{},vrs{};};
struct Request {bool txfg{},dlaa{}; Focus window{},rates{};};
struct Gaze {float u=.5f,v=.5f;bool fresh=false;};
struct Plan {bool txfg,dlaa; Focus window,rates;Gaze gaze;};
inline Plan plan(Request r,Capabilities c,Gaze g){
    if(!g.fresh || !(g.u>=0 && g.u<=1 && g.v>=0 && g.v<=1))g={};
    const auto mode=[&](Focus m,bool supported){
        if(!supported)return Focus::Off;
        return m==Focus::Gaze && !g.fresh?Focus::Fixed:m;
    };
    return {r.txfg&&c.txfg,r.dlaa&&c.dlaa,mode(r.window,r.dlaa&&c.dlaa&&c.window),mode(r.rates,c.vrs),g};
}
// Classify a VRS tile centre in eye pixels. The host chooses supported hardware rates.
inline unsigned ring(const Plan& p,Size eye,float x,float y,float inner,float outer){
    if(p.rates==Focus::Off || !eye.w || !eye.h || !(inner>0 && outer>inner))return 0;
    const auto centre=p.rates==Focus::Gaze?p.gaze:Gaze{};
    const float d=std::hypot(x-centre.u*eye.w,y-centre.v*eye.h);
    return d>=outer?2u:d>=inner?1u:0u;
}
} // namespace txvr::display
