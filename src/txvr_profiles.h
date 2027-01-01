#pragma once
#include "txvr_fingers.h"
#include "txvr_holsters.h"
#include "txvr_interaction.h"
#include "txvr_reload.h"
#include "txvr_wrist.h"

namespace txvr::profiles {
enum class Id : unsigned { Custom, Arcade, Hybrid, Simulation };
struct Values {
    interaction::ThrowMode throwStyle{};
    bool reachGrab=false,fingerCurl=false;
    wrist::Side wrist{};
    reload::Mode physicalReload{};
    holsters::Mode holsters{};
    bool operator==(const Values& b)const{
        return throwStyle==b.throwStyle && reachGrab==b.reachGrab && fingerCurl==b.fingerCurl &&
            wrist==b.wrist && physicalReload==b.physicalReload && holsters==b.holsters;
    }
};
inline Values defaults(Id id){
    switch(id){
    case Id::Hybrid:return {interaction::ThrowMode::Aim,false,true,wrist::Side::Left,
        reload::Mode::Assisted,holsters::Mode::Off};
    case Id::Simulation:return {interaction::ThrowMode::Motion,true,true,wrist::Side::Left,
        reload::Mode::Manual,holsters::Mode::Standing};
    default:return {};
    }
}
// One complete preset per host setting. Custom remains in the host's original keys.
inline bool decode(const char* text,Values& out){
    if(!text)return false;
    for(int i=0;i<6;++i)
        if(text[i]<'0' || text[i]>(i==1 || i==2?'1':'2'))return false;
    if(text[6])return false;
    out={interaction::ThrowMode(text[0]-'0'),text[1]=='1',text[2]=='1',wrist::Side(text[3]-'0'),
         reload::Mode(text[4]-'0'),holsters::Mode(text[5]-'0')};
    return true;
}
inline bool encode(const Values& v,char (&out)[7]){
    const unsigned fields[]={unsigned(v.throwStyle),unsigned(v.reachGrab),unsigned(v.fingerCurl),
                             unsigned(v.wrist),unsigned(v.physicalReload),unsigned(v.holsters)};
    for(int i=0;i<6;++i){
        if(fields[i]>2)return false;
        out[i]=char('0'+fields[i]);
    }
    out[6]=0;
    return true;
}
struct Bank {
    Id active=Id::Custom;
    Values slots[4]{{},defaults(Id::Arcade),defaults(Id::Hybrid),defaults(Id::Simulation)};
    bool select(Id id,Values& current){
        if(unsigned(id)>=4)return false;
        slots[unsigned(active)]=current;
        active=id;
        current=slots[unsigned(active)];
        return true;
    }
    bool modified(const Values& current)const{return active!=Id::Custom && !(current==defaults(active));}
};
}
