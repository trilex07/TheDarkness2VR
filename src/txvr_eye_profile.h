#pragma once
#include "tx_eye_status.h"
#include <openxr/openxr.h>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

namespace txeye {
inline const wchar_t* modelKey(Device device) {
    switch(device) {
    case Device::Quest:return L"QuestPro";
    case Device::Pimax:return L"Pimax";
    case Device::Frame:return L"SteamFrame";
    case Device::Sony:return L"PSVR2";
    default:return nullptr; // never guess which headset a generic runtime represents
    }
}
inline XrQuaternionf product(XrQuaternionf a,XrQuaternionf b){
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
            a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
struct Correction {
    XrQuaternionf rotation{0,0,0,1};
    bool enabled=false;
    static Correction parse(const char* pair){
        if(!pair)return {};
        int axis[2]{};
        for(int i=0;i<2;++i){
            const bool negative=*pair=='-';
            if(negative || *pair=='+')++pair;
            if(*pair<'0' || *pair>'9')return {};
            while(*pair>='0' && *pair<='9'){
                axis[i]=axis[i]*10+(*pair++-'0');
                if(axis[i]>50)return {};
            }
            if(negative)axis[i]=-axis[i];
            if(!i && *pair++!=',')return {};
        }
        while(*pair=='\r' || *pair=='\n')++pair;
        if(*pair || (!axis[0] && !axis[1]))return {};
        constexpr float halfStep=3.14159265358979323846f/3600.f;
        const float yaw=-axis[0]*halfStep,pitch=axis[1]*halfStep;
        return {product({std::sin(pitch),0,0,std::cos(pitch)},
                        {0,std::sin(yaw),0,std::cos(yaw)}),true};
    }
    static Correction load(Device device){
#if defined(_WIN32) && defined(_MSC_VER)
        const auto key=modelKey(device);
        wchar_t root[1024]{},path[1100]{};
        size_t length=0;
        if(!key || _wgetenv_s(&length,root,1024,L"LOCALAPPDATA") || !length || !root[0] ||
           swprintf_s(path,L"%ls\\TrilexVRCore\\Gaze.%ls.txt",root,key)<0)return {};
        FILE* file=nullptr;
        if(_wfopen_s(&file,path,L"rb") || !file)return {};
        char pair[32]{};
        const size_t n=std::fread(pair,1,sizeof pair,file);
        const bool ok=n && n<sizeof pair && !std::ferror(file) && !std::memchr(pair,0,n);
        std::fclose(file);
        if(ok)return parse(pair);
#endif
        return {};
    }
    // Conjugate the correction into the requested space. The caller supplies
    // the VIEW orientation in that space at the very same display time.
    XrQuaternionf apply(XrQuaternionf q,XrQuaternionf view)const{
        if(!enabled)return q;
        auto local=product({-view.x,-view.y,-view.z,view.w},q);
        auto adjusted=product(rotation,local);
        const auto forward=[](XrQuaternionf p){return 2*(p.x*p.x+p.y*p.y)-1;};
        if(forward(local)>-.15f || forward(adjusted)>-.15f)return q;
        return product(view,adjusted);
    }
};
}
