#pragma once
#include <openxr/openxr.h>
#include <cmath>

namespace txvr::hands {
// Roles stay with gameplay actions when the player swaps physical hands.
struct Trim {
    int right=0,up=0,forward=0; // centimetres in the controller's local frame
    int pitch=0,yaw=0; // degrees up and right for a firearm
    bool valid() const {
        return right>=-10 && right<=10 && up>=-10 && up<=10 && forward>=-10 && forward<=10 &&
               pitch>=-30 && pitch<=30 && yaw>=-30 && yaw<=30;
    }
};
struct Profile {
    Trim role[2]{}; // off hand, weapon hand
    int support=100;
    bool valid() const {
        return role[0].valid() && role[1].valid() && support>=25 && support<=100 && support%25==0;
    }
};
inline XrQuaternionf multiply(XrQuaternionf a,XrQuaternionf b) {
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
            a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline XrPosef adjusted(XrPosef pose,const Trim& t,bool firearm) {
    if(!t.valid() || !(t.right || t.up || t.forward || (firearm && (t.pitch || t.yaw))))return pose;
    const auto q=pose.orientation;
    const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    if(!(norm>.99f && norm<1.01f))return pose;
    const auto delta=multiply(multiply(q,{t.right*.01f,t.up*.01f,-t.forward*.01f,0}),{-q.x,-q.y,-q.z,q.w});
    pose.position.x+=delta.x/norm;pose.position.y+=delta.y/norm;pose.position.z+=delta.z/norm;
    if(firearm && (t.pitch || t.yaw)) {
        constexpr float halfDegree=3.14159265358979323846f/360.f;
        const float h=-t.yaw*halfDegree,v=t.pitch*halfDegree;
        pose.orientation=multiply(q,multiply({0,std::sin(h),0,std::cos(h)},{std::sin(v),0,0,std::cos(v)}));
    }
    return pose;
}
// Rotate the dominant aim onto the rear-to-front hand line. Keep the right
// origin and controller roll; a crossed/overlapping/untracked hand is rejected.
inline bool supported(const XrPosef& right,const XrVector3f& left,XrPosef& out,int influence=100) {
    if(influence<25 || influence>100)return false;
    const auto& p=right.position;
    auto q=right.orientation;
    const float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    if(!std::isfinite(n) || n<.5f || n>1.5f)return false;
    const float s=1/std::sqrt(n);q.x*=s;q.y*=s;q.z*=s;q.w*=s;
    const XrVector3f f{-2*(q.x*q.z+q.w*q.y),-2*(q.y*q.z-q.w*q.x),-1+2*(q.x*q.x+q.y*q.y)};
    XrVector3f d{left.x-p.x,left.y-p.y,left.z-p.z};
    const float distance=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    if(!std::isfinite(distance) || distance<.12f || distance>.85f)return false;
    d.x/=distance;d.y/=distance;d.z/=distance;
    const float dot=f.x*d.x+f.y*d.y+f.z*d.z;
    if(dot<.15f)return false; // support hand must be in front, never behind grip
    XrQuaternionf a{f.y*d.z-f.z*d.y,f.z*d.x-f.x*d.z,f.x*d.y-f.y*d.x,1+dot};
    const float an=1/std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z+a.w*a.w);
    a.x*=an;a.y*=an;a.z*=an;a.w*=an;
    if(influence<100) {
        const float k=influence*.01f;
        a={a.x*k,a.y*k,a.z*k,1.f+(a.w-1.f)*k};
        const float inv=1/std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z+a.w*a.w);
        a.x*=inv;a.y*=inv;a.z*=inv;a.w*=inv;
    }
    out=right;out.orientation=multiply(a,q);
    return true;
}
}
