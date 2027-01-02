#pragma once
#include "txvr_display.h"

namespace txvr::hints {
enum class Family { Generic, Sense, Touch, Index };
struct Pair {
    Family left{},right{};
    Family side(bool rightHand) const {return rightHand ? right : left;}
    bool operator==(const Pair& p)const{return left==p.left && right==p.right;}
};
inline Family identify(std::string_view path,bool senseDriver=false){
    // SteamVR may expose a compatibility profile to a host without a native
    // Sense binding. Only use this hint when the host confirms the driver.
    if(senseDriver)return Family::Sense;
    if(path=="/interaction_profiles/valve/index_controller")return Family::Index;
    if(path.find("/interaction_profiles/")!=0)return Family::Generic;
    const auto pad=display::controller(path);
    if(pad==display::Pad::Sense)return Family::Sense;
    if(pad==display::Pad::Touch)return Family::Touch;
    return Family::Generic;
}
struct Legend {
    const wchar_t *first,*second,*trigger,*grip,*click;
};
inline Legend legend(Family family,bool right,bool pl=false){
    if(family==Family::Sense){
        if(right)return {pl?L"Krzy\u017cyk":L"Cross",pl?L"Ko\u0142o":L"Circle",L"R2",L"R1",L"R3"};
        return {pl?L"Kwadrat":L"Square",pl?L"Tr\u00f3jk\u0105t":L"Triangle",L"L2",L"L1",L"L3"};
    }
    const auto b=display::buttons(display::Pad::Touch,right,pl);
    if(family==Family::Index)
        return {right?L"R A":L"L A",right?L"R B":L"L B",b.trigger,b.grip,b.stick};
    if(family==Family::Touch)
        return {right?L"A":L"X",right?L"B":L"Y",b.trigger,b.grip,b.stick};
    return {right?L"A":L"X",right?L"B":L"Y",right?L"RT":L"LT",b.grip,b.stick};
}
} // namespace txvr::hints
