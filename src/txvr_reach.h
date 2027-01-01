#pragma once
#include <cmath>

namespace txvr::reach {
struct Point {float x=0,y=0,z=0;};
inline Point delta(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline float dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float length(Point p){return std::sqrt(dot(p,p));}
enum class Grip { Block, Pass, Grab };
enum class Target { Empty, Held, Unknown };

// Feed only while the option is enabled. Reset on a new owner or session.
// An empty-hand reach emits one edge. A fresh press on a held item passes
// through until release, preserving the host's own throw recognizer.
class Gesture {
    enum class Phase { Locked, Ready, Extending, Passing };
    Phase phase=Phase::Locked;
    Point start{},headStart{},lastHand{},axis{};
    double previous=-1,begin=0;
public:
    void reset(){*this=Gesture{};}
    Grip step(bool allowed,Target target,double now,float squeeze,Point hand,Point head,Point forward) {
        const double dt=now-previous;
        const float reach=length(delta(hand,head)), norm=length(forward);
        if(!allowed || !(now>=0 && std::isfinite(now)) || !(squeeze>=0 && squeeze<=1) ||
           !(reach<=1.5f && norm>=.9f && norm<=1.1f) ||
           (previous>=0 && (dt<0 || dt>.15))) {reset();return Grip::Block;}
        previous=now;
        if(squeeze<.35f){phase=Phase::Ready;return Grip::Pass;}
        if(phase==Phase::Locked)return Grip::Block;
        if(phase==Phase::Passing)return Grip::Pass;
        if(phase==Phase::Ready){
            if(squeeze<=.65f)return Grip::Block;
            if(target==Target::Held){phase=Phase::Passing;return Grip::Pass;}
            if(target!=Target::Empty){phase=Phase::Locked;return Grip::Block;}
            phase=Phase::Extending;begin=now;start=lastHand=hand;headStart=head;
            axis={forward.x/norm,forward.y/norm,forward.z/norm};
            return Grip::Block;
        }
        const float travel=length(delta(hand,lastHand));
        lastHand=hand;
        const auto move=delta(hand,start);
        const float along=dot(move,axis);
        if(target!=Target::Empty || now-begin>1.0 || travel>.20f || travel>dt*5+.002 ||
           along<-.05f || dot(move,move)-along*along>.18f*.18f) {
            phase=Phase::Locked;return Grip::Block;
        }
        if(now-begin>=.08 && along>=.12f && along-dot(delta(head,headStart),axis)>=.10f &&
           dot(delta(hand,head),axis)>=.25f) {
            phase=Phase::Locked;return Grip::Grab;
        }
        return Grip::Block;
    }
};
}
