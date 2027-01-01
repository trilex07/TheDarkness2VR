#pragma once
#include <cmath>
#include <cstdint>

namespace txvr::reload {
enum class Mode { Off, Assisted, Manual };
enum class Feed { Box, Tube };
enum class Phase { Neutral, Ready, Extract, Pouch, Carry, Slide, Rack, Waiting };
enum class Event { None, Extract, Removed, PickedUp, Seated, Slide, Request, Confirmed, Cancelled };
struct Point {float x=0,y=0,z=0;};
struct Frame {
    std::uint64_t time=0,weapon=0; // monotonic ms, stable host identity
    Mode mode=Mode::Off;
    Feed feed=Feed::Box;
    int rounds=-1,capacity=-1,reserve=-1;
    Point hand{}; // off-hand in gun space: +X right, +Y up, -Z forward, metres
    float pouchDistance=-1;
    bool enabled=false; // tracked, game owns input, weapon and off-hand available
};
// 64x64 premultiplied BGRA, transparent outside the symbol.
inline std::uint32_t markerPixel(unsigned marker,int x,int y){
    const int dx=std::abs(x-32);
    if(marker==1 && dx<=11 && y>=5 && y<=58) {
        if(y<12)return 0xffffce62u;
        if(y>=53 || dx>8)return 0xffd0e6f4u;
        return (y%9==0 && dx<5)?0xff93adbau:0xff385168u;
    }
    if(marker==2 && dx<=8 && y>=10 && y<=53)
        return y<14 || y>43?0xffffce62u:0xffeb432fu;
    if(marker==3 || marker==4) {
        const int row=marker==3?y:63-y;
        if((row>=9 && row<=38 && dx<=4) || (row>=34 && row<=54 && dx<=54-row))
            return marker==3?0xffffb635u:0xff60e3ffu;
    }
    return 0;
}
struct Geometry {
    Point well{0,-.08f,0},slide{0,.05f,0};
    float wellRadius=.09f,slideRadius=.09f;
};
inline float distance(Point a,Point b){
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return std::sqrt(x*x+y*y+z*z);
}
// The adapter owns physical parts, button delivery and ammo. A request is not
// a receipt. Only observing more rounds on the same weapon confirms a load.
class Motion {
    Phase phase_=Phase::Neutral;
    Frame begin_{};
    Point anchor_{};
    std::uint64_t since_=0,last_=0;
    bool dwelling_=false,below_=false;
    bool dwell(bool inside,std::uint64_t now) {
        if(!inside){dwelling_=false;return false;}
        if(!dwelling_){dwelling_=true;since_=now;}
        return now-since_>=130;
    }
    Event advance(Phase next,Event event,const Frame& f) {
        phase_=next;anchor_=f.hand;since_=f.time;dwelling_=false;below_=false;
        return event;
    }
public:
    Phase phase() const {return phase_;}
    Feed feed() const {return begin_.feed;}
    bool busy() const {return phase_!=Phase::Neutral && phase_!=Phase::Ready;}
    Event reset(){
        const bool active=busy();*this=Motion{};return active?Event::Cancelled:Event::None;
    }
    Event step(const Frame& f,const Geometry& g={}) {
        if(!f.enabled || !f.weapon || f.mode==Mode::Off || f.time<last_ ||
           f.rounds<0 || f.capacity<=0 || f.rounds>f.capacity || f.reserve<0 ||
           !(f.pouchDistance>=0 && std::isfinite(f.pouchDistance)) ||
           !(distance(f.hand,{})<2.5f))return reset();
        if(phase_!=Phase::Neutral && (f.time-last_>150 || f.weapon!=begin_.weapon ||
           f.mode!=begin_.mode || f.feed!=begin_.feed || f.capacity!=begin_.capacity))return reset();
        last_=f.time;
        if(phase_==Phase::Waiting){
            if(f.rounds>begin_.rounds){reset();return Event::Confirmed;}
            if(f.rounds!=begin_.rounds || f.time-since_>4000)return reset();
            return Event::None;
        }
        if(!f.reserve || f.rounds==f.capacity || (busy() &&
           (f.rounds!=begin_.rounds || f.time-begin_.time>8000)))return reset();
        const float well=distance(f.hand,g.well);
        const bool extract=f.mode==Mode::Manual && f.feed==Feed::Box;
        switch(phase_) {
        case Phase::Neutral:
            if(well>g.wellRadius+.045f && f.pouchDistance>.17f) {
                begin_=f;phase_=Phase::Ready;
            }
            break;
        case Phase::Ready:
            if(dwell(extract?well<=g.wellRadius:f.pouchDistance<=.125f,f.time)){
                begin_=f;
                return extract?advance(Phase::Extract,Event::Extract,f):advance(Phase::Carry,Event::PickedUp,f);
            }
            break;
        case Phase::Extract:
            if(anchor_.y-f.hand.y>=.10f && std::hypot(f.hand.x-anchor_.x,f.hand.z-anchor_.z)<.14f)
                return advance(Phase::Pouch,Event::Removed,f);
            if(well>.30f || f.time-since_>2000)return reset();
            break;
        case Phase::Pouch:
            if(dwell(f.pouchDistance<=.125f,f.time))return advance(Phase::Carry,Event::PickedUp,f);
            break;
        case Phase::Carry:
            if(f.hand.y<g.well.y-.10f)below_=true;
            if(f.pouchDistance>.17f && well<=g.wellRadius && (below_ || f.mode==Mode::Assisted)) {
                if(f.mode==Mode::Manual && !f.rounds)return advance(Phase::Slide,Event::Seated,f);
                return advance(Phase::Waiting,Event::Request,f);
            }
            break;
        case Phase::Slide:
            if(distance(f.hand,g.slide)<=g.slideRadius)return advance(Phase::Rack,Event::Slide,f);
            break;
        case Phase::Rack:
            if(f.hand.z-anchor_.z>=.09f && std::hypot(f.hand.x-anchor_.x,f.hand.y-anchor_.y)<.12f)
                return advance(Phase::Waiting,Event::Request,f);
            if(distance(f.hand,g.slide)>.30f || f.time-since_>2000)return reset();
            break;
        default:break;
        }
        return Event::None;
    }
};
}
