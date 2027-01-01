#pragma once
#include "txvr_hands.h"
#include <charconv>
#include <cstring>
#include <mutex>

namespace d2vr_fit {
using txvr::hands::Profile;
inline std::mutex lock;
inline Profile live;
inline Profile snapshot(){
    std::lock_guard<std::mutex> hold(lock);return live;
}
inline void publish(const Profile& profile){
    std::lock_guard<std::mutex> hold(lock);live=profile;
}
inline Profile parse(const char* line){
    Profile profile;
    const auto end=line+std::strlen(line);
    for(auto& t:profile.role) {
        for(auto v:{&t.right,&t.up,&t.forward,&t.pitch,&t.yaw}) {
            const auto part=std::from_chars(line,end,*v);
            if(part.ec!=std::errc{} || part.ptr==end || *part.ptr!=',')return {};
            line=part.ptr+1;
        }
    }
    const auto last=std::from_chars(line,end,profile.support);
    if(last.ec!=std::errc{} || last.ptr!=end || !profile.valid())return {};
    return profile;
}
inline XrPosef pose(unsigned role,XrPosef raw,bool gun){
    return txvr::hands::adjusted(raw,snapshot().role[role],gun);
}
inline bool support(XrPosef aim,XrPosef grip,XrPosef& result,bool acquiring=false){
    const auto p=snapshot();
    const auto a=txvr::hands::adjusted(aim,p.role[1],true);
    const auto b=txvr::hands::adjusted(grip,p.role[0],false);
    if(acquiring) {
        const float x=a.position.x-b.position.x,y=a.position.y-b.position.y,z=a.position.z-b.position.z;
        if(x*x+y*y+z*z>=.25f)return false;
    }
    return txvr::hands::supported(a,b.position,result,p.support);
}
}
