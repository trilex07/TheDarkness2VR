#pragma once
#include "tx_eye_status.h"
#include "txvr_consent.h"
#include <openxr/openxr.h>
#include <vector>
namespace txeye {
struct Runtime {
    PFN_xrGetInstanceProcAddr get{};
    XrInstance instance{};
    XrSession session{};
    bool ext{},fb{};
    Correction correction{};
    consent::Slot* choice{};
    XrSpace view{},space{};
    XrAction action{};
    XrEyeTrackerFB tracker{};
    PFN_xrGetEyeGazesFB eyes{};
    PFN_xrGetActionStatePose pose{};
    PFN_xrLocateSpace locate{};
    template<class T> T proc(const char* name) const {
        PFN_xrVoidFunction p{};
        return get && get(instance,name,&p)==XR_SUCCESS ? reinterpret_cast<T>(p) : nullptr;
    }
};
inline Runtime rt;
// Both the host-enumerated and auto-discovery paths negotiate the same
// subsets. Never remove an extension the caller supplied in its base request.
inline unsigned eyeBit(const char* name) {
    if (!std::strcmp(name, XR_EXT_EYE_GAZE_INTERACTION_EXTENSION_NAME)) return 1u;
    if (!std::strcmp(name, XR_FB_EYE_TRACKING_SOCIAL_EXTENSION_NAME)) return 2u;
    return 0u;
}
inline XrResult negotiate(PFN_xrGetInstanceProcAddr get, PFN_xrCreateInstance fn,
                          const XrInstanceCreateInfo& base, XrInstance* out,
                          unsigned offered, bool legacyBaseRetry) {
    rt={};
    {std::lock_guard<std::mutex> lock(guard);cache={};}
    unsigned required=0;
    std::vector<const char*> names;
    for(uint32_t i=0;i<base.enabledExtensionCount;++i){
        names.push_back(base.enabledExtensionNames[i]);
        required |= eyeBit(names.back());
    }
    unsigned optional=offered & ~required;
    for(unsigned mask : {3u,1u,2u,0u}){
        if((mask & optional)!=mask)continue;
        names.resize(base.enabledExtensionCount);
        if(mask & 1u)names.push_back(XR_EXT_EYE_GAZE_INTERACTION_EXTENSION_NAME);
        if(mask & 2u)names.push_back(XR_FB_EYE_TRACKING_SOCIAL_EXTENSION_NAME);
        auto info=base;
        info.enabledExtensionCount=static_cast<uint32_t>(names.size());
        info.enabledExtensionNames=names.empty()?nullptr:names.data();
        XrInstance made{};
        const auto result=fn(mask?&info:&base,&made);
        if(result==XR_SUCCESS){
            *out=made;
            if(required|mask){
                rt.get=get;
                rt.instance=made;
                rt.ext=((required|mask)&1u)!=0;
                rt.fb=((required|mask)&2u)!=0;
            }
            return result;
        }
        if(!mask)return result;
        if(result!=XR_ERROR_EXTENSION_NOT_PRESENT){
            // Preserve the automatic adapter's original unmodified fallback
            // on a generic first failure, without probing more providers.
            if(!legacyBaseRetry || !XR_FAILED(result) || mask!=optional)return result;
            optional=0;
        }
    }
    return XR_ERROR_EXTENSION_NOT_PRESENT;
}
inline XrResult create(PFN_xrGetInstanceProcAddr get,PFN_xrCreateInstance fn,
                       const XrInstanceCreateInfo* original,XrInstance* instance,bool enabled=true) {
    if(!enabled||!get){
        rt={};
        {std::lock_guard<std::mutex> lock(guard);cache={};}
        return fn(original,instance);
    }
    Runtime discovery{};
    discovery.get=get;
    auto enumerate=discovery.proc<PFN_xrEnumerateInstanceExtensionProperties>("xrEnumerateInstanceExtensionProperties");
    uint32_t count=0;
    unsigned offered=0;
    if(enumerate && enumerate(nullptr,0,&count,nullptr)==XR_SUCCESS && count && count<=4096){
        std::vector<XrExtensionProperties> exts(count);
        for(auto& e:exts)e.type=XR_TYPE_EXTENSION_PROPERTIES;
        if(enumerate(nullptr,count,&count,exts.data())==XR_SUCCESS && count<=exts.size())
            for(uint32_t i=0;i<count;++i)offered|=eyeBit(exts[i].extensionName);
    }
    return negotiate(get,fn,*original,instance,offered,true);
}
inline void bind(XrSession session,const XrSessionActionSetsAttachInfo* sets,bool reuse=false,const wchar_t* game=nullptr) {
    // The session owns the spaces and tracker. Rebind before the single action-set attachment.
    if(!rt.instance||(!rt.ext&&!rt.fb)||!sets->countActionSets)return;
    rt.session=session;rt.view={};rt.space={};rt.tracker={};rt.action={};
    {std::lock_guard<std::mutex> lock(guard);cache={};}
#define TX_XR(f) rt.proc<PFN_xr##f>("xr" #f)
    auto system=TX_XR(GetSystem);
    auto props=TX_XR(GetSystemProperties);
    XrSystemGetInfo request{XR_TYPE_SYSTEM_GET_INFO};
    request.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId id{};
    XrSystemProperties p{XR_TYPE_SYSTEM_PROPERTIES};
    XrSystemEyeGazeInteractionPropertiesEXT ext{XR_TYPE_SYSTEM_EYE_GAZE_INTERACTION_PROPERTIES_EXT};
    XrSystemEyeTrackingPropertiesFB fb{XR_TYPE_SYSTEM_EYE_TRACKING_PROPERTIES_FB};
    if(rt.ext)p.next=&ext;
    if(rt.fb){fb.next=p.next;p.next=&fb;}
    if(!system||!props||system(rt.instance,&request,&id)!=XR_SUCCESS||props(rt.instance,id,&p)!=XR_SUCCESS)return;
    const auto device=identify(p.systemName);
    {std::lock_guard<std::mutex> lock(guard);cache.device=device;}
    rt.choice=nullptr;
    rt.correction=game && (ext.supportsEyeGazeInteraction || fb.supportsEyeTracking)?Correction::load(device):Correction{};
    if(rt.correction.enabled){
        rt.choice=&consent::slots[unsigned(device)];
        rt.choice->request(game,device);
    }
    auto ref=TX_XR(CreateReferenceSpace);
    XrReferenceSpaceCreateInfo vi{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    vi.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
    vi.poseInReferenceSpace.orientation.w=1;
    if(!ref||ref(session,&vi,&rt.view)!=XR_SUCCESS)return;
    if(rt.fb&&fb.supportsEyeTracking){
        auto make=TX_XR(CreateEyeTrackerFB);
        rt.eyes=TX_XR(GetEyeGazesFB);
        XrEyeTrackerCreateInfoFB ci{XR_TYPE_EYE_TRACKER_CREATE_INFO_FB};
        if(make&&rt.eyes&&make(session,&ci,&rt.tracker)!=XR_SUCCESS)rt.tracker={};
    }
    if(reuse){
        rt.pose=TX_XR(GetActionStatePose);rt.locate=TX_XR(LocateSpace);
        return;
    }
    if(!rt.ext||!ext.supportsEyeGazeInteraction)return;
    auto path=TX_XR(StringToPath);
    auto action=TX_XR(CreateAction);
    auto suggest=TX_XR(SuggestInteractionProfileBindings);
    auto space=TX_XR(CreateActionSpace);
    rt.pose=TX_XR(GetActionStatePose);rt.locate=TX_XR(LocateSpace);
#undef TX_XR
    if(!path||!action||!suggest||!space||!rt.pose||!rt.locate)return;
    XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    XrActionSuggestedBinding binding{};
    if(path(rt.instance,"/interaction_profiles/ext/eye_gaze_interaction",&profile.interactionProfile)!=XR_SUCCESS||
       path(rt.instance,"/user/eyes_ext/input/gaze_ext/pose",&binding.binding)!=XR_SUCCESS)return;
    XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO};
    ai.actionType=XR_ACTION_TYPE_POSE_INPUT;
    std::memcpy(ai.actionName,"tx_eye",7);
    std::memcpy(ai.localizedActionName,"TX eye gaze",12);
    if(action(sets->actionSets[0],&ai,&rt.action)!=XR_SUCCESS)return;
    binding.action=rt.action;profile.countSuggestedBindings=1;profile.suggestedBindings=&binding;
    if(suggest(rt.instance,&profile)!=XR_SUCCESS)return;
    XrActionSpaceCreateInfo si{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    si.action=rt.action;si.poseInActionSpace.orientation.w=1;
    if(space(session,&si,&rt.space)!=XR_SUCCESS)rt.space={};
}
inline bool unit(XrQuaternionf q){
    float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    return n>.99f&&n<1.01f;
}
inline bool sample(XrSession session,XrTime time,XrSpace base={},XrQuaternionf* result=nullptr){
    if(!rt.view||session!=rt.session||time<=0)return false;
    if(!base)base=rt.view;
    XrQuaternionf q{};
    XrTime sampleTime=time;
    if(rt.space){
        XrActionStateGetInfo ai{XR_TYPE_ACTION_STATE_GET_INFO};ai.action=rt.action;
        XrActionStatePose active{XR_TYPE_ACTION_STATE_POSE};
        XrEyeGazeSampleTimeEXT stamp{XR_TYPE_EYE_GAZE_SAMPLE_TIME_EXT};
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};loc.next=&stamp;
        constexpr auto valid=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        if(rt.pose(session,&ai,&active)==XR_SUCCESS&&active.isActive&&
           rt.locate(rt.space,base,time,&loc)==XR_SUCCESS&&(loc.locationFlags&valid)==valid&&
           (!stamp.time||(stamp.time>=time-100000000&&stamp.time<=time+10000000))){
            q=loc.pose.orientation;
            if(stamp.time) sampleTime=stamp.time;
        }
    }
    if(!unit(q)&&rt.tracker){
        XrEyeGazesInfoFB info{XR_TYPE_EYE_GAZES_INFO_FB};info.baseSpace=base;info.time=time;
        XrEyeGazesFB data{XR_TYPE_EYE_GAZES_FB};
        if(rt.eyes(rt.tracker,&info,&data)==XR_SUCCESS&&data.time>=time-100000000&&data.time<=time+10000000){
            auto& a=data.gaze[0];auto& b=data.gaze[1];
            auto l=a.gazePose.orientation,r=b.gazePose.orientation;
            if(a.isValid&&b.isValid&&a.gazeConfidence>=.5f&&b.gazeConfidence>=.5f&&unit(l)&&unit(r)){
                sampleTime=data.time;
                float sign=l.x*r.x+l.y*r.y+l.z*r.z+l.w*r.w<0?-1.f:1.f;
                q={l.x+sign*r.x,l.y+sign*r.y,l.z+sign*r.z,l.w+sign*r.w};
                float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
                q={q.x/n,q.y/n,q.z/n,q.w/n};
            }
        }
    }
    if(rt.correction.enabled && (!rt.choice || rt.choice->state.load()==consent::Choice::Shared) && unit(q)){
        if(base==rt.view)q=rt.correction.apply(q,{0,0,0,1});
        else if(rt.locate) {
            XrSpaceLocation view{XR_TYPE_SPACE_LOCATION};
            constexpr auto tracked=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            if(rt.locate(rt.view,base,time,&view)==XR_SUCCESS && (view.locationFlags&tracked)==tracked &&
               unit(view.pose.orientation))q=rt.correction.apply(q,view.pose.orientation);
        }
    }
    std::lock_guard<std::mutex> lock(guard);
    cache.xr={};
    if(!unit(q))return false;
    if(result)*result=q;
    cache.ray[0]=-2*(q.x*q.z+q.w*q.y);
    cache.ray[1]=-2*(q.y*q.z-q.w*q.x);
    cache.ray[2]=2*(q.x*q.x+q.y*q.y)-1;
    if(base==rt.view&&cache.ray[2]>-.15f)return false;
    cache.xr=Clock::now()-std::chrono::nanoseconds(sampleTime<time?time-sampleTime:0);return fresh(cache.xr);
}

inline bool existing(XrSession session,XrSpace base,XrTime time,XrAction action,XrSpace space,XrQuaternionf& q){
    rt.action=action;
    rt.space=rt.pose&&rt.locate?space:XR_NULL_HANDLE;
    return sample(session,time,base,&q);
}
}
