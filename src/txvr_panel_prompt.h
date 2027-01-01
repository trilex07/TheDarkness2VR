#pragma once
#include "tx_eye.h"

namespace txeye::panel {
// Single-session hosts can present the same decision in their VR menu. The
// runtime consumes only the atomic Choice. File writes run on the settings thread.
inline std::atomic<Device> current{Device::Unknown};
inline std::atomic<int> replies[5]{};
inline const char* label(Device d){
    switch(d){
    case Device::Quest:return "Meta Quest Pro";
    case Device::Frame:return "Steam Frame";
    case Device::Pimax:return "Pimax";
    case Device::Sony:return "PSVR2";
    default:return "";
    }
}
inline void prepare(Device d,const wchar_t* game){
    current.store(Device::Unknown);
    rt.correction=Correction::load(d);
    rt.choice=nullptr;
    if(!rt.correction.enabled)return;
    auto& slot=consent::slots[unsigned(d)];
    rt.choice=&slot;
    auto idle=consent::Choice::Ask;
    if(slot.state.compare_exchange_strong(idle,consent::Choice::Pending)){
        if(!slot.prepare(game,d)){slot.state.store(consent::Choice::Local);return;}
        const auto choice=slot.read();
        if(choice!=consent::Choice::Ask)slot.state.store(choice);
    }
    current.store(d);
}
inline void bindSession(XrSession session,const XrSessionActionSetsAttachInfo* sets,const wchar_t* game){
    current.store(Device::Unknown);
    txeye::bind(session,sets);
    if(rt.session!=session || (!rt.space && !rt.tracker))return;
    Device d;
    {std::lock_guard<std::mutex> lock(guard);d=cache.device;}
    prepare(d,game);
}
inline Device pending(){
    const auto d=current.load();
    return consent::slots[unsigned(d)].state.load()==consent::Choice::Pending?d:Device::Unknown;
}
inline void answer(Device d,bool use){
    if(d==Device::Unknown || d!=pending())return;
    auto& slot=consent::slots[unsigned(d)];
    slot.state.store(use?consent::Choice::Shared:consent::Choice::Local);
    replies[unsigned(d)].store(use?IDYES:IDNO);
}
inline void flush(){
    for(unsigned i=1;i<5;++i){
        const int reply=replies[i].exchange(0);
        if(reply)consent::slots[i].answer(reply);
    }
}
}
