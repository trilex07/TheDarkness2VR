#pragma once
#include "txvr_gaze_trim.h"
// One key commits both axes together. Manual per-axis values predate the wizard.
namespace d2vr_trim {
using Device=txeye::Device;
inline const char* section(Device d) {
    switch(d) {
    case Device::Quest:return "Gaze.QuestPro";
    case Device::Frame:return "Gaze.SteamFrame";
    case Device::Pimax:return "Gaze.Pimax";
    case Device::Sony:return "Gaze.PSVR2";
    default:return "Gaze.OpenXR";
    }
}
inline std::mutex guard;
inline txvr::GazeTrim profiles[5]{};
inline txvr::GazeTrim current(Device device){
    std::lock_guard<std::mutex> lock(guard);
    return profiles[unsigned(device)];
}
inline void load(const char* ini){
    for(auto d:{Device::Unknown,Device::Quest,Device::Frame,Device::Pimax,Device::Sony}) {
        char right[32]{},up[32]{},pair[64]{};
        GetPrivateProfileStringA(section(d),"Calibration","",pair,sizeof pair,ini);
        auto comma=std::strchr(pair,',');
        txvr::GazeTrim trim;
        if(comma){
            *comma=0;trim=txvr::GazeTrim::fromText(pair,comma+1);
        } else {
            GetPrivateProfileStringA(section(d),"RightTenths","0",right,sizeof right,ini);
            GetPrivateProfileStringA(section(d),"UpTenths","0",up,sizeof up,ini);
            trim=txvr::GazeTrim::fromText(right,up);
        }
        std::lock_guard<std::mutex> lock(guard);
        profiles[unsigned(d)]=trim;
    }
}
inline bool save(const char* ini,Device d,int x,int y){
    if(!ini || !*ini || x< -50 || x>50 || y< -50 || y>50)return false;
    char pair[32],right[16],up[16];
    sprintf_s(pair,"%d,%d",x,y);sprintf_s(right,"%d",x);sprintf_s(up,"%d",y);
    if(!WritePrivateProfileStringA(section(d),"Calibration",pair,ini))return false;
    std::lock_guard<std::mutex> lock(guard);
    profiles[unsigned(d)]=txvr::GazeTrim::fromText(right,up);
    return true;
}
}
