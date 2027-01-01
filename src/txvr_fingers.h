#pragma once
#include <cmath>
#include <cstring>

namespace txvr::fingers {
struct Input {float index=0,grip=0;};
inline float analog(float value) {
    if(!(value>.08f && value<=1.f))return 0;
    float t=(value-.08f)/.92f;
    return t*t*(3-2*t);
}
struct V {float x,y,z;};
inline V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V operator*(V a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V read(const float* a){return {a[0],a[1],a[2]};}
inline void write(float* a,V v){a[0]=v.x;a[1]=v.y;a[2]=v.z;}
inline bool unit(V a){return std::fabs(dot(a,a)-1)<.005f;}

// Three row-vector model-space joints, starting at the knuckle. Local -X
// runs along the finger. Positive rotation around local Z closes the hand.
// Always supply a fresh native pose. The palm frame comes from the wrist.
inline bool curl(float (&chain)[3][16],V forward,V inward,float pressure) {
    const float weight=analog(pressure);
    if(!weight || !unit(forward) || !unit(inward) || !(std::fabs(dot(forward,inward))<.005f))return false;
    float work[3][16];
    std::memcpy(work,chain,sizeof(work));
    for(auto& m:work){
        for(float x:m)if(!std::isfinite(x))return false;
        const V x=read(m),y=read(m+4),z=read(m+8);
        if(!unit(x)||!unit(y)||!unit(z)||dot(cross(x,y),z)<.995f)return false;
    }
    constexpr float goals[]={.91f,2.01f,2.69f}; // cumulative flexion in radians
    constexpr float limit[]={.95f,1.22f,.79f};
    float parent=0;
    for(int j=0;j<3;++j) {
        const V tangent=read(chain[j])*(-1);
        const float native=std::atan2(dot(tangent,inward),dot(tangent,forward));
        if(native<-.85f)return false;
        const float remaining=goals[j]-native-parent;
        if(remaining<=0)continue;
        const float extra=remaining<limit[j]?remaining:limit[j];
        parent+=extra;
        const float angle=extra*weight,c=std::cos(angle),s=std::sin(angle);
        const V origin=read(work[j]+12),axis=read(work[j]+8);
        const auto turn=[&](V v){return v*c+cross(axis,v)*s+axis*(dot(axis,v)*(1-c));};
        for(int i=j;i<3;++i) {
            for(int k=0;k<12;k+=4)write(work[i]+k,turn(read(work[i]+k)));
            if(i!=j)write(work[i]+12,origin+turn(read(work[i]+12)-origin));
        }
    }
    if(!parent)return false;
    std::memcpy(chain,work,sizeof(work));
    return true;
}
}
